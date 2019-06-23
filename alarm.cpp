
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <FreeRTOS.h>
#include <task.h>

#include "nrf_clock.h"
#include "nrf_nvmc.h"
#include "nrfx_gpiote.h"
#include "nrfx_spim.h"

#include "bsp.h"
#include "uarte.h"
#include "mpu9250_spi_sensor.h"
#include "ssd1306_i2c_display.h"
#include "si7020_i2c_sensor.h"
#include "keyboard.h"
#include "rtc.h"
#include "radio.h"
#include "syscalls.h"

namespace { // anonymous

	// glue for SSD1306 and SI7020 (twi)

	void init_twi(nrfx_twim_t *twim_instance, nrfx_gpiote_pin_t sck, nrfx_gpiote_pin_t sda)
	{
		nrfx_twim_config_t twimConfig;

		twim_instance->p_twim       = NRF_TWIM1;
		twim_instance->drv_inst_idx = NRFX_TWIM1_INST_IDX;

		twimConfig.scl = sck;
		twimConfig.sda = sda;
		twimConfig.frequency = (nrf_twim_frequency_t)104857600; // magic value for 400 KHz
		twimConfig.interrupt_priority = NRFX_TWIM_DEFAULT_CONFIG_IRQ_PRIORITY;
		twimConfig.hold_bus_uninit = NRFX_TWIM_DEFAULT_CONFIG_HOLD_BUS_UNINIT;

		nrfx_err_t r;
		if(NRFX_SUCCESS != (r = nrfx_twim_init(twim_instance, &twimConfig, NULL, NULL))) {
			printf("twim init failed: %s\r\n",
					(r == NRFX_ERROR_INVALID_STATE) ? "invalid state" :
					(r == NRFX_ERROR_BUSY) ? "busy" :
					"?");
			while(1) { };
		}

		nrfx_twim_enable(twim_instance);
	}

	void deinit_twi(nrfx_twim_t *twim_instance)
	{
		nrfx_twim_disable(twim_instance);
	}

	void msleep_implementation(void * ctx, unsigned msecs)
	{
		(void) ctx;
		vTaskDelay((msecs * configTICK_RATE_HZ) / 1000);
	}

	bool twi_tx_implementation(void * context, uint8_t address, const uint8_t * buffer, size_t len)
	{
		nrfx_twim_t * twim_instance = (nrfx_twim_t*)context;
		return (NRFX_SUCCESS == nrfx_twim_tx(twim_instance, address, buffer, len, false));
	}

	bool twi_rx_implementation(void * context, uint8_t address, uint8_t * buffer, size_t len)
	{
		nrfx_twim_t * twim_instance = (nrfx_twim_t*)context;
		return (NRFX_SUCCESS == nrfx_twim_rx(twim_instance, address, buffer, len));
	}


	// glue for MPU9250 (spi)

	void setup_mpu9250_spi_pins(nrfx_spim_t * spim_instance,
			nrfx_gpiote_pin_t sck,
			nrfx_gpiote_pin_t mosi,
			nrfx_gpiote_pin_t miso,
			nrfx_gpiote_pin_t ss)
	{
		nrfx_spim_config_t spim_config;

		spim_config.sck_pin = sck;
		spim_config.mosi_pin = mosi;
		spim_config.miso_pin = miso;
		spim_config.ss_pin = ss;

		spim_config.ss_active_high = false;
		spim_config.irq_priority = NRFX_SPIM_DEFAULT_CONFIG_IRQ_PRIORITY;
		spim_config.orc = 0xFF;
		spim_config.frequency = NRF_SPIM_FREQ_1M;
		spim_config.mode = NRF_SPIM_MODE_3;
		spim_config.bit_order = NRF_SPIM_BIT_ORDER_MSB_FIRST;

		if(NRFX_SUCCESS != nrfx_spim_init(spim_instance, &spim_config, NULL, NULL)) {
			while(1) { };
		}
	}

	bool setup_mpu9250_motion_interrupt(Mpu9250SpiSensor & motionSensor, nrfx_gpiote_pin_t pin, float gThreshold, nrfx_gpiote_evt_handler_t eventHandler)
	{
		nrfx_gpiote_in_config_t interruptPinCfg;
		interruptPinCfg.sense = NRF_GPIOTE_POLARITY_HITOLO;
		interruptPinCfg.pull = NRF_GPIO_PIN_PULLUP;
		interruptPinCfg.is_watcher = false;
		interruptPinCfg.hi_accuracy = true;
		interruptPinCfg.skip_gpio_setup = false;

		if(NRFX_SUCCESS != nrfx_gpiote_in_init(	pin,
							&interruptPinCfg,
							eventHandler )) {
			return false;
		}

		nrfx_gpiote_in_event_enable(pin, true);

		if(!motionSensor.ModeWakeOnMotion(gThreshold)) {
			return false;
		};

		return true;
	}

	bool spim_xfer_implementation(void * spi_context, uint8_t const * tx_buf, size_t tx_size, uint8_t * rx_buf, size_t rx_size)
	{
		nrfx_spim_t * spim_instance = (nrfx_spim_t *)spi_context;

		nrfx_spim_xfer_desc_t xfer;

		xfer.p_tx_buffer = tx_buf;
		xfer.tx_length = tx_size;
		xfer.p_rx_buffer = rx_buf;
		xfer.rx_length = rx_size;

		return (NRFX_SUCCESS == nrfx_spim_xfer(spim_instance, &xfer, 0));
	}

	namespace {
		volatile bool interruptTriggered;
		nrfx_gpiote_pin_t wakeOnMotionPin;

		void motionEventHandler(nrfx_gpiote_pin_t pin, nrf_gpiote_polarity_t action)
		{
			if(pin == wakeOnMotionPin)
				if(NRF_GPIOTE_POLARITY_HITOLO == action)
					interruptTriggered = true;
		}
	}


	// hardware glue

	void prepare_hardware(void)
	{
		nrfx_gpiote_init();
	}


	// business logic

	int flash_writes = 0;

	void setupUICR(void)
	{
		if((NRF_UICR->NFCPINS & UICR_NFCPINS_PROTECT_Msk) != (UICR_NFCPINS_PROTECT_Disabled << UICR_NFCPINS_PROTECT_Pos)) {
			nrf_nvmc_write_word((uint32_t)&NRF_UICR->NFCPINS,
					(0xffffffff & ~UICR_NFCPINS_PROTECT_Msk)
					| (UICR_NFCPINS_PROTECT_Disabled << UICR_NFCPINS_PROTECT_Pos));
			++flash_writes;
		}

		if((NRF_UICR->REGOUT0 & UICR_REGOUT0_VOUT_Msk) != (UICR_REGOUT0_VOUT_3V3 << UICR_REGOUT0_VOUT_Pos)) {
			nrf_nvmc_write_word((uint32_t)&NRF_UICR->REGOUT0,
					(0xffffffff & ~UICR_REGOUT0_VOUT_Msk)
					| (UICR_REGOUT0_VOUT_3V3 << UICR_REGOUT0_VOUT_Pos));
			++flash_writes;
		}
	}

	char vbuffer;

	void mainThread(void * p)
	{
		(void) p;

		nrfx_twim_t twim_instance;
		nrfx_rtc_t rtc_instance;
		nrfx_spim_t spim_instance;

		Uarte uarte(uartTx, uartRx, uartCts, uartRts);
		stdio_via_uarte(&uarte);

		init_twi(&twim_instance, displaySck, displaySda);

		Ssd1306I2cDisplay disp(NULL, msleep_implementation, &twim_instance, twi_tx_implementation, twi_rx_implementation);
		stdio_via_ssd1306(&disp);

		// disable line-buffering (setting to _IONBF does not work)
		setvbuf(stdout, &vbuffer, _IOLBF, sizeof(vbuffer));

		while(flash_writes) {
			// infinite loop during production setup
			printf("%d UICR changes\r\n", flash_writes);
			//vTaskDelay(1000);
		}

		printf("UICR changes completed.\r\n");

		Si7020I2cSensor tempSensor(&twim_instance, twi_tx_implementation, twi_rx_implementation);

		spim_instance.p_reg = NRFX_CONCAT_2(NRF_SPIM, 0);
		spim_instance.drv_inst_idx = NRFX_CONCAT_3(NRFX_SPIM, 0, _INST_IDX);

		setup_mpu9250_spi_pins(&spim_instance, motionSck, motionMosi, motionMiso, motionSs);
		Mpu9250SpiSensor motionSensor(&spim_instance, spim_xfer_implementation);
		//vTaskDelay(1000); // wait for sensor to settle

		wakeOnMotionPin = motionInt;
		interruptTriggered = false;
		if(!setup_mpu9250_motion_interrupt(motionSensor, wakeOnMotionPin, 0.024, motionEventHandler)) {
			printf("MotionInt bad\r\n");
		};

		initKeyboard();

		initRtc(&rtc_instance);
		disp.Clear();

		initRadio();

		int16_t x = 0;
		int16_t y = 0;
		int16_t z = 0;


		while (1) {
			uint8_t intflags;
			char intMark = 0;
			if(interruptTriggered) {
				if(motionSensor.AcknowledgeInterrupt(&intflags))
					intMark = (intflags & motionSensor.regIntStatus_WOM) ? '\b' : '?';
				interruptTriggered = false;
			}

			int16_t new_x, new_y, new_z;
			if(motionSensor.ReadAccel(&new_x, &new_y, &new_z)) {
				printf("%+5d %+5d %+5d %c\r\n",
						int(new_x-x)/10,
						int(new_y-y)/10,
						int(new_z-z)/10,
						intMark);
				x = new_x;
				y = new_y;
				z = new_z;
			}

			std::pair<float, float> humidityTemp = tempSensor.ReadHumidityTemperature();
			printf("T:%+5.1f C H:%4.1f%%RH\r\n", humidityTemp.second, humidityTemp.first);

			printTime();

			transmit();
			printReceived();

			printf("FreeRTOS");
			disp.ClearAfterCursor();
			vTaskDelay(50);
		}

		stdio_via_ssd1306(NULL);
		stdio_via_uarte(NULL);
	}

} // end of namespace anonymous

int main(void)
{
	prepare_hardware();

	setupUICR();

	TaskHandle_t mt = NULL;
	BaseType_t r;

	r = xTaskCreate(mainThread, "main", 1024, NULL, 1, &mt);

	(void) r;

	vTaskStartScheduler();
}

