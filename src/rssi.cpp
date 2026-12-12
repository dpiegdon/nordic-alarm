#include "rssi.h"

#include <app-common/zap-generated/cluster-objects.h>
#include <app/reporting/reporting.h>
#include <platform/CHIPDeviceLayer.h>
#include <platform/OpenThread/GenericThreadStackManagerImpl_OpenThread.h>
#include <platform/nrfconnect/DiagnosticDataProviderImplNrf.h>

#include <openthread/thread.h>
#include <openthread/thread_ftd.h>

#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;
using namespace chip::app::Clusters;

namespace
{

constexpr System::Clock::Seconds16 kInterval{ CONFIG_NTW_RSSI_INTERVAL_S };

/* Matter thread only. */
bool sValid;
int8_t sRssi;

class Provider : public DeviceLayer::DiagnosticDataProviderImplNrf {
public:
	CHIP_ERROR GetWiFiRssi(int8_t &rssi) override
	{
		VerifyOrReturnError(sValid, CHIP_ERROR_NOT_FOUND);
		rssi = sRssi;
		return CHIP_NO_ERROR;
	}
};

Provider sProvider;

/* The parent's signal as a child; as a router the strongest neighbour's,
 * which is what the link to the rest of the network hinges on. */
bool Measure(int8_t &rssi)
{
	bool valid = false;

	DeviceLayer::ThreadStackMgr().LockThreadStack();
	otInstance *const instance = DeviceLayer::ThreadStackMgrImpl().OTInstance();
	const otDeviceRole role = otThreadGetDeviceRole(instance);

	if (role == OT_DEVICE_ROLE_CHILD) {
		valid = otThreadGetParentAverageRssi(instance, &rssi) == OT_ERROR_NONE && rssi != OT_RADIO_RSSI_INVALID;
	} else if (role == OT_DEVICE_ROLE_ROUTER || role == OT_DEVICE_ROLE_LEADER) {
		otNeighborInfoIterator iterator = OT_NEIGHBOR_INFO_ITERATOR_INIT;
		otNeighborInfo neighbor;

		while (otThreadGetNextNeighborInfo(instance, &iterator, &neighbor) == OT_ERROR_NONE) {
			/* 127: nothing heard from this neighbour yet. */
			if (neighbor.mAverageRssi == OT_RADIO_RSSI_INVALID) {
				continue;
			}
			if (!valid || neighbor.mAverageRssi > rssi) {
				rssi = neighbor.mAverageRssi;
				valid = true;
			}
		}
	}
	DeviceLayer::ThreadStackMgr().UnlockThreadStack();

	return valid;
}

void Poll(System::Layer *, void *)
{
	int8_t rssi = 0;
	const bool valid = Measure(rssi);

	if (valid != sValid || (valid && rssi != sRssi)) {
		sValid = valid;
		sRssi = rssi;
		MatterReportingAttributeChangeCallback(kRootEndpointId, WiFiNetworkDiagnostics::Id,
						       WiFiNetworkDiagnostics::Attributes::Rssi::Id);
	}
	(void)DeviceLayer::SystemLayer().StartTimer(kInterval, Poll, nullptr);
}

} /* namespace */

namespace Ntw::Rssi
{

void PreServerInit()
{
	DeviceLayer::SetDiagnosticDataProvider(&sProvider);
}

void PostServerInit()
{
	(void)DeviceLayer::SystemLayer().ScheduleLambda([] { Poll(nullptr, nullptr); });
}

} /* namespace Ntw::Rssi */
