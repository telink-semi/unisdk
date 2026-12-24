#ifndef TLK_API_SLEEP_H_
#define TLK_API_SLEEP_H_

#if TLK_IS_DISABLED(CONFIG_TLK_API_SLEEP)
#warning Sleep API is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

/**
 * @brief     Sleeps for the given time.
 * @details   Without an OS the CPU sleeps through the PM (if enabled) or waits for the MTIMER
 *            interrupt. Under an OS the calling task is delayed (rounded up to whole OS ticks) and
 *            the other tasks run; before the scheduler starts it busy-waits.
 * @param     duration_ms - sleep duration in milliseconds.
 * @return    None.
 */
void tlk_api_sleep(uint32_t duration_ms);

#endif
