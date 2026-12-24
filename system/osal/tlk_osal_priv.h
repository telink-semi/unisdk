#ifndef TLK_OSAL_PRIV_H_
#define TLK_OSAL_PRIV_H_

/*
 * SDK-private OS primitives: for SDK drivers and system modules only, not for applications.
 * They may compile to nothing where no synchronization is needed (no OS, or an OS whose own
 * driver layer already synchronizes), so they give no guarantees outside the SDK.
 */

#include "core/include/tlk_core.h"
#include "system/osal/tlk_osal.h"

/*
 * Critical section against interrupts that may contain OS calls (e.g. a mutex take/give in
 * driver APIs):
 *   uint32_t key = TLK_OSAL_PRIV_CRITICAL_ENTER();
 *   ...
 *   TLK_OSAL_PRIV_CRITICAL_EXIT(key);
 * Rules: only in a task (or before the scheduler starts), never in an ISR, and never inside a
 * section disabled with tlk_core_interrupt_disable(). Nesting with each other is fine, and a raw
 * section inside it as well. Hardware-only sections without OS calls keep using the raw
 * tlk_core_interrupt_disable/restore.
 */

#if TLK_IS_DISABLED(CONFIG_TLK_OS)

#define TLK_OSAL_PRIV_CRITICAL_ENTER()   ((uint32_t) tlk_core_interrupt_disable())
#define TLK_OSAL_PRIV_CRITICAL_EXIT(key) tlk_core_interrupt_restore(key)

#define TLK_OSAL_PRIV_MUTEX_DEFINE(name)
#define TLK_OSAL_PRIV_MUTEX_ASSIGN(name)

/* Always succeeds, so `if (!TLK_OSAL_PRIV_..._TAKE(...))` checks compile away */
static inline __attribute__((unused)) int tlk_osal_priv_take_stub(void)
{
    return 1;
}

#define TLK_OSAL_PRIV_MUTEX_TAKE(mutex, time) tlk_osal_priv_take_stub()
#define TLK_OSAL_PRIV_MUTEX_GIVE(mutex)

/* Nothing to wait for without an OS: the caller polls instead */
static inline __attribute__((unused)) bool tlk_osal_priv_can_block(void)
{
    return false;
}

#define TLK_OSAL_PRIV_DELAY(ticks) ((void) (ticks))

#define TLK_OSAL_PRIV_SEMAPHORE_DEFINE(name)
#define TLK_OSAL_PRIV_SEMAPHORE_ASSIGN(name)

#define TLK_OSAL_PRIV_SEMAPHORE_TAKE(semaphore, time) tlk_osal_priv_take_stub()
#define TLK_OSAL_PRIV_SEMAPHORE_GIVE(semaphore)

#define TLK_OSAL_PRIV_INIT(name) static inline __attribute__((unused)) void name##_os_init(void)

#elif TLK_IS_ENABLED(CONFIG_TLK_FREERTOS_KERNEL)

#include "common/include/tlk_init.h"
#include <semphr.h>
#include <task.h>

/*
 * The objects are allocated statically when the kernel supports it, so the SDK works in the
 * static-only builds and doesn't depend on the heap size otherwise.
 */
typedef struct
{
    SemaphoreHandle_t handle;
#if configSUPPORT_STATIC_ALLOCATION
    StaticSemaphore_t storage;
#endif
} tlk_osal_priv_sem_t;

typedef tlk_osal_priv_sem_t tlk_osal_priv_mutex_t;
typedef tlk_osal_priv_sem_t tlk_osal_priv_semaphore_t;

#if configSUPPORT_STATIC_ALLOCATION
#define TLK_OSAL_PRIV_MUTEX_ASSIGN(name)                                                           \
    (name).handle = xSemaphoreCreateMutexStatic(&(name).storage)
#define TLK_OSAL_PRIV_SEMAPHORE_ASSIGN(name)                                                       \
    (name).handle = xSemaphoreCreateBinaryStatic(&(name).storage)
#else
#define TLK_OSAL_PRIV_MUTEX_ASSIGN(name)     (name).handle = xSemaphoreCreateMutex()
#define TLK_OSAL_PRIV_SEMAPHORE_ASSIGN(name) (name).handle = xSemaphoreCreateBinary()
#endif

/* Set by the port's trap glue (port/tlk_freertos_port.c) */
extern volatile uint32_t tlk_freertos_trap_nesting;

/* True in any trap (PLIC and software ISRs, exceptions), unlike tlk_plic_is_in_isr() */
static inline bool tlk_osal_priv_is_in_isr(void)
{
    return tlk_freertos_trap_nesting != 0;
}

/*
 * A task inside a raw interrupt-disabled section. The port's critical section is a plain counter
 * (xCriticalNesting): its exit enables the interrupts at nesting 0 instead of restoring the
 * previous state, so an OS call there would enable them.
 */
static inline bool tlk_osal_priv_is_in_raw_critical(void)
{
    return !tlk_core_interrupt_is_enabled() && !tlk_osal_priv_is_in_isr() &&
           (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) && (xCriticalNesting == 0);
}

/* The caller may block (e.g. wait for another task): a task with the scheduler running and the
 * interrupts enabled */
static inline bool tlk_osal_priv_can_block(void)
{
    return (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) && !tlk_osal_priv_is_in_isr() &&
           tlk_core_interrupt_is_enabled();
}

/* Blocks the calling task for the given OS ticks, only where tlk_osal_priv_can_block() */
#define TLK_OSAL_PRIV_DELAY(ticks) vTaskDelay(ticks)

/*
 * Task-only APIs (take, mutex give) check that they run:
 * - not in a trap: the RISC-V port has no portASSERT_IF_IN_ISR(), the misuse corrupts the kernel;
 * - not in a raw interrupt-disabled section: it would be silently broken (see above).
 * Uses configASSERT(), so it compiles away when the kernel asserts are disabled as well. Expanded
 * in the TAKE/GIVE macros, not in the inline functions, so the assert reports the caller's file and
 * line.
 */
#if TLK_IS_ENABLED(CONFIG_TLK_OSAL_USAGE_ASSERT)
#define TLK_OSAL_PRIV_ASSERT_TASK_USAGE()                                                          \
    do                                                                                             \
    {                                                                                              \
        configASSERT(!tlk_osal_priv_is_in_isr());                                                  \
        configASSERT(!tlk_osal_priv_is_in_raw_critical());                                         \
    } while (0)
#else
#define TLK_OSAL_PRIV_ASSERT_TASK_USAGE() ((void) 0)
#endif

/*
 * The kernel's critical section, task-only like the take (checked by the same assert): in a trap
 * its exit would enable the interrupts (nesting), inside a raw section it would enable them for the
 * rest of that section. Before the scheduler starts the interrupts stay disabled after the exit,
 * as after any kernel call there. The key is only for the no-OS build.
 */
#define TLK_OSAL_PRIV_CRITICAL_ENTER()                                                             \
    __extension__({                                                                                \
        TLK_OSAL_PRIV_ASSERT_TASK_USAGE();                                                         \
        taskENTER_CRITICAL();                                                                      \
        (uint32_t) 0;                                                                              \
    })
#define TLK_OSAL_PRIV_CRITICAL_EXIT(key)                                                           \
    do                                                                                             \
    {                                                                                              \
        (void) (key);                                                                              \
        taskEXIT_CRITICAL();                                                                       \
    } while (0)

/*
 * Blocking is possible only while the scheduler runs and the interrupts are enabled. Before it
 * starts, while it's suspended (e.g. the PM hooks in the tickless idle) or inside a critical
 * section (e.g. tlk_pm_sleep() called by a task) the take doesn't wait: the kernel would assert on
 * a timeout, or switch tasks inside the critical section. Nothing can release the object there, so
 * a blocking take must succeed at once.
 *
 * Shared by mutexes and semaphores, and task-only for both. That's stricter than the kernel for
 * semaphores: a no-wait take from an ISR is allowed with xSemaphoreTakeFromISR(), but the SDK
 * doesn't need it (ISRs only give). If it ever does, add that branch for semaphores only, mutexes
 * can't be used from an ISR at all.
 */
static inline BaseType_t tlk_osal_priv_take(SemaphoreHandle_t handle, TickType_t time)
{
    if ((xTaskGetSchedulerState() != taskSCHEDULER_RUNNING) || !tlk_core_interrupt_is_enabled())
    {
        BaseType_t taken = xSemaphoreTake(handle, 0);

        configASSERT((taken == pdTRUE) || (time == 0));
        return taken;
    }

    return xSemaphoreTake(handle, time);
}

#define TLK_OSAL_PRIV_MUTEX_DEFINE(name) tlk_osal_priv_mutex_t name

/* Statement expressions (GNU C): the takes are used as values, e.g. `if (!..._TAKE(...))` */
#define TLK_OSAL_PRIV_CHECKED_TAKE(handle, time)                                                   \
    __extension__({                                                                                \
        TLK_OSAL_PRIV_ASSERT_TASK_USAGE();                                                         \
        tlk_osal_priv_take((handle), (time));                                                      \
    })

#define TLK_OSAL_PRIV_MUTEX_TAKE(mutex, time) TLK_OSAL_PRIV_CHECKED_TAKE((mutex).handle, time)
/* A mutex has an owner task, so it can't be given from a trap even with the FromISR variant */
#define TLK_OSAL_PRIV_MUTEX_GIVE(mutex)                                                            \
    __extension__({                                                                                \
        TLK_OSAL_PRIV_ASSERT_TASK_USAGE();                                                         \
        xSemaphoreGive((mutex).handle);                                                            \
    })

#define TLK_OSAL_PRIV_SEMAPHORE_DEFINE(name) tlk_osal_priv_semaphore_t name

#define TLK_OSAL_PRIV_SEMAPHORE_TAKE(semaphore, time)                                              \
    TLK_OSAL_PRIV_CHECKED_TAKE((semaphore).handle, time)
/*
 * The plain give exits its critical section by enabling the interrupts (the port doesn't restore
 * the previous state), so it's used only in a task with the interrupts enabled. Otherwise the
 * FromISR variant is used: on this port it doesn't touch MIE and never yields itself.
 * - A trap (PLIC or software ISR, exception): the yield is requested on exit.
 * - Interrupts disabled (a caller's critical section, before the scheduler starts): no yield, the
 *   woken task runs at the next tick or yield.
 */
#define TLK_OSAL_PRIV_SEMAPHORE_GIVE(semaphore)                                                    \
    do                                                                                             \
    {                                                                                              \
        if (tlk_osal_priv_is_in_isr())                                                             \
        {                                                                                          \
            BaseType_t woken = pdFALSE;                                                            \
            xSemaphoreGiveFromISR((semaphore).handle, &woken);                                     \
            portYIELD_FROM_ISR(woken);                                                             \
        }                                                                                          \
        else if (!tlk_core_interrupt_is_enabled())                                                 \
        {                                                                                          \
            xSemaphoreGiveFromISR((semaphore).handle, NULL);                                       \
        }                                                                                          \
        else                                                                                       \
        {                                                                                          \
            xSemaphoreGive((semaphore).handle);                                                    \
        }                                                                                          \
    } while (0)

/*
 * Tasks (OS builds only, there is no no-OS variant). Defined at file scope:
 *   TLK_OSAL_PRIV_TASK_DEFINE(name, stack_size_bytes);
 *   TLK_OSAL_PRIV_TASK_CREATE(name, entry, arg, priority); // void entry(void* arg), never returns
 * The priority is the native OS value.
 */
typedef struct
{
    TaskHandle_t handle;
#if configSUPPORT_STATIC_ALLOCATION
    StaticTask_t storage;
#endif
} tlk_osal_priv_task_t;

#if configSUPPORT_STATIC_ALLOCATION
#define TLK_OSAL_PRIV_TASK_DEFINE(name, stack_size)                                                \
    static StackType_t          name##_stack[(stack_size) / sizeof(StackType_t)];                  \
    static tlk_osal_priv_task_t name

#define TLK_OSAL_PRIV_TASK_CREATE(name, entry, arg, priority)                                      \
    (name).handle = xTaskCreateStatic((entry),                                                     \
                                      #name,                                                       \
                                      sizeof(name##_stack) / sizeof(StackType_t),                  \
                                      (arg),                                                       \
                                      (priority),                                                  \
                                      name##_stack,                                                \
                                      &(name).storage)
#else
#define TLK_OSAL_PRIV_TASK_DEFINE(name, stack_size)                                                \
    enum                                                                                           \
    {                                                                                              \
        name##_stack_depth = (stack_size) / sizeof(StackType_t)                                    \
    };                                                                                             \
    static tlk_osal_priv_task_t name

#define TLK_OSAL_PRIV_TASK_CREATE(name, entry, arg, priority)                                      \
    xTaskCreate((entry), #name, name##_stack_depth, (arg), (priority), &(name).handle)
#endif

#define TLK_OSAL_PRIV_INIT(name)                                                                   \
    static void name##_os_init(void);                                                              \
    TLK_REGISTER_PRE_INIT(name##_os_init, TLK_INIT_LEVEL_SYSTEM, TLK_INIT_PRIORITY_LOW)            \
    static void name##_os_init(void)

#else

#error Unrecognized OS

#endif

#endif
