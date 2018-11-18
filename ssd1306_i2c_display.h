#pragma once

#include "nrfx_twim.h"
#include "nrfx_gpiote.h"

#include <cstdint>
#include <vector>

#define SSD1306DisplayCommand(...) I2cXfer({0x00, __VA_ARGS__})

class Ssd1306I2cDisplay {
public:
	Ssd1306I2cDisplay(nrfx_gpiote_pin_t sck, nrfx_gpiote_pin_t sda, bool flipShortEdge=false, bool flipLongEdge=false);
	~Ssd1306I2cDisplay(void);

	void Clear(void);
	nrfx_err_t PutChar(char const c);
	int Write(char const *data, int const len);

	void Off(void)			{ SSD1306DisplayCommand(0xae); };
	void On(void)			{ SSD1306DisplayCommand(0xaf); };
	void ColorNormal(void)		{ SSD1306DisplayCommand(0xa6); };
	void ColorInvert(void)		{ SSD1306DisplayCommand(0xa7); };
	void HideDisplay(void)		{ ColorInvert(); SSD1306DisplayCommand(0xa5); };
	void ShowDisplay(void)		{ SSD1306DisplayCommand(0xa4); ColorNormal(); };

	void CursorSetPosition(unsigned col, unsigned page);

private:
	unsigned const mDisplayWidth;
	unsigned const mDisplayHeight;
	unsigned const mColumnCount;
	unsigned const mLineCount;
	bool const mFlippedShortEdge;
	bool const mFlippedLongEdge;
	uint8_t const mAddress;

	uint8_t const mClearCommand[17];

	nrfx_twim_t mTwimInstance;
	nrfx_twim_config_t mTwimConfig;

	unsigned mCursorX;
	unsigned mCursorY;
	unsigned mViewPortY;


	void Init(void);

	void CursorApplyPosition(void);

	nrfx_err_t I2cXfer(uint8_t const *buf, size_t len)
	{
		return  nrfx_twim_tx(&mTwimInstance, mAddress, buf, len, false);
	}

	nrfx_err_t I2cXfer(std::vector<uint8_t> const & payload)
	{
		return I2cXfer(&payload[0], payload.size());
	}

	void SetViewPortY(unsigned y)
	{
		mViewPortY = y % mDisplayHeight;
		SSD1306DisplayCommand(uint8_t(0x40 + mViewPortY));
	}
};

