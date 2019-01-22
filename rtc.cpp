
#include <cstdio>

#include "rtc.h"

uint32_t epoch = 0;

void printTime(void)
{
	uint32_t seconds = epoch/8;
	uint32_t minutes = seconds / 60;
	seconds = seconds % 60;
	uint32_t hours = minutes / 60;
	minutes = minutes % 60;

	printf("%02lu:%02lu:%02lu\r\n", hours, minutes, seconds);
}

void rtcEventHandler(nrfx_rtc_int_type_t int_type)
{
	if(NRFX_RTC_INT_TICK == int_type)
		epoch += 1;
}

void clockEventHandler(nrfx_clock_evt_type_t event)
{
	(void) event;
}

void initRtc(nrfx_rtc_t *rtcInstance)
{
	nrfx_rtc_config_t rtcConfig;

	nrfx_clock_init(clockEventHandler);
	nrf_clock_lf_src_set((nrf_clock_lfclk_t)NRFX_CLOCK_CONFIG_LF_SRC);
	nrfx_clock_lfclk_start();

	while(!nrfx_clock_lfclk_is_running()) {
		printf("wait for LFCLK.\r\n");
		nrfx_coredep_delay_us(10000);
	}

#define RTCI 0
	rtcInstance->p_reg = NRFX_CONCAT_2(NRF_RTC, RTCI);
	rtcInstance->irq = NRFX_CONCAT_3(RTC, RTCI, _IRQn);
	rtcInstance->instance_id = NRFX_CONCAT_3(NRFX_RTC, RTCI, _INST_IDX);
	rtcInstance->cc_channel_count = NRF_RTC_CC_CHANNEL_COUNT(RTCI);

	rtcConfig.prescaler = RTC_FREQ_TO_PRESCALER(8);
	rtcConfig.interrupt_priority = NRFX_RTC_DEFAULT_CONFIG_IRQ_PRIORITY;
	rtcConfig.tick_latency = NRFX_RTC_DEFAULT_CONFIG_RELIABLE;
	rtcConfig.reliable = NRFX_RTC_US_TO_TICKS(NRFX_RTC_MAXIMUM_LATENCY_US,
								NRFX_RTC_DEFAULT_CONFIG_FREQUENCY);

	nrfx_rtc_init(rtcInstance, &rtcConfig, rtcEventHandler);
	nrfx_rtc_tick_enable(rtcInstance, true);
	nrfx_rtc_enable(rtcInstance);
}
