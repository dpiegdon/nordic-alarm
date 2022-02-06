
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <FreeRTOS.h>
#include <task.h>

#include "nrf_clock.h"
#include "nrf_nvmc.h"
#include "nrfx_gpiote.h"

#include "bsp.h"
#include "keyboard.h"
#include "rtc.h"
#include "radio.h"
#include "syscalls.h"

#include "embedded_drivers/mpu9250_spi_sensor.h"
#include "embedded_drivers/ssd1306_i2c_display.h"
#include "embedded_drivers/si7020_i2c_sensor.h"
#include "embedded_drivers/font_tama_mini02.h"
#include "embedded_drivers/nrfx/glue.h"
#include "embedded_drivers/nrfx/uarte.h"
#include "embedded_drivers/nrfx/lfsr_rng.h"

namespace { // anonymous

	void MSleepImplementation(void * ctx, unsigned msecs)
	{
		(void) ctx;
		vTaskDelay((msecs * configTICK_RATE_HZ) / 1000);
	}

	volatile bool motion_interrupt_triggered;
	nrfx_gpiote_pin_t wake_on_motion_pin;

	void motionEventHandler(nrfx_gpiote_pin_t pin, nrf_gpiote_polarity_t action)
	{
		if(pin == wake_on_motion_pin)
			if(NRF_GPIOTE_POLARITY_HITOLO == action)
				motion_interrupt_triggered = true;
	}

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

		twim_instance.p_twim = NRF_TWIM1;
		twim_instance.drv_inst_idx = NRFX_TWIM1_INST_IDX;

		embedded_drivers::nrfx_init_twim(&twim_instance, displaySck, displaySda,
				(nrf_twim_frequency_t)104857600, // magic value for 400 KHz
				NRFX_TWIM_DEFAULT_CONFIG_IRQ_PRIORITY,
				NRFX_TWIM_DEFAULT_CONFIG_HOLD_BUS_UNINIT);

		embedded_drivers::Ssd1306I2cDisplay disp(NULL, MSleepImplementation,
				&twim_instance, embedded_drivers::nrfx_twim_tx_implementation, embedded_drivers::nrfx_twim_rx_implementation,
				embedded_drivers::font_tama_mini02::dataptr, embedded_drivers::font_tama_mini02::width, embedded_drivers::font_tama_mini02::height);
		stdio_via_ssd1306(&disp);

		// disable line-buffering (setting to _IONBF does not work)
		setvbuf(stdout, &vbuffer, _IOLBF, sizeof(vbuffer));

		while(flash_writes) {
			// infinite loop during production setup
			printf("%d UICR changes\r\n", flash_writes);
			//vTaskDelay(1000);
		}

		printf("UICR changes completed.\r\n");

		embedded_drivers::Si7020I2cSensor tempSensor(&twim_instance,
				embedded_drivers::nrfx_twim_tx_implementation, embedded_drivers::nrfx_twim_rx_implementation);

		spim_instance.p_reg = NRF_SPIM0;
		spim_instance.drv_inst_idx = NRFX_SPIM0_INST_IDX;

		embedded_drivers::nrfx_init_spim(&spim_instance,
				motionSck, motionMosi, motionMiso, motionSs,
				false, NRFX_SPIM_DEFAULT_CONFIG_IRQ_PRIORITY, 0xff,
				NRF_SPIM_FREQ_1M, NRF_SPIM_MODE_3, NRF_SPIM_BIT_ORDER_MSB_FIRST);

		embedded_drivers::Mpu9250SpiSensor motionSensor(&spim_instance, embedded_drivers::nrfx_spim_xfer_implementation);
		//vTaskDelay(1000); // wait for sensor to settle

		wake_on_motion_pin = motionInt;
		motion_interrupt_triggered = false;
		if(!embedded_drivers::nrfx_setup_mpu9250_motion_interrupt(motionSensor, wake_on_motion_pin, 0.024, motionEventHandler)) {
			printf("MotionInt bad\r\n");
		};

		initKeyboard();

		initRtc(&rtc_instance);
		disp.Clear();

		initRadio();

		lfsr_rng_init();

		int16_t x = 0;
		int16_t y = 0;
		int16_t z = 0;


		while (1) {
			uint8_t intflags;
			char intMark = 0;
			if(motion_interrupt_triggered) {
				if(motionSensor.AcknowledgeInterrupt(&intflags))
					intMark = (intflags & motionSensor.regIntStatus_WOM) ? '\b' : '?';
				motion_interrupt_triggered = false;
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

			printf("RNG 0x%04x\n", lfsr_rng.Iterate<16>());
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

