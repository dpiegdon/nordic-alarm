
#include <cstdio>

#include "display.h"

Display::Display(uint32_t sck, uint32_t sda, bool flipShortEdge, bool flipLongEdge)
	: mFlippedShortEdge(flipShortEdge)
	, mFlippedLongEdge(flipLongEdge)
	, mAddress(0x3c)
{
	mTwimInstance.p_twim       = NRF_TWIM1;
	mTwimInstance.drv_inst_idx = NRFX_TWIM1_INST_IDX;

	mTwimConfig.scl = sck;
	mTwimConfig.sda = sda;
	mTwimConfig.frequency = (nrf_twim_frequency_t)104857600; // magic value for 400 KHz
	mTwimConfig.interrupt_priority = NRFX_TWIM_DEFAULT_CONFIG_IRQ_PRIORITY;
	mTwimConfig.hold_bus_uninit = NRFX_TWIM_DEFAULT_CONFIG_HOLD_BUS_UNINIT;

	nrfx_err_t r;
	if(NRFX_SUCCESS != (r = nrfx_twim_init(&mTwimInstance, &mTwimConfig, NULL, NULL))) {
		printf("twim init failed: %s\r\n",
				(r == NRFX_ERROR_INVALID_STATE) ? "invalid state" :
				(r == NRFX_ERROR_BUSY) ? "busy" :
				"?");
		while(1) { };
	}

	nrfx_twim_enable(&mTwimInstance);
	Init();
}

/*
Display::~Display(void)
{
	nrfx_twim_disable(&mTwimInstance);
}
*/

void Display::Init(void)
{
	//DisplayCommand(0xa8, 63);	// multiplex ratio := 63
	DisplayCommand(0xd3, 0);	// disable display, start line := COM0
	//DisplayCommand(0x40);		// start line := COM0
	//DisplayCommand(0xa0);		// map column adr 0 to SEG0
	if(mFlippedShortEdge)
		DisplayCommand(0xc8);	// COM output scan direction := inverted
	else
		DisplayCommand(0xc0);	// COM output scan direction := normal mode
	DisplayCommand(0xda, 0x12);	// "alternative" COM pin config, disable COM left/right remap
	DisplayCommand(0x81, 127);	// set contrast for to 127
	DisplayCommand(0xa4);		// disable entire display on (?)
	DisplayCommand(0xd5, 0x80);	// set OSC frequency: DIV=1, F=0b1000 (400 KHz?)
	DisplayCommand(0x8d, 0x14);	// enable charge pump regulator during display on
	DisplayCommand(0x20, 0);	// set horizontal addressing mode
	On();
	Clear();
}

void Display::Clear(void)
{
	uint8_t clear[] = {
		0x40,
		0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00,
	};
	HideDisplay();
	for(unsigned i = 0; i < (128*64 / 8 / (sizeof(clear)-1)); ++i)
		I2cXfer(clear, sizeof(clear));
	ShowDisplay();
}

void Display::Test(void)
{
	uint8_t buf[2] = { 0x40, 0x00 };
	//nrfx_coredep_delay_us(1000000);

	for(unsigned i = 0; i < (128*64 / 8 / (sizeof(buf)-1))-1; ++i) { // FIXME -1
		buf[1] = i;
		I2cXfer(buf, sizeof(buf));
	}

}

