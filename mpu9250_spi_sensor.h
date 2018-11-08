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

	bool ReadTemp(float *temp)
	{
		uint16_t rawTemp;
		if(!Access1Reg16(regTemp, true, &rawTemp))
			return false;
		*temp = rawTemp / 333.87 + 21.0;
		return true;
	}

	/* enable WakeOnMotion interrupt and power down otherwise.
	 * interrupt will be active low iff. intActiveLow. */
	bool ModeWakeOnMotion(void);

	static float WomThr2g(uint8_t womThr)
	{ return float(womThr)*(4./1000.); }

	static uint8_t G2WomThr(float g)
	{ return uint8_t(g*(1000/4)); }

private:
	const  unsigned regAccelConfig = 0x1c;
	static unsigned regAccelConfig_FChoic_B(uint8_t x) { return ((x&3)<<2); }
	static unsigned regAccelConfig_A_Dlpf_Cfg(uint8_t x) { return ((x&3)<<0); }
	const  unsigned regLpAccelOdr = 0x1e;
	static unsigned regLpAccelOdr_Lposc_Clksel(uint8_t x) { return (x&0xf); }
	const  unsigned regLpAccelOdr_Lposc_Clksel_0_24Hz  = 0;
	const  unsigned regLpAccelOdr_Lposc_Clksel_0_49Hz  = 1;
	const  unsigned regLpAccelOdr_Lposc_Clksel_0_98Hz  = 2;
	const  unsigned regLpAccelOdr_Lposc_Clksel_1_95Hz  = 3;
	const  unsigned regLpAccelOdr_Lposc_Clksel_3_91Hz  = 4;
	const  unsigned regLpAccelOdr_Lposc_Clksel_7_81Hz  = 5;
	const  unsigned regLpAccelOdr_Lposc_Clksel_15_63Hz = 6;
	const  unsigned regLpAccelOdr_Lposc_Clksel_31_25Hz = 7;
	const  unsigned regLpAccelOdr_Lposc_Clksel_62_50Hz = 8;
	const  unsigned regLpAccelOdr_Lposc_Clksel_125Hz   = 9;
	const  unsigned regLpAccelOdr_Lposc_Clksel_250Hz   = 10;
	const  unsigned regLpAccelOdr_Lposc_Clksel_500Hz   = 11;
	const  unsigned regWomThr = 0x1f;
	const  unsigned regIntPinCfg = 0x37;
	const  unsigned regIntPinCfg_ActiveLow = (1<<7);
	const  unsigned regIntPinCfg_OpenDrain = (1<<6);
	const  unsigned regIntPinCfg_Latch_Int_En = (1<<5);
	const  unsigned regIntPinCfg_Int_AnyRead2Clear = (1<<4);
	const  unsigned regIntPinCfg_ActiveLow_Fsync = (1<<3);
	const  unsigned regIntPinCfg_Fsync_Int_Mode_En = (1<<2);
	const  unsigned regIntPinCfg_Bypass_En = (1<<1);
	const  unsigned regIntEnable = 0x38;
	const  unsigned regIntEnable_WOM_En = (1<<6);
	const  unsigned regAccel = 0x3b;
	const  unsigned regTemp = 0x41;
	const  unsigned regGyro = 0x43;
	const  unsigned regMotDetectCtrl = 0x69;
	const  unsigned regMotDetectCtrl_Accel_Int_El_En = (1<<7);
	const  unsigned regMotDetectCtrl_Accel_Int_El_Mode = (1<<6);
	const  unsigned regPwrMgmt = 0x6b;
	const  unsigned regPwrMgmt_Reset = (1<<15);
	const  unsigned regPwrMgmt_Cycle = (1<<14);
	const  unsigned regPwrMgmt_Sleep = (1<<13);
	const  unsigned regPwrMgmt_Gyro_StandBy = (1<<12);
	const  unsigned regPwrMgmt_Pd_Stat = (1<<11);
	static unsigned regPwrMgmt_ClkSel(uint8_t x) { return ((x&7)<<8); }
	const  unsigned regPwrMgmt_Dis_XAccel = (1<<5);
	const  unsigned regPwrMgmt_Dis_YAccel = (1<<4);
	const  unsigned regPwrMgmt_Dis_ZAccel = (1<<3);
	const  unsigned regPwrMgmt_Dis_XGyro = (1<<2);
	const  unsigned regPwrMgmt_Dis_YGyro = (1<<1);
	const  unsigned regPwrMgmt_Dis_ZGyro = (1<<0);

	nrfx_spim_t mSpimInstance;
	nrfx_spim_config_t mSpimConfig;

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

	bool SetReg8(uint8_t addr, uint8_t value)
	{ return Access1Reg8(addr, false, &value); }

	bool SetReg16(uint8_t addr, uint16_t value)
	{ return Access1Reg16(addr, false, &value); }

	bool GetReg8(uint8_t addr, uint8_t *value)
	{ return Access1Reg8(addr, true, value); }

	bool GetReg8(uint8_t addr, uint16_t *value)
	{ return Access1Reg16(addr, true, value); }
};

