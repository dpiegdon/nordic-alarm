
#include <cstdio>
#include <cstring>
#include <machine/endian.h>

#include "mpu9250_spi_sensor.h"

Mpu9250SpiSensor::Mpu9250SpiSensor(nrfx_gpiote_pin_t sck, nrfx_gpiote_pin_t mosi, nrfx_gpiote_pin_t miso, nrfx_gpiote_pin_t ss)
{
	mSpimInstance.p_reg = NRFX_CONCAT_2(NRF_SPIM, 0);
	mSpimInstance.drv_inst_idx = NRFX_CONCAT_3(NRFX_SPIM, 0, _INST_IDX);

	mSpimConfig.sck_pin = sck;
	mSpimConfig.mosi_pin = mosi;
	mSpimConfig.miso_pin = miso;
	mSpimConfig.ss_pin = ss;

	mSpimConfig.ss_active_high = false;
	mSpimConfig.irq_priority = NRFX_SPIM_DEFAULT_CONFIG_IRQ_PRIORITY;
	mSpimConfig.orc = 0xFF;
	mSpimConfig.frequency = NRF_SPIM_FREQ_1M;
	mSpimConfig.mode = NRF_SPIM_MODE_3;
	mSpimConfig.bit_order = NRF_SPIM_BIT_ORDER_MSB_FIRST;

	if(NRFX_SUCCESS != nrfx_spim_init(&mSpimInstance, &mSpimConfig, NULL, NULL)) {
		while(1) { };
	}

	Reset();
}

bool Mpu9250SpiSensor::Access1Reg8(uint8_t addr, bool read, uint8_t *reg1)
{
	struct Hdr3Reg16 {
		uint8_t header;
		uint8_t reg1;
	} __attribute__((packed));

	union Payload3Reg16 {
		struct Hdr3Reg16 fields;
		uint8_t raw[sizeof(Hdr3Reg16)];

	} __attribute__((packed));

	union Payload3Reg16 rxbuf;
	union Payload3Reg16 txbuf;

	nrfx_spim_xfer_desc_t xfer;

	if(!read) {
		txbuf.fields.reg1 = *reg1;
	} else {
		memset(&txbuf, 0, sizeof(txbuf));
	}
	txbuf.fields.header = SpiTransferHeader(read, addr);

	xfer.p_tx_buffer = txbuf.raw;
	xfer.tx_length = sizeof(txbuf);
	xfer.p_rx_buffer = rxbuf.raw;
	xfer.rx_length = sizeof(rxbuf);

	if(NRFX_SUCCESS == nrfx_spim_xfer(&mSpimInstance, &xfer, 0)) {
		if(read) {
			*reg1 = rxbuf.fields.reg1;
		}
		return true;
	} else {
		return false;
	}
}

bool Mpu9250SpiSensor::Access1Reg16(uint8_t addr, bool read, uint16_t *reg1)
{
	struct Hdr3Reg16 {
		uint8_t header;
		uint16_t reg1;
	} __attribute__((packed));

	union Payload3Reg16 {
		struct Hdr3Reg16 fields;
		uint8_t raw[sizeof(Hdr3Reg16)];

	} __attribute__((packed));

	union Payload3Reg16 rxbuf;
	union Payload3Reg16 txbuf;

	nrfx_spim_xfer_desc_t xfer;

	if(!read) {
		txbuf.fields.reg1 = __htons(*reg1);
	} else {
		memset(&txbuf, 0, sizeof(txbuf));
	}
	txbuf.fields.header = SpiTransferHeader(read, addr);

	xfer.p_tx_buffer = txbuf.raw;
	xfer.tx_length = sizeof(txbuf);
	xfer.p_rx_buffer = rxbuf.raw;
	xfer.rx_length = sizeof(rxbuf);

	if(NRFX_SUCCESS == nrfx_spim_xfer(&mSpimInstance, &xfer, 0)) {
		if(read) {
			*reg1 = (uint16_t)__ntohs(rxbuf.fields.reg1);
		}
		return true;
	} else {
		return false;
	}
}

bool Mpu9250SpiSensor::Access2Reg16(uint8_t addr, bool read, uint16_t *reg1, uint16_t *reg2)
{
	struct Hdr3Reg16 {
		uint8_t header;
		uint16_t reg1;
		uint16_t reg2;
	} __attribute__((packed));

	union Payload3Reg16 {
		struct Hdr3Reg16 fields;
		uint8_t raw[sizeof(Hdr3Reg16)];

	} __attribute__((packed));

	union Payload3Reg16 rxbuf;
	union Payload3Reg16 txbuf;

	nrfx_spim_xfer_desc_t xfer;

	if(!read) {
		txbuf.fields.reg1 = __htons(*reg1);
		txbuf.fields.reg2 = __htons(*reg2);
	} else {
		memset(&txbuf, 0, sizeof(txbuf));
	}
	txbuf.fields.header = SpiTransferHeader(read, addr);

	xfer.p_tx_buffer = txbuf.raw;
	xfer.tx_length = sizeof(txbuf);
	xfer.p_rx_buffer = rxbuf.raw;
	xfer.rx_length = sizeof(rxbuf);

	if(NRFX_SUCCESS == nrfx_spim_xfer(&mSpimInstance, &xfer, 0)) {
		if(read) {
			*reg1 = (uint16_t)__ntohs(rxbuf.fields.reg1);
			*reg2 = (uint16_t)__ntohs(rxbuf.fields.reg2);
		}
		return true;
	} else {
		return false;
	}
}

bool Mpu9250SpiSensor::Access3Reg16(uint8_t addr, bool read, uint16_t *reg1, uint16_t *reg2, uint16_t *reg3)
{
	struct Hdr3Reg16 {
		uint8_t header;
		uint16_t reg1;
		uint16_t reg2;
		uint16_t reg3;
	} __attribute__((packed));

	union Payload3Reg16 {
		struct Hdr3Reg16 fields;
		uint8_t raw[sizeof(Hdr3Reg16)];

	} __attribute__((packed));

	union Payload3Reg16 rxbuf;
	union Payload3Reg16 txbuf;

	nrfx_spim_xfer_desc_t xfer;

	if(!read) {
		txbuf.fields.reg1 = __htons(*reg1);
		txbuf.fields.reg2 = __htons(*reg2);
		txbuf.fields.reg3 = __htons(*reg3);
	} else {
		memset(&txbuf, 0, sizeof(txbuf));
	}
	txbuf.fields.header = SpiTransferHeader(read, addr);

	xfer.p_tx_buffer = txbuf.raw;
	xfer.tx_length = sizeof(txbuf);
	xfer.p_rx_buffer = rxbuf.raw;
	xfer.rx_length = sizeof(rxbuf);

	if(NRFX_SUCCESS == nrfx_spim_xfer(&mSpimInstance, &xfer, 0)) {
		if(read) {
			*reg1 = (uint16_t)__ntohs(rxbuf.fields.reg1);
			*reg2 = (uint16_t)__ntohs(rxbuf.fields.reg2);
			*reg3 = (uint16_t)__ntohs(rxbuf.fields.reg3);
		}
		return true;
	} else {
		return false;
	}
}

bool Mpu9250SpiSensor::ModeWakeOnMotion(float gThreshold)
{
	/*
	 * enable Wake-on-Motion interrupt according to
	 * MPU9250 Product Specification v1.1,
	 * Section 6.1: Wake-on-Motion Interrupt
	 */
	if(!ChangeReg16(regPwrMgmt,
			~  ( regPwrMgmt_Cycle
			   | regPwrMgmt_Sleep
			   | regPwrMgmt_Gyro_StandBy
			   | regPwrMgmt_Dis_XAccel
			   | regPwrMgmt_Dis_YAccel
			   | regPwrMgmt_Dis_ZAccel ),
			(    regPwrMgmt_Dis_XGyro
			   | regPwrMgmt_Dis_YGyro
			   | regPwrMgmt_Dis_ZGyro ) ) )
		return false;

	if(!ChangeReg16(regAccelConfig,
			~  ( regAccelConfig_FChoic_B(0xff)
			   | regAccelConfig_A_Dlpf_Cfg(0xff) ),
			(    regAccelConfig_FChoic_B(1)
			   | regAccelConfig_A_Dlpf_Cfg(1) ) ) )
		return false;

	if(!SetReg8(regIntPinCfg,
			  regIntPinCfg_ActiveLow
			| regIntPinCfg_Latch_Int_En
			| regIntPinCfg_Bypass_En ) )
		return false;

	if(!SetReg8(regIntEnable, regIntEnable_WOM))
		return false;

	if(!SetReg8(regMotDetectCtrl,
			(   regMotDetectCtrl_Accel_Intel_En
			  | regMotDetectCtrl_Accel_Intel_Mode ) ) )
		return false;

	if(!SetReg8(regWomThr, G2WomThr(gThreshold)))
		return false;

#if 0
	if(!SetReg8(regLpAccelOdr,
			regLpAccelOdr_Lposc_Clksel(regLpAccelOdr_Lposc_Clksel_250Hz)))
		return false;

	// XXX this does not work:
	if(!ChangeReg16(regPwrMgmt,
			0xffff,
			regPwrMgmt_Cycle ) )
		return false;
#endif

	return true;
}

bool Mpu9250SpiSensor::SetupWakeOnMotionInterrupt(nrfx_gpiote_pin_t pin, float gThreshold, nrfx_gpiote_evt_handler_t eventHandler)
{
	nrfx_gpiote_init();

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

	if(!ModeWakeOnMotion(gThreshold)) {
		return false;
	};

	return true;
}

void Mpu9250SpiSensor::PrintAllRegisters(void)
{
	for(uint8_t reg=0; reg<=0x7e; ++reg) {
		uint8_t val;
		if(GetReg8(reg, &val))
			printf("0x%02x=0x%02x\r\n", reg, val);
		else
			printf("0x%02x: unreadable\r\n", reg);
	}
}

