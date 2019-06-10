#pragma once

#include "nrfx_twim.h"
#include "nrfx_gpiote.h"

#include <cstdint>
#include <vector>

#define SSD1306DisplayCommand(...) I2cXfer({0x00, __VA_ARGS__})

class Ssd1306I2cDisplay {
public:
	Ssd1306I2cDisplay(nrfx_twim_t *twimInstance, bool flipLongEdge=false);
	~Ssd1306I2cDisplay(void);

	void Clear(void);
	void ClearColumnsAfterCursor(bool keepCursorPosition = true);
	void ClearLinesAfterCursor(void);
	void ClearAfterCursor(void);
	bool PutChar(char const c);
	int Write(char const *data, int const len);

	void Off(void)			{ SSD1306DisplayCommand(0xae); };
	void On(void)			{ SSD1306DisplayCommand(0xaf); };
	void ColorNormal(void)		{ SSD1306DisplayCommand(0xa6); };
	void ColorInvert(void)		{ SSD1306DisplayCommand(0xa7); };
	void HideDisplay(void)		{ SSD1306DisplayCommand(0xa5); };
	void ShowDisplay(void)		{ SSD1306DisplayCommand(0xa4); };

	void CursorSetPosition(unsigned col, unsigned page);

	void Test(void);
private:
	unsigned const mDisplayWidth;
	unsigned const mDisplayHeight;
	unsigned const mColumnCount;
	unsigned const mLineCount;
	bool const mFlipLongEdge;
	uint8_t const mAddress;

	uint8_t const mClearCommand[33];

	nrfx_twim_t *mTwimInstance;

	unsigned mCursorX;
	unsigned mCursorY;
	unsigned mViewPortY;


	void Init(void);

	void CursorApplyPosition(void);

	bool I2cXfer(uint8_t const *buf, size_t len)
	{
		return NRFX_SUCCESS == nrfx_twim_tx(mTwimInstance, mAddress, buf, len, false);
	}

	bool I2cXfer(std::vector<uint8_t> const & payload)
	{
		return I2cXfer(&payload[0], payload.size());
	}

	void SetViewPortY(unsigned y)
	{
		mViewPortY = y % mDisplayHeight;
		SSD1306DisplayCommand(uint8_t(0x40 + mViewPortY));
	}
};

