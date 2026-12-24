#include "system/debug/log/tlk_log.h"
#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_mtimer.h"
#include "properties/tlk_mtimer.h"
#include "system/osal/tlk_osal_priv.h"
#include <stdio.h>
#include <string.h>

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_COLORING)
#define COL_RESET  "\x1b[0m"
#define COL_RED    "\x1b[31m"
#define COL_GREEN  "\x1b[32m"
#define COL_YELLOW "\x1b[33m"
#define COL_BLUE   "\x1b[34m"
#define COL_MAG    "\x1b[35m"
#define COL_CYAN   "\x1b[36m"
#define COL_GRAY   "\x1b[90m"
#else
#define COL_RESET  ""
#define COL_RED    ""
#define COL_GREEN  ""
#define COL_YELLOW ""
#define COL_BLUE   ""
#define COL_MAG    ""
#define COL_CYAN   ""
#define COL_GRAY   ""
#endif

#define TLK_DEBUG_LOG_MALFORMED_MESSAGE "[Malformed message]"
#define TLK_DEBUG_LOG_MAX_PREFIX_EXAMPLE                                                           \
    "[12345.123.123]:[LONG_MODULE_NAME]:[" COL_YELLOW "WARN" COL_RESET "]:[ISR]: "
#define TLK_DEBUG_LOG_PREFIX_MAX_LEN (sizeof(TLK_DEBUG_LOG_MAX_PREFIX_EXAMPLE) - 1)

typedef enum
{
    TLK_LOG_SLOT_FREE,
    TLK_LOG_SLOT_RESERVED,
    TLK_LOG_SLOT_READY,
} tlk_log_slot_state_t;

typedef struct
{
    uint64_t    mtime;
    const char* module;
    const char* message; // Must be a valid null-terminated string
    uint16_t    dropped_after;
    uint8_t     level; // tlk_log_level_t
    uint8_t     state; // tlk_log_slot_state_t
    bool        is_isr;
} tlk_log_event_t;

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)

static uint16_t        tlk_debug_log_widx = 0;
static uint16_t        tlk_debug_log_ridx = 0;
static tlk_log_event_t tlk_debug_log_queue_buf[CONFIG_TLK_DEBUG_LOG_QUEUE_SIZE];
static char            tlk_debug_log_message_buf[CONFIG_TLK_DEBUG_LOG_QUEUE_SIZE]
                                                [CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE];

#endif

// Size explanation: max prefix length (without null-terminator) + buffer size (which includes
// null-terminator, and since it isn't required here, we can reuse it for '\r') + 1 byte for '\n'.
#define TLK_DEBUG_LOG_IM_BUFFER_SIZE                                                               \
    (TLK_DEBUG_LOG_PREFIX_MAX_LEN + CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE + 1)

// Intermediate buffer for the logger backend before sending. Doesn't require null-terminator.
// Chip should not sleep during sending log, so we can utilize the non-retention memory here.
__attribute__((
    section(".noinit_nonret"))) static char tlk_debug_log_im_buf[TLK_DEBUG_LOG_IM_BUFFER_SIZE];

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PANIC)

// Separate intermediate buffer for the panic logs, so a panic that happens while a regular log
// is formatted in tlk_debug_log_im_buf doesn't corrupt it.
__attribute__((section(
    ".noinit_nonret"))) static char tlk_debug_log_panic_im_buf[TLK_DEBUG_LOG_IM_BUFFER_SIZE];

volatile bool tlk_debug_log_is_panic = false;

#else

#define tlk_debug_log_panic_im_buf tlk_debug_log_im_buf
#define tlk_debug_log_is_panic     false

#endif

#if TLK_IS_ENABLED(CONFIG_TLK_OS)

// Serializes the output: formatting into tlk_debug_log_im_buf and writing it to the interface
// (immediate logs and queue flushes). Panic logs don't take it.
static TLK_OSAL_PRIV_MUTEX_DEFINE(tlk_debug_log_mutex);

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)
// Given on every queued message, wakes the log task
static TLK_OSAL_PRIV_SEMAPHORE_DEFINE(tlk_debug_log_wake);
#endif

#endif

// Not for ISRs: may block on the OS. Skipped by the panic log: it runs with interrupts disabled
// (nothing else runs, so the flag can't change between lock and unlock of the same call) and
// may have interrupted the mutex holder.
static void tlk_debug_log_lock(void)
{
    if (!tlk_debug_log_is_panic)
    {
        TLK_OSAL_PRIV_MUTEX_TAKE(tlk_debug_log_mutex, TLK_OSAL_MAX_DELAY);
    }
}

static void tlk_debug_log_unlock(void)
{
    if (!tlk_debug_log_is_panic)
    {
        TLK_OSAL_PRIV_MUTEX_GIVE(tlk_debug_log_mutex);
    }
}

static char* tlk_debug_log_get_im_buf(void)
{
    if (tlk_debug_log_is_panic)
        return tlk_debug_log_panic_im_buf;

    return tlk_debug_log_im_buf;
}

static const char* tlk_debug_log_level_str_get(tlk_log_level_t lvl)
{
    switch (lvl)
    {
    case TLK_LOG_LEVEL_PANIC:
        return COL_MAG "CRIT" COL_RESET;
    case TLK_LOG_LEVEL_ERROR:
        return COL_RED "ERR" COL_RESET;
    case TLK_LOG_LEVEL_WARN:
        return COL_YELLOW "WARN" COL_RESET;
    case TLK_LOG_LEVEL_INFO:
        return COL_GREEN "INFO" COL_RESET;
    case TLK_LOG_LEVEL_DEBUG:
        return COL_CYAN "DBG" COL_RESET;
    default:
        return COL_GRAY "LOG" COL_RESET;
    }
}

// Writes the prefix into the im_buf. Returns the value from snprintf.
static int tlk_debug_log_write_prefix(tlk_log_event_t* e)
{
    uint64_t timestamp_us = (e->mtime * 1000000ULL) / UNISDK_MTIMER_CYCLES_PER_SECOND;
    char*    im_buf       = tlk_debug_log_get_im_buf();

    return snprintf(im_buf,
                    TLK_DEBUG_LOG_PREFIX_MAX_LEN + 1,
                    "[%05" PRIu32 ".%03" PRIu32 ".%03" PRIu32 "]:[%.16s]:[%s]:%s ",
                    (uint32_t) ((timestamp_us / 1000000) % 100000),
                    (uint32_t) ((timestamp_us / 1000) % 1000),
                    (uint32_t) (timestamp_us % 1000),
                    e->module ? e->module : "?",
                    tlk_debug_log_level_str_get(e->level),
                    e->is_isr ? "[ISR]:" : "");
}

// Works for n < 2^30 (reads out of the table above it), enough for the realistic overflow counts.
static uint32_t tlk_math_count_digits_u32(uint32_t n)
{
    static const uint32_t tlk_math_powers_of_10[] = {
        0, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000};

    // __builtin_clz(0) is undefined, so treat 0 as 1
    // (31 - clz) gives the index of the highest set bit (0 to 31)
    uint32_t bit_index = 31 - __builtin_clz(n | 1);

    // Multiply by 1233/4096 (~log10(2)) to estimate the power of 10
    uint32_t guess = (bit_index * 1233) >> 12;

    // Add 1 for base count, plus 1 more if n crossed the power-of-10 threshold
    return guess + 1 + (n >= tlk_math_powers_of_10[guess + 1]);
}

// Takes the address of the last byte of the buffer and the number of chars that didn't fit.
// Writes the "...[+N]" ending right before buf_end and the null-terminator at buf_end, where N is
// the number of lost chars: the ones that didn't fit plus the ones overwritten by the ending.
// It is expected that there are at least 16 writable chars before buf_end (max ending length).
// Returns the number of chars taken by the ending or negative value on error.
static int tlk_debug_log_handle_overflow(char* buf_end, size_t overflow_count)
{
    size_t overflow_len_guess = overflow_count + strlen("...[+]");
    size_t digits_len         = tlk_math_count_digits_u32(overflow_len_guess);
    size_t overflow_len       = overflow_len_guess + digits_len;

    // Adding the digits may add one more digit, e.g. overflow_len_guess = 99 takes 2 digits,
    // getting 101, which takes 3 digits, so the result is 102.
    // The statement below adds 1 in such case, otherwise 0.
    overflow_len += tlk_math_count_digits_u32(overflow_len) - digits_len;

    int offset = overflow_len - overflow_count;
    return snprintf(buf_end - offset, offset + 1, "...[+%zu]", overflow_len);
}

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)

// Should be called only for events in tlk_debug_log_queue_buf
static char* tlk_debug_log_event_buf(const tlk_log_event_t* e)
{
    return tlk_debug_log_message_buf[e - tlk_debug_log_queue_buf];
}

static tlk_log_event_t* tlk_debug_log_event_w_request(void)
{
    uint32_t         r    = tlk_core_interrupt_disable();
    uint16_t         next = (tlk_debug_log_widx + 1) % CONFIG_TLK_DEBUG_LOG_QUEUE_SIZE;
    tlk_log_event_t* e    = &tlk_debug_log_queue_buf[next];

    // Queue is full
    if (__atomic_load_n(&e->state, __ATOMIC_ACQUIRE) != TLK_LOG_SLOT_FREE)
    {
        tlk_debug_log_queue_buf[tlk_debug_log_widx].dropped_after++;

        tlk_core_interrupt_restore(r);
        return NULL;
    }

    tlk_debug_log_widx = next;

    // Set the correct timestamp while in critical section
    e->mtime = tlk_mtimer_get_mtime();
    // Set the safe fallback to existing buffer
    e->message = tlk_debug_log_message_buf[next];
    // Clear the drop count
    e->dropped_after = 0;

    e->state = TLK_LOG_SLOT_RESERVED;

    tlk_core_interrupt_restore(r);
    return e;
}

static void tlk_debug_log_event_w_commit(tlk_log_event_t* e)
{
    __atomic_store_n(&e->state, TLK_LOG_SLOT_READY, __ATOMIC_RELEASE);

    TLK_OSAL_PRIV_SEMAPHORE_GIVE(tlk_debug_log_wake);
}

static tlk_log_event_t* tlk_debug_log_event_r_request(void)
{
    uint32_t         r    = tlk_core_interrupt_disable();
    uint16_t         next = (tlk_debug_log_ridx + 1) % CONFIG_TLK_DEBUG_LOG_QUEUE_SIZE;
    tlk_log_event_t* e    = &tlk_debug_log_queue_buf[next];

    // Queue is empty, or the oldest message is still being formatted
    if (__atomic_load_n(&e->state, __ATOMIC_ACQUIRE) != TLK_LOG_SLOT_READY)
    {
        tlk_core_interrupt_restore(r);
        return NULL;
    }

    tlk_debug_log_ridx = next;

    tlk_core_interrupt_restore(r);
    return e;
}

static void tlk_debug_log_event_r_commit(tlk_log_event_t* e)
{
    __atomic_store_n(&e->state, TLK_LOG_SLOT_FREE, __ATOMIC_RELEASE);
}

void tlk_debug_vlog_queue(const tlk_log_t* log, tlk_log_level_t level, const char* fmt, va_list ap)
{
    const int        max_text_len = CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE - 1;
    tlk_log_event_t* e            = tlk_debug_log_event_w_request();

    if (e == NULL)
        return;

    e->module = log ? log->module : "?";
    e->level  = level;
    e->is_isr = false;

    // 1) Get the buffer
    char* buf = tlk_debug_log_event_buf(e);

    // 2) Format the message
    int offset = vsnprintf(buf, max_text_len + 1, fmt, ap);

    if (offset < 0)
    {
        e->message = TLK_DEBUG_LOG_MALFORMED_MESSAGE;
    }
    if (offset > max_text_len)
    {
        // 3) Handle truncation
        int chars_taken = tlk_debug_log_handle_overflow(buf + max_text_len, offset - max_text_len);

        if (chars_taken < 0)
        {
            e->message = TLK_DEBUG_LOG_MALFORMED_MESSAGE;
        }
    }

    tlk_debug_log_event_w_commit(e);
}

void tlk_debug_log_queue(const tlk_log_t* log, tlk_log_level_t level, const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    tlk_debug_vlog_queue(log, level, fmt, ap);
    va_end(ap);
}

void tlk_debug_log_queue_flush(void)
{
    tlk_log_event_t* e;
    char*            im_buf = tlk_debug_log_get_im_buf();

    tlk_debug_log_lock();

    // For each available message in queue
    while ((e = tlk_debug_log_event_r_request()))
    {
        do
        {
            // 1) Prefix
            int prefix_len = tlk_debug_log_write_prefix(e);
            // Same max message length as for the formatted messages. A literal (ISR message,
            // malformed message) may be longer, then it's truncated below.
            const int max_text_len = prefix_len + CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE - 1;

            if (prefix_len < 0)
            {
                break;
            }

            // 2) Check for truncation (e->message can point to a long literal)
            int  message_len  = strlen(e->message);
            int  offset       = prefix_len + message_len;
            bool is_truncated = offset > max_text_len;

            if (!is_truncated)
            {
                // 3) Append message
                memcpy(im_buf + prefix_len, e->message, message_len);
            }
            else
            {
                // 2.1) Handle truncation
                int chars_taken =
                    tlk_debug_log_handle_overflow(im_buf + max_text_len, offset - max_text_len);

                if (chars_taken < 0)
                {
                    break;
                }

                message_len = max_text_len - prefix_len - chars_taken;
                offset      = max_text_len;

                if (message_len > 0)
                {
                    // 3) Append the message (skip the last bytes taken by overflow postfix)
                    memcpy(im_buf + prefix_len, e->message, message_len);
                }
            }

            // 4) Terminate
            im_buf[offset++] = '\r';
            im_buf[offset++] = '\n';

            // 5) Blocking output
            tlk_debug_log_write(im_buf, offset);
        } while (0);

        // 6) Handle dropped messages
        if (e->dropped_after > 0)
        {
            // The IM buffer is longer than the max prefix, which is longer than this message,
            // so sprintf can't overflow
            int ret = sprintf(im_buf, "[%u messages dropped]\r\n", e->dropped_after);

            if (ret > 0)
            {
                tlk_debug_log_write(im_buf, ret);
            }
        }

        tlk_debug_log_event_r_commit(e);
    }

    tlk_debug_log_unlock();
}

#endif

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_FROM_ISR)

void tlk_debug_log_isr(const tlk_log_t* log, tlk_log_level_t level, const char* message)
{
    tlk_log_event_t* e = tlk_debug_log_event_w_request();

    if (e == NULL)
        return;

    e->module  = log ? log->module : "?";
    e->level   = level;
    e->is_isr  = true;
    e->message = message;

    tlk_debug_log_event_w_commit(e);
}

#endif

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_IMMEDIATE) ||                                         \
    TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PANIC)

// Formats the message into im_buf, returns its length or -1
static int tlk_debug_vlog_format(char* im_buf, const tlk_log_t* log, tlk_log_level_t level,
                                 const char* fmt, va_list ap)
{
    // 1) Prefix

    tlk_log_event_t e = {
        .mtime   = tlk_mtimer_get_mtime(),
        .level   = level,
        .module  = log ? log->module : "?",
        .message = im_buf,
    };

    int offset = tlk_debug_log_write_prefix(&e);
    // Calculate max text len in the same way as queue flush does for consistency.
    const int max_text_len = offset + CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE - 1;

    if (offset < 0)
        return -1;

    // 2) Append formatted message
    int ret = vsnprintf(im_buf + offset, max_text_len - offset + 1, fmt, ap);

    if (ret < 0)
        return -1;

    offset += ret;

    if (offset > max_text_len)
    {
        // 2.1) Handle truncation
        int chars_taken =
            tlk_debug_log_handle_overflow(im_buf + max_text_len, offset - max_text_len);

        if (chars_taken < 0)
        {
            return -1;
        }

        offset = max_text_len;
    }

    // 3) Terminate
    im_buf[offset++] = '\r';
    im_buf[offset++] = '\n';

    return offset;
}

void tlk_debug_vlog_blocking(const tlk_log_t* log, tlk_log_level_t level, const char* fmt,
                             va_list ap)
{
    tlk_debug_log_lock();

    char* im_buf = tlk_debug_log_get_im_buf();
    int   len    = tlk_debug_vlog_format(im_buf, log, level, fmt, ap);

    if (len > 0)
    {
        tlk_debug_log_write(im_buf, len);
    }

    tlk_debug_log_unlock();
}

void tlk_debug_log_blocking(const tlk_log_t* log, tlk_log_level_t level, const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    tlk_debug_vlog_blocking(log, level, fmt, ap);
    va_end(ap);
}

#endif

void tlk_debug_log_hexdump(const tlk_log_t* log, tlk_log_level_t level, const void* data,
                           uint32_t len)
{
    if (!data || len == 0)
        return;

    const uint8_t* bytes = (const uint8_t*) data;
    char           line[100];

    // Each line is a separate message, so other tasks' logs may get between the lines
    for (uint32_t i = 0; i < len; i += 16)
    {
        int off = snprintf(line, sizeof(line), "%04X: ", (unsigned int) i);

        for (uint8_t j = 0; j < 16; j++)
        {
            if (i + j < len)
            {
                off += snprintf(line + off, sizeof(line) - off, "%02X ", bytes[i + j]);
            }
            else
            {
                off += snprintf(line + off, sizeof(line) - off, "   ");
            }
        }

        off += snprintf(line + off, sizeof(line) - off, " |");

        for (uint8_t j = 0; j < 16 && (i + j) < len; j++)
        {
            uint8_t c   = bytes[i + j];
            line[off++] = (c >= 32 && c <= 126) ? (char) c : '.';
        }

        line[off++] = '|';
        line[off]   = '\0';

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_IMMEDIATE)
        tlk_debug_log_blocking(log, level, "%s", line);
#else
        tlk_debug_log_queue(log, level, "%s", line);
#endif
    }
}

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PANIC)

void tlk_debug_log_panic(const tlk_log_t* log, const char* fmt, ...)
{
    uint32_t irq = tlk_core_interrupt_disable();

    tlk_debug_log_is_panic = true;

    // The log locks are skipped while the flag is set

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)
    tlk_debug_log_queue_flush();
#endif

    va_list ap;
    va_start(ap, fmt);
    tlk_debug_vlog_blocking(log, TLK_LOG_LEVEL_PANIC, fmt, ap);
    va_end(ap);

    tlk_debug_log_is_panic = false;

    tlk_core_interrupt_restore(irq);
}
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)

#if TLK_IS_ENABLED(CONFIG_TLK_OS)

TLK_OSAL_PRIV_TASK_DEFINE(tlk_log_task, CONFIG_TLK_DEBUG_LOG_TASK_STACK_SIZE);

static void tlk_debug_log_task_entry(void* arg)
{
    (void) arg;

    for (;;)
    {
        // One give may stand for several messages: the flush sends all of them
        TLK_OSAL_PRIV_SEMAPHORE_TAKE(tlk_debug_log_wake, TLK_OSAL_MAX_DELAY);
        tlk_debug_log_queue_flush();
    }
}

#elif TLK_IS_ENABLED(CONFIG_TLK_TASK_PLANNER_MODE_LOOP)

#include "common/include/tlk_loop.h"

TLK_REGISTER_LOOP(tlk_debug_log_queue_flush)

#elif TLK_IS_ENABLED(CONFIG_TLK_TASK_PLANNER_MODE_SCHEDULER)

#include "system/task_planner/task_planner.h"

static void tlk_debug_log_task(tTask* t)
{
    tlk_debug_log_queue_flush();
    TASK_DELAY(t, TASK_MS(CONFIG_TLK_DEBUG_LOG_FLUSH_PERIOD));
}

TASK_SPAWN(log_task, tlk_debug_log_task)

#endif

#endif

TLK_OSAL_PRIV_INIT(tlk_debug_log)
{
    TLK_OSAL_PRIV_MUTEX_ASSIGN(tlk_debug_log_mutex);

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED) && TLK_IS_ENABLED(CONFIG_TLK_OS)
    TLK_OSAL_PRIV_SEMAPHORE_ASSIGN(tlk_debug_log_wake);
    TLK_OSAL_PRIV_TASK_CREATE(
        tlk_log_task, tlk_debug_log_task_entry, NULL, CONFIG_TLK_DEBUG_LOG_TASK_PRIORITY);
#endif
}
