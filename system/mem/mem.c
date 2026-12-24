#if TLK_IS_ENABLED(CONFIG_TLK_MEMORY_HEAP)

#include "system/debug/log/tlk_log.h"

#include <stddef.h>

extern char __tlk_heap_start[];
extern char __tlk_heap_end[];

/* The program break: the end of the memory given to malloc() so far */
static char* tlk_heap_break = __tlk_heap_start;

TLK_LOG_CREATE(mem_log, "MEM POOL");

void* _sbrk(ptrdiff_t incr)
{
    char* prev_break = tlk_heap_break;

    if (incr > (__tlk_heap_end - tlk_heap_break))
    {
        TLK_LOG_ERROR(mem_log,
                      "Dynamic memory out of range: requested: %d, available: %d",
                      (int) incr,
                      (int) (__tlk_heap_end - tlk_heap_break));
        return (void*) -1;
    }

    tlk_heap_break += incr;
    return prev_break;
}

#endif

#if TLK_IS_ENABLED(CONFIG_TLK_MEMORY_STACK_PROTECTION)

#include "common/include/tlk_init.h"
#include "core/include/tlk_core.h"

extern char _STACK_TOP[];
extern char _STACK_BOTTOM[];

#if TLK_IS_ENABLED(CONFIG_TLK_MEMORY_STACK_TOS_CHECK)
#if TLK_IS_ENABLED(CONFIG_TLK_PM_RAM_RETENTION_ENABLE)

static uintptr_t tlk_memory_tos = (uintptr_t) _STACK_TOP;

#define TLK_MEMORY_TOS_BOUND tlk_memory_tos

#else

#define TLK_MEMORY_TOS_BOUND (uintptr_t) _STACK_TOP

#endif
#endif

static void tlk_memory_stack_protection_init(void)
{
    tlk_mhsp_ctl_e feat = (TLK_MHSP_CTL_U_EN | TLK_MHSP_CTL_S_EN | TLK_MHSP_CTL_M_EN) |
                          (TLK_MHSP_CTL_OVF_EN | TLK_MHSP_CTL_UDF_EN);

    tlk_core_mhsp_set_ctr(0);
    tlk_core_msp_set_base((unsigned) _STACK_TOP);

#if TLK_IS_ENABLED(CONFIG_TLK_MEMORY_STACK_TOS_CHECK)
    tlk_core_msp_set_bound(TLK_MEMORY_TOS_BOUND);
    feat |= TLK_MHSP_CTL_SCHM_SEL;
#else
    tlk_core_msp_set_bound((unsigned) _STACK_BOTTOM);
#endif

    tlk_core_mhsp_set_ctr(feat);
}

TLK_REGISTER_PRE_INIT(tlk_memory_stack_protection_init, TLK_INIT_LEVEL_SYSTEM,
                      TLK_INIT_PRIORITY_HIGH)
TLK_REGISTER_AFTER_SLEEP(tlk_memory_stack_protection_init, TLK_INIT_LEVEL_SYSTEM,
                         TLK_INIT_PRIORITY_HIGH)

#if TLK_IS_ENABLED(CONFIG_TLK_MEMORY_STACK_TOS_CHECK) &&                                           \
    TLK_IS_ENABLED(CONFIG_TLK_PM_RAM_RETENTION_ENABLE)

static void tlk_memory_save_tos(void)
{
    tlk_memory_tos = tlk_core_msp_get_bound();
}

TLK_REGISTER_BEFORE_SLEEP(tlk_memory_save_tos, TLK_INIT_LEVEL_DRIVER, TLK_INIT_PRIORITY_LOW)

#endif

#endif
