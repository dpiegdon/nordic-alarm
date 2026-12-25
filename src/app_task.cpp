/*
 * Application main loop, see app_task.h.
 *
 * Threads involved:
 *   - application thread (main): everything in this file unless noted,
 *     driven by tasks posted with Nrf::PostTask()
 *   - Matter thread: the stack and all data model access; the application
 *     thread takes the stack lock for the short moments it reads state
 *   - system work queue: button scanning (buttons.cpp)
 */

#include "app_task.h"

#include "buttons.h"
#include "clock.h"
#include "hw.h"
#include "identity.h"
#include "labels.h"
#include "leds.h"
#include "mode_options.h"
#include "rssi.h"
#ifdef CONFIG_NTW_MOTION
#include "presence.h"
#endif
#include "sensor.h"
#ifdef CONFIG_NTW_USB
#include "usb.h"
#endif

#ifdef CONFIG_NTW_DISPLAY
#include "display.h"
#ifdef CONFIG_NTW_MOTION
#include "display_modes.h"
#endif
#endif

#include "app/matter_init.h"
#include "app/task_executor.h"

#include <app/DefaultTimerDelegate.h>
#include <app/clusters/identify-server/IdentifyCluster.h>
#include <app/persistence/AttributePersistence.h>
#include <app/persistence/AttributePersistenceProviderInstance.h>
#include <app/persistence/String.h>
#include <app/server-cluster/ServerClusterInterfaceRegistry.h>
#include <app/server/Server.h>
#include <app-common/zap-generated/attributes/Accessors.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <data-model-providers/codegen/CodegenDataModelProvider.h>
#include <platform/CHIPDeviceLayer.h>
#include <platform/nrfconnect/DeviceInstanceInfoProviderImpl.h>
#include <setup_payload/OnboardingCodesUtil.h>

#include <app_version.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <optional>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;
using namespace chip::app;
using namespace chip::DeviceLayer;

namespace
{

constexpr uint32_t kTickMs = 250;
constexpr uint32_t kSensorTicks = CONFIG_NTW_SENSOR_INTERVAL_S * 1000 / kTickMs;
/* The start-up screen names the board, e.g. to tell boards apart when
 * several are being flashed. */
constexpr uint32_t kBootScreenTicks = 5 * 1000 / kTickMs;
/* The outdoor value while there is none: before the controller wrote one,
 * or when it writes this value to take the number off the display. It is the
 * lower limit of the range (MinTemperature in the .zap file). */
[[maybe_unused]] constexpr int16_t kOutdoorUnset = -10000;
constexpr int64_t kResetMs = CONFIG_NTW_FACTORY_RESET_S * 1000;

/* --- Matter "identify" ----------------------------------------------------- */

/* An LED endpoint identifies itself by blinking its LED. The temperature
 * sensor endpoint stands for the device as a whole and blinks the system LED. */
constexpr size_t kIdentifyDevice = SIZE_MAX;

DefaultTimerDelegate sIdentifyTimer;

class IdentifyHandler : public Clusters::IdentifyDelegate {
public:
	IdentifyHandler(EndpointId endpoint, size_t led, Clusters::Identify::IdentifyTypeEnum type)
		: mLed(led), mCluster(Clusters::IdentifyCluster::Config(endpoint, sIdentifyTimer)
					      .WithIdentifyType(type)
					      .WithDelegate(this))
	{
	}

	CHIP_ERROR Register()
	{
		return CodegenDataModelProvider::Instance().Registry().Register(mCluster.Registration());
	}

	void OnIdentifyStart(Clusters::IdentifyCluster &) override { Set(true); }
	void OnIdentifyStop(Clusters::IdentifyCluster &) override { Set(false); }
	void OnTriggerEffect(Clusters::IdentifyCluster &) override {}
	bool IsTriggerEffectEnabled() const override { return false; }

private:
	void Set(bool active)
	{
		if (mLed == kIdentifyDevice) {
			Ntw::Leds::SetDeviceIdentify(active);
		} else {
			Ntw::Leds::SetIdentify(mLed, active);
		}
	}

	size_t mLed;
	RegisteredServerCluster<Clusters::IdentifyCluster> mCluster;
};

std::optional<IdentifyHandler> sDeviceIdentify;
std::optional<IdentifyHandler> sLedIdentify[Ntw::kLedCount];

/* --- State shared between the threads ------------------------------------ */

/* Written once on the Matter thread before the tick starts. */
char sQrCode[64];
char sManualCode[24];

/* What the user interface needs to know about the Matter side; refreshed
 * with the stack lock held. */
struct Snapshot {
	bool paired;
	bool pairingOpen;
	bool online;
	Ntw::Clock::LocalTime time;
	bool outdoorValid;
	int16_t outdoorCenti; /* 0.01 degC */
};

/* --- Application thread state --------------------------------------------- */

enum class ResetStage { None, Warning, Resetting };

uint32_t sTick;
int64_t sResetHoldStartedAt;
ResetStage sResetStage = ResetStage::None;
[[maybe_unused]] char sName[33];

void TickTimerHandler(k_timer *timer);
K_TIMER_DEFINE(sTickTimer, TickTimerHandler, nullptr);

/* --- Matter thread --------------------------------------------------------- */

void CopySpan(char *destination, size_t capacity, const MutableCharSpan &source)
{
	const size_t length = std::min(strnlen(source.data(), source.size()), capacity - 1);

	memcpy(destination, source.data(), length);
	destination[length] = '\0';
}

CHIP_ERROR PreServerInit()
{
	ReturnErrorOnFailure(Ntw::Identity::Init());
	Ntw::Rssi::PreServerInit();
	Ntw::ModeOptions::PreServerInit();

	SetCommissionableDataProvider(&Ntw::Identity::CommissionableData());

	/* Shown as "serial number" by the controller. */
	const char *serial = Ntw::Identity::SerialNumber();
	char stored[ConfigurationManager::kMaxSerialNumberLength + 1] = {};

	if (DeviceInstanceInfoProviderMgrImpl().GetSerialNumber(stored, sizeof(stored)) != CHIP_NO_ERROR ||
	    strcmp(stored, serial) != 0) {
		ReturnErrorOnFailure(ConfigurationMgr().StoreSerialNumber(serial, strlen(serial)));
	}

	return CHIP_NO_ERROR;
}

CHIP_ERROR PostServerInit()
{
	const RendezvousInformationFlags rendezvous(RendezvousInformationFlag::kBLE);
	char buffer[sizeof(sQrCode)];

	MutableCharSpan qrCode(buffer);
	if (GetQRCode(qrCode, rendezvous) == CHIP_NO_ERROR) {
		CopySpan(sQrCode, sizeof(sQrCode), qrCode);
	}

	MutableCharSpan manualCode(buffer);
	if (GetManualPairingCode(manualCode, rendezvous) == CHIP_NO_ERROR) {
		CopySpan(sManualCode, sizeof(sManualCode), manualCode);
	}

	/* For boards without a display: the same codes on the serial console
	 * (tools/pairing_code.py computes them from the chip ID as well). */
	LOG_INF("Firmware %s (%s)", APP_VERSION_STRING, STRINGIFY(APP_BUILD_VERSION));
	LOG_INF("Pairing: %s  manual code %s  QR %s", Ntw::Identity::ShortId(), sManualCode, sQrCode);

#ifdef CONFIG_NTW_USB
	/* The pairing code only while it is of use, like on the display. */
	Ntw::Usb::Init(Ntw::Identity::ShortId(), Server::GetInstance().GetFabricTable().FabricCount() == 0 ?
							 sManualCode :
							 Ntw::Identity::SerialNumber());
#endif

#ifdef CONFIG_NTW_MOTION
	Ntw::Presence::PostServerInit();
#endif
	Ntw::Rssi::PostServerInit();

	uint8_t ledBrightness = 0;
	uint8_t pressFeedback = 1;

	if (Clusters::ModeSelect::Attributes::CurrentMode::Get(Ntw::kEndpointLedBrightness, &ledBrightness) ==
	    Protocols::InteractionModel::Status::Success) {
		Ntw::Leds::SetBrightness(ledBrightness);
	}
	if (Clusters::ModeSelect::Attributes::CurrentMode::Get(Ntw::kEndpointPressFeedback, &pressFeedback) ==
	    Protocols::InteractionModel::Status::Success) {
		Ntw::Buttons::SetPressFeedback(pressFeedback != 0);
	}

	/* The LEDs come up off, but remember their modes. */
	for (size_t led = 0; led < Ntw::kLedCount; led++) {
		uint8_t mode = 0;

		if (Clusters::ModeSelect::Attributes::CurrentMode::Get(Ntw::LedEndpoint(led), &mode) ==
			    Protocols::InteractionModel::Status::Success &&
		    Ntw::ModeOptions::IsValid(Ntw::LedEndpoint(led), mode)) {
			Ntw::Leds::SetMode(led, static_cast<Ntw::Leds::Mode>(mode));
		}
	}

	/* Bluetooth name while pairing, so several unpaired boards can be
	 * told apart in a scanner. */
	(void)ConnectivityMgr().SetBLEDeviceName(Ntw::Identity::ShortId());

	return CHIP_NO_ERROR;
}

/* --- Application thread ----------------------------------------------------- */

Snapshot TakeSnapshot(bool refreshName)
{
	Snapshot snapshot;

	PlatformMgr().LockChipStack();

	snapshot.paired = Server::GetInstance().GetFabricTable().FabricCount() != 0;
	snapshot.pairingOpen = Server::GetInstance().GetCommissioningWindowManager().IsCommissioningWindowOpen();
	snapshot.online = ConnectivityMgr().IsThreadAttached();
	snapshot.time = Ntw::Clock::Now();

	snapshot.outdoorValid = false;
	snapshot.outdoorCenti = 0;
#ifdef CONFIG_NTW_DISPLAY
	int16_t outdoor = kOutdoorUnset;

	if (Clusters::TemperatureControl::Attributes::TemperatureSetpoint::Get(Ntw::kEndpointOutdoorTemperature,
									       &outdoor) ==
		    Protocols::InteractionModel::Status::Success &&
	    outdoor != kOutdoorUnset) {
		snapshot.outdoorValid = true;
		snapshot.outdoorCenti = outdoor;
	}

	if (refreshName) {
		/* The node label is owned by the Basic Information cluster,
		 * which keeps it in attribute storage. */
		Storage::String<32> label;
		AttributePersistence persistence(*GetAttributePersistenceProvider());

		persistence.LoadString({ kRootEndpointId, Clusters::BasicInformation::Id,
					 Clusters::BasicInformation::Attributes::NodeLabel::Id },
				       label);

		const CharSpan content = label.Content();
		const size_t length = std::min(content.size(), sizeof(sName) - 1);

		memcpy(sName, content.data(), length);
		sName[length] = '\0';
	}
#else
	ARG_UNUSED(refreshName);
#endif

	PlatformMgr().UnlockChipStack();

	return snapshot;
}

/*
 * Factory reset: the system button has to be held down while the board is
 * powered up and kept down for CONFIG_NTW_FACTORY_RESET_S. There is no way to
 * trigger it during normal operation, so that using the button as a trigger
 * can never erase the pairing by accident.
 */
void UpdateResetStage()
{
	if (sResetStage != ResetStage::Warning) {
		return;
	}

	/* The pin is polled, so nothing depends on the edge detection. */
	if (!Ntw::Buttons::IsPressed(Ntw::kSystemButton)) {
		sResetStage = ResetStage::None;
		LOG_INF("Factory reset cancelled");
	} else if (k_uptime_get() - sResetHoldStartedAt >= kResetMs) {
		sResetStage = ResetStage::Resetting;
		LOG_INF("Factory reset");
		Server::GetInstance().ScheduleFactoryReset();
	}
}

#ifdef CONFIG_NTW_DISPLAY
void UpdateDisplay(const Snapshot &snapshot)
{
	/* Names the board for a moment; the pairing screen does that itself. */
	const bool booting = snapshot.paired && sTick < kBootScreenTicks;

#ifdef CONFIG_NTW_MOTION
	/* Clock and pairing screen go dark, the reset and start-up screens
	 * never. */
	if (sResetStage == ResetStage::None && !booting && Ntw::Presence::DisplayShouldSleep()) {
		Ntw::Display::SetPower(false);
		return;
	}
	Ntw::Display::SetPower(true);
	Ntw::Display::SetBrightness(static_cast<int>(Ntw::DisplayModes::CurrentBrightness()));
#endif

	if (sResetStage == ResetStage::Resetting) {
		Ntw::Display::ShowMessage("Factory reset", "Erasing pairing", "and restarting");
		return;
	}

	if (sResetStage == ResetStage::Warning) {
		const int64_t held = k_uptime_get() - sResetHoldStartedAt;
		const int progress = static_cast<int>(held * 100 / kResetMs);

		Ntw::Display::ShowMessage("Factory reset?", "Keep holding OK", "Release to cancel",
					  std::clamp(progress, 0, 100));
		return;
	}

	if (booting) {
		const ui_boot_view view = {
			.name = sName,
			.device_id = Ntw::Identity::ShortId(),
			.version = CONFIG_CHIP_DEVICE_SOFTWARE_VERSION_STRING,
		};

		Ntw::Display::ShowBoot(view);
		return;
	}

	if (!snapshot.paired) {
		if (snapshot.pairingOpen) {
			const ui_pairing_view view = {
				.qr_payload = sQrCode[0] != '\0' ? sQrCode : nullptr,
				.manual_code = sManualCode,
				.device_id = Ntw::Identity::ShortId(),
			};

			Ntw::Display::ShowPairing(view);
		} else {
			Ntw::Display::ShowMessage("Not paired", "Switch power off", "and on to pair");
		}
		return;
	}

	const Ntw::Sensor::Reading reading = Ntw::Sensor::Latest();
	ui_clock_view view = {
		.time_valid = snapshot.time.valid,
		.hour = snapshot.time.hour,
		.minute = snapshot.time.minute,
		.second = snapshot.time.second,
		.temp_valid = reading.valid,
		.temp_centi_c = reading.temperatureCenti,
		.out_valid = snapshot.outdoorValid,
		.out_centi_c = snapshot.outdoorCenti,
		.hum_valid = reading.valid,
		.hum_centi_pct = reading.humidityCenti,
		.net = snapshot.online ? UI_NET_ONLINE : UI_NET_CONNECTING,
		.shift_x = 0,
		.shift_y = 0,
	};

	Ntw::Display::ShowClock(view);
}
#endif /* CONFIG_NTW_DISPLAY */

void UpdateLeds(const Snapshot &snapshot)
{
	switch (sResetStage) {
	case ResetStage::Warning:
		Ntw::Leds::SetAlert(Ntw::Leds::Alert::ResetWarning);
		break;
	case ResetStage::Resetting:
		Ntw::Leds::SetAlert(Ntw::Leds::Alert::Resetting);
		break;
	default:
		Ntw::Leds::SetAlert(Ntw::Leds::Alert::None);
		break;
	}

	/* Without a display the system LED is the only way to see that the
	 * board is waiting to be paired. */
	Ntw::Leds::SetPairingHint(!IS_ENABLED(CONFIG_NTW_DISPLAY) && !snapshot.paired && snapshot.pairingOpen);
}

void Tick()
{
	if (sTick % kSensorTicks == 0) {
		Ntw::Sensor::Sample();
	}

	/* The name is only shown on the start-up screen. */
	const Snapshot snapshot = TakeSnapshot(sTick == 0);

	UpdateResetStage();
#ifdef CONFIG_NTW_MOTION
	Ntw::Presence::Tick();
#endif
	UpdateLeds(snapshot);
#ifdef CONFIG_NTW_DISPLAY
	UpdateDisplay(snapshot);
#endif

	sTick++;
}

/* Interrupt context. */
void TickTimerHandler(k_timer *)
{
	Nrf::PostTask([] { Tick(); });
}

CHIP_ERROR Init()
{
	/* Problems with the peripherals are logged but not fatal: a board
	 * with a broken sensor or display should still be reachable. */
	(void)Ntw::Leds::Init();
	(void)Ntw::Sensor::Init();
#ifdef CONFIG_NTW_MOTION
	Ntw::Presence::Init();
#endif
#ifdef CONFIG_NTW_DISPLAY
	if (Ntw::Display::Init()) {
		Ntw::Display::ShowMessage("NTW", "Starting...", nullptr);
	}
#endif

	static Ntw::LabelProvider sLabelProvider;
	Nrf::Matter::InitData initData;

	initData.mDeviceInfoProvider = &sLabelProvider;
	initData.mPreServerInitClbk = PreServerInit;
	initData.mPostServerInitClbk = PostServerInit;
	ReturnErrorOnFailure(Nrf::Matter::PrepareServer(initData));

	sDeviceIdentify.emplace(Ntw::kEndpointTemperature, kIdentifyDevice,
				Clusters::Identify::IdentifyTypeEnum::kVisibleIndicator);
	ReturnErrorOnFailure(sDeviceIdentify->Register());
	for (size_t led = 0; led < Ntw::kLedCount; led++) {
		sLedIdentify[led].emplace(Ntw::LedEndpoint(led), led,
					  Clusters::Identify::IdentifyTypeEnum::kLightOutput);
		ReturnErrorOnFailure(sLedIdentify[led]->Register());
	}

	ReturnErrorOnFailure(Nrf::Matter::StartServer());

#ifdef CONFIG_NTW_MOTION
	const Ntw::Buttons::ActivityHook hook = Ntw::Presence::NoteButtonActivity;
#else
	const Ntw::Buttons::ActivityHook hook = nullptr;
#endif

	if (Ntw::Buttons::Init(hook) && Ntw::Buttons::IsPressed(Ntw::kSystemButton)) {
		sResetStage = ResetStage::Warning;
		sResetHoldStartedAt = k_uptime_get();
		LOG_INF("Keep holding for factory reset, release to cancel");
	}

	k_timer_start(&sTickTimer, K_MSEC(kTickMs), K_MSEC(kTickMs));
	return CHIP_NO_ERROR;
}

} /* namespace */

namespace Ntw::AppTask
{

CHIP_ERROR Run()
{
	const CHIP_ERROR err = Init();

	if (err != CHIP_NO_ERROR) {
		/* Nothing works without the Matter stack. Say so instead of
		 * leaving the start screen up. */
		LOG_ERR("Start failed: %" CHIP_ERROR_FORMAT, err.Format());
#ifdef CONFIG_NTW_DISPLAY
		char code[24];

		snprintf(code, sizeof(code), "Error 0x%08" PRIX32, err.AsInteger());
		Ntw::Display::ShowMessage("Start failed", code, "See serial log");
#endif
		Ntw::Leds::SetAlert(Ntw::Leds::Alert::ResetWarning);
		return err;
	}

	while (true) {
		Nrf::DispatchNextTask();
	}

	return CHIP_NO_ERROR;
}

} /* namespace Ntw::AppTask */
