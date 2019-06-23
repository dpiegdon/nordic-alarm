#pragma once

#include "nrfx_twim.h"
#include "nrfx_gpiote.h"

#include <cstdint>
#include <vector>

namespace embedded_drivers {

#define SSD1306DisplayCommand(...) I2cTx({0x00, __VA_ARGS__})

	class Ssd1306I2cDisplay {
	public:
		Ssd1306I2cDisplay(void * sleepMsecsContext,
				void(*sleepMsecs)(void * context, unsigned msecs),
				void * mI2cContext,
				bool(*i2cTx)(void * context, uint8_t address, const uint8_t * buffer, size_t len),
				bool(*i2cRx)(void * context, uint8_t address, uint8_t * buffer, size_t len),
				bool flipLongEdge=false);
		~Ssd1306I2cDisplay(void);

		void Clear(void);
		void ClearColumnsAfterCursor(bool fixCursorPosition = true);
		void ClearLinesAfterCursor(bool fixCursorPosition = true);
		void ClearAfterCursor(bool resetCursorToNull = true);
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

		unsigned mCursorX;
		unsigned mCursorY;
		unsigned mViewPortY;

		void * mSleepMsecsContext;
		void(*mSleepMsecs)(void * context, unsigned msecs);
		void * mI2cContext;
		bool(*mI2cTx)(void * context, uint8_t address, const uint8_t * buffer, size_t len);
		bool(*mI2cRx)(void * context, uint8_t address, uint8_t * buffer, size_t len);

		void Init(void);

		void CursorApplyPosition(void);

		bool I2cTx(const uint8_t * buf, size_t len)
		{
			return mI2cTx(mI2cContext, mAddress, buf, len);
		}

		bool I2cTx(std::vector<uint8_t> const & payload)
		{
			return I2cTx(&payload[0], payload.size());
		}

		void SetViewPortY(unsigned y)
		{
			mViewPortY = y % mDisplayHeight;
			SSD1306DisplayCommand(uint8_t(0x40 + mViewPortY));
		}

		void SleepMsecs(unsigned msecs)
		{
			mSleepMsecs(mSleepMsecsContext, msecs);
		}
	};

} // end of namespace embedded_drivers

