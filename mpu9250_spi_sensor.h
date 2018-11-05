#pragma once

#include "nrfx_spim.h"

#include <cstdint>

class Mpu9250SpiSensor {
public:
	Mpu9250SpiSensor(uint32_t sck, uint32_t mosi, uint32_t miso, uint32_t ss);

	bool ReadAccel(int16_t *x, int16_t *y, int16_t *z)
	{ return Access3Reg16(regAccel, true, (uint16_t*)x, (uint16_t*)y, (uint16_t*)z); };

	bool ReadGyro(int16_t *x, int16_t *y, int16_t *z)
	{ return Access3Reg16(regGyro, true, (uint16_t*)x, (uint16_t*)y, (uint16_t*)z); };

	bool ModeWakeOnMotion(void);

private:
	const unsigned regAccelConfig = 0x1c;
	      unsigned regAccelConfig_FChoic_B(uint8_t x) { return ((x&3)<<2); }
	      unsigned regAccelConfig_A_Dlpf_Cfg(uint8_t x) { return ((x&3)<<0); }
	const unsigned regIntEnable = 0x38;
	const unsigned regIntEnable_WOM_En = (1<<6);
	const unsigned regAccel = 0x3b;
	const unsigned regTemp = 0x41;
	const unsigned regGyro = 0x43;
	const unsigned regMotDetectCtrl = 0x69;
	const unsigned regMotDetectCtrl_Accel_Int_El_En = (1<<7);
	const unsigned regMotDetectCtrl_Accel_Int_El_Mode = (1<<6);
	const unsigned regPwrMgmt = 0x6b;
	const unsigned regPwrMgmt_Reset = (1<<15);
	const unsigned regPwrMgmt_Cycle = (1<<14);
	const unsigned regPwrMgmt_Sleep = (1<<13);
	const unsigned regPwrMgmt_Gyro_StandBy = (1<<12);
	const unsigned regPwrMgmt_Pd_Stat = (1<<11);
	      unsigned regPwrMgmt_ClkSel(uint8_t x) { return ((x&7)<<8); }
	const unsigned regPwrMgmt_Dis_Xaccel = (1<<5);
	const unsigned regPwrMgmt_Dis_Yaccel = (1<<4);
	const unsigned regPwrMgmt_Dis_Zaccel = (1<<3);
	const unsigned regPwrMgmt_Dis_XGyro = (1<<2);
	const unsigned regPwrMgmt_Dis_YGyro = (1<<1);
	const unsigned regPwrMgmt_Dis_ZGyro = (1<<0);

	nrfx_spim_t mSpimInstance;
	nrfx_spim_config_t mSpimConfig;

	void *mWakeOnMotionCallback(void);

	uint8_t SpiTransferHeader(bool read, uint8_t reg)
	{ return (read?1:0) << 7 | reg; }

	bool Access1Reg8(uint8_t addr, bool read, uint8_t *reg1);
	bool Access1Reg16(uint8_t addr, bool read, uint16_t *reg1);
	bool Access2Reg16(uint8_t addr, bool read, uint16_t *reg1, uint16_t *reg2);
	bool Access3Reg16(uint8_t addr, bool read, uint16_t *reg1, uint16_t *reg2, uint16_t *reg3);

	bool ChangeReg8(uint8_t addr, uint8_t andMask, uint8_t orMask)
	{
		uint8_t value;
		if(!Access1Reg8(addr, true, &value))
			return false;
		value = (value & andMask) | orMask;
		return Access1Reg8(addr, false, &value);
	}

	bool ChangeReg16(uint8_t addr, uint16_t andMask, uint16_t orMask)
	{
		uint16_t value;
		if(!Access1Reg16(addr, true, &value))
			return false;
		value = (value & andMask) | orMask;
		return Access1Reg16(addr, false, &value);
	}
};

