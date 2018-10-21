#pragma once

#include "nrfx_twim.h"

#include <cstdint>
#include <vector>

#define DisplayCommand(...) I2cXfer({0x00, __VA_ARGS__})

class Display {
public:
	Display(uint32_t sck, uint32_t sda, bool flipShortEdge=false, bool flipLongEdge=false);
	~Display(void);

	void Clear(void);
	nrfx_err_t PutChar(const char c);
	ssize_t Write(const char *data, int len);

	void Off(void)			{ DisplayCommand(0xae); };
	void On(void)			{ DisplayCommand(0xaf); };
	void ColorNormal(void)		{ DisplayCommand(0xa6); };
	void ColorInvert(void)		{ DisplayCommand(0xa7); };
	void HideDisplay(void)		{ ColorInvert(); DisplayCommand(0xa5); };
	void ShowDisplay(void)		{ DisplayCommand(0xa4); ColorNormal(); };

	void SetCursorPosition(unsigned col, unsigned page);

	void Test(void);

private:
	const unsigned mDisplayWidth;
	const unsigned mDisplayHeight;
	const unsigned mColumnCount;
	const unsigned mLineCount;
	bool mFlippedShortEdge;
	bool mFlippedLongEdge;

	uint8_t mAddress;

	unsigned mCursorX;
	unsigned mCursorY;

	nrfx_twim_t mTwimInstance;
	nrfx_twim_config_t mTwimConfig;

	nrfx_err_t I2cXfer(const uint8_t *buf, size_t len)
	{
		return  nrfx_twim_tx(&mTwimInstance, mAddress, buf, len, false);
	}

	nrfx_err_t I2cXfer(const std::vector<uint8_t> & payload)
	{
		return I2cXfer(&payload[0], payload.size());
	}

	void Init(void);
	void AdvanceCursorPosition(void);
	bool CorrectCursorPosition(void);
	void ApplyCursorPosition(void);
};

