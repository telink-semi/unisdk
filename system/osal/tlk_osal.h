#ifndef TLK_OSAL_H_
#define TLK_OSAL_H_

/* Common OS definitions, valid with and without OS */

#if TLK_IS_DISABLED(CONFIG_TLK_OS)

#define TLK_OSAL_MAX_DELAY 0
#define TLK_OSAL_NO_WAIT   0

#define TLK_OSAL_US_TO_TICKS(us) 0

#elif TLK_IS_ENABLED(CONFIG_TLK_FREERTOS_KERNEL)

#include <FreeRTOS.h>

#define TLK_OSAL_MAX_DELAY portMAX_DELAY
#define TLK_OSAL_NO_WAIT   0

/* Rounds up, so a short timeout doesn't become TLK_OSAL_NO_WAIT */
#define TLK_OSAL_US_TO_TICKS(us)                                                                   \
    ((TickType_t) (((uint64_t) (us) * configTICK_RATE_HZ + 999999ULL) / 1000000ULL))

#else

#error Unrecognized OS

#endif

#endif
