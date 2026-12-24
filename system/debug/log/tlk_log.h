#ifndef TLK_LOG_H_
#define TLK_LOG_H_

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>

#define TLK_LOG_LEVEL_NONE_DEF  0
#define TLK_LOG_LEVEL_PANIC_DEF 1
#define TLK_LOG_LEVEL_ERROR_DEF 2
#define TLK_LOG_LEVEL_WARN_DEF  3
#define TLK_LOG_LEVEL_INFO_DEF  4
#define TLK_LOG_LEVEL_DEBUG_DEF 5

typedef enum
{
    TLK_LOG_LEVEL_NONE  = TLK_LOG_LEVEL_NONE_DEF,
    TLK_LOG_LEVEL_PANIC = TLK_LOG_LEVEL_PANIC_DEF,
    TLK_LOG_LEVEL_ERROR = TLK_LOG_LEVEL_ERROR_DEF,
    TLK_LOG_LEVEL_WARN  = TLK_LOG_LEVEL_WARN_DEF,
    TLK_LOG_LEVEL_INFO  = TLK_LOG_LEVEL_INFO_DEF,
    TLK_LOG_LEVEL_DEBUG = TLK_LOG_LEVEL_DEBUG_DEF
} tlk_log_level_t;

typedef struct
{
    const char* module;
} tlk_log_t;

#define TLK_LOG_CREATE(var_name, log_name)                                                         \
    __attribute__((unused)) static const tlk_log_t var_name = {.module = log_name}

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)

/**
 * @brief       This function serves to format the log message and put it to the log queue.
 *              The message is sent later, by tlk_debug_log_queue_flush. If the queue is full,
 *              the message is dropped and counted.
 * @param[in]   log - the log object.
 * @param[in]   level - the log level.
 * @param[in]   fmt - message with formatters.
 * @return      none.
 */
__attribute__((format(printf, 3, 4))) void
tlk_debug_log_queue(const tlk_log_t* log, tlk_log_level_t level, const char* fmt, ...);

#define TLK_LOG(obj, level, fmt, ...) tlk_debug_log_queue(&(obj), (level), (fmt), ##__VA_ARGS__)

/**
 * @brief       This function serves to format the log message and put it to the log queue,
 *              va_list version of tlk_debug_log_queue.
 * @param[in]   log - the log object.
 * @param[in]   level - the log level.
 * @param[in]   fmt - message with formatters.
 * @param[in]   ap - arguments for the formatters.
 * @return      none.
 */
__attribute__((format(printf, 3, 0))) void
tlk_debug_vlog_queue(const tlk_log_t* log, tlk_log_level_t level, const char* fmt, va_list ap);

#define TLK_VLOG(obj, level, fmt, ap) tlk_debug_vlog_queue(&(obj), (level), (fmt), (ap))

/**
 * @brief       This function serves to send all the queued log messages (blocking).
 *              Called periodically by the task planner, by the log task with an OS, or by the
 *              application without them. With an OS it may be called from any task (not from
 *              ISRs): the calls are serialized, and the messages are sent before it returns.
 * @return      none.
 */
void tlk_debug_log_queue_flush(void);

#define TLK_LOG_FLUSH() tlk_debug_log_queue_flush()

#elif TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_IMMEDIATE)

/**
 * @brief       This function serves to format the log message and send it immediately,
 *              returns when the whole message is sent. With an OS the callers are serialized
 *              by a mutex, so it must not be called from ISRs.
 * @param[in]   log - the log object.
 * @param[in]   level - the log level.
 * @param[in]   fmt - message with formatters.
 * @return      none.
 */
__attribute__((format(printf, 3, 4))) void
tlk_debug_log_blocking(const tlk_log_t* log, tlk_log_level_t level, const char* fmt, ...);

#define TLK_LOG(obj, level, fmt, ...) tlk_debug_log_blocking(&(obj), (level), (fmt), ##__VA_ARGS__)

/**
 * @brief       This function serves to format the log message and send it immediately,
 *              va_list version of tlk_debug_log_blocking.
 * @param[in]   log - the log object.
 * @param[in]   level - the log level.
 * @param[in]   fmt - message with formatters.
 * @param[in]   ap - arguments for the formatters.
 * @return      none.
 */
__attribute__((format(printf, 3, 0))) void
tlk_debug_vlog_blocking(const tlk_log_t* log, tlk_log_level_t level, const char* fmt, va_list ap);

#define TLK_VLOG(obj, level, fmt, ap) tlk_debug_vlog_blocking(&(obj), (level), (fmt), (ap))

#define TLK_LOG_FLUSH() ((void) 0)

#else

// Dummies keep the format checks when the console is disabled

__attribute__((format(printf, 3, 4))) static inline void
tlk_debug_log_dummy(const tlk_log_t* log __unused, tlk_log_level_t level __unused,
                    const char* fmt __unused, ...)
{
}

#define TLK_LOG(obj, level, fmt, ...) tlk_debug_log_dummy(&(obj), (level), (fmt), ##__VA_ARGS__)

__attribute__((format(printf, 3, 0))) static inline void
tlk_debug_vlog_dummy(const tlk_log_t* log __unused, tlk_log_level_t level __unused,
                     const char* fmt __unused, va_list ap __unused)
{
}

#define TLK_VLOG(obj, level, fmt, ap) tlk_debug_vlog_dummy(&(obj), (level), (fmt), (ap))

#define TLK_LOG_FLUSH() ((void) 0)

#endif

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_FROM_ISR)

/**
 * @brief       This function serves to put the log message to the log queue from ISR, without
 *              formatting. Only the pointer is queued, so the message must stay valid until
 *              it is sent (use string literals).
 * @param[in]   log - the log object.
 * @param[in]   level - the log level.
 * @param[in]   msg - message without formatters.
 * @return      none.
 */
void tlk_debug_log_isr(const tlk_log_t* log, tlk_log_level_t level, const char* msg);

#define TLK_LOG_ISR(obj, level, msg) tlk_debug_log_isr(&(obj), (level), (msg))

#else

static inline void tlk_debug_log_isr_dummy(const tlk_log_t* log  __unused,
                                           tlk_log_level_t level __unused, const char* msg __unused)
{
}

#define TLK_LOG_ISR(obj, level, msg) tlk_debug_log_isr_dummy(&(obj), (level), (msg))

#endif

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_CONSOLE) &&                                                \
    TLK_IS_DISABLED(CONFIG_TLK_DEBUG_LOG_INTERFACE_NONE)

/**
 * @brief       This function serves to log a memory buffer as a hex dump
 *              (offset, hex bytes and printable ASCII), one log message per 16 bytes.
 * @param[in]   log - the log object.
 * @param[in]   level - the log level.
 * @param[in]   data - pointer to the memory to dump.
 * @param[in]   len - number of bytes to dump.
 * @return      none.
 */
void tlk_debug_log_hexdump(const tlk_log_t* log, tlk_log_level_t level, const void* data,
                           uint32_t len);

#define TLK_LOG_HEXDUMP(obj, level, data, len) tlk_debug_log_hexdump(&(obj), (level), (data), (len))

#else

static inline void tlk_debug_log_hexdump_dummy(const tlk_log_t* log  __unused,
                                               tlk_log_level_t level __unused,
                                               const void* data __unused, uint32_t len __unused)
{
}

#define TLK_LOG_HEXDUMP(obj, level, data, len)                                                     \
    tlk_debug_log_hexdump_dummy(&(obj), (level), (data), (len))

#endif

#define TLK_LOG_IS_DEBUG_LEVEL_ENABLED (CONFIG_TLK_DEBUG_LOG_LEVEL >= TLK_LOG_LEVEL_DEBUG_DEF)
#define TLK_LOG_DEBUG(log, fmt, ...)                                                               \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_DEBUG_LEVEL_ENABLED)                                                        \
            TLK_LOG((log), (tlk_log_level_t) TLK_LOG_LEVEL_DEBUG_DEF, (fmt), ##__VA_ARGS__);       \
    } while (0)
#define TLK_LOG_DEBUG_ISR(log, msg)                                                                \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_DEBUG_LEVEL_ENABLED)                                                        \
            TLK_LOG_ISR((log), (tlk_log_level_t) TLK_LOG_LEVEL_DEBUG_DEF, (msg));                  \
    } while (0)
#define TLK_LOG_HEXDUMP_DEBUG(log, data, len)                                                      \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_DEBUG_LEVEL_ENABLED)                                                        \
            TLK_LOG_HEXDUMP((log), (tlk_log_level_t) TLK_LOG_LEVEL_DEBUG_DEF, (data), (len));      \
    } while (0)

#define TLK_LOG_IS_INFO_LEVEL_ENABLED (CONFIG_TLK_DEBUG_LOG_LEVEL >= TLK_LOG_LEVEL_INFO_DEF)
#define TLK_LOG_INFO(log, fmt, ...)                                                                \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_INFO_LEVEL_ENABLED)                                                         \
            TLK_LOG((log), (tlk_log_level_t) TLK_LOG_LEVEL_INFO_DEF, (fmt), ##__VA_ARGS__);        \
    } while (0)
#define TLK_LOG_INFO_ISR(log, msg)                                                                 \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_INFO_LEVEL_ENABLED)                                                         \
            TLK_LOG_ISR((log), (tlk_log_level_t) TLK_LOG_LEVEL_INFO_DEF, (msg));                   \
    } while (0)
#define TLK_LOG_HEXDUMP_INFO(log, data, len)                                                       \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_INFO_LEVEL_ENABLED)                                                         \
            TLK_LOG_HEXDUMP((log), (tlk_log_level_t) TLK_LOG_LEVEL_INFO_DEF, (data), (len));       \
    } while (0)

#define TLK_LOG_IS_WARN_LEVEL_ENABLED (CONFIG_TLK_DEBUG_LOG_LEVEL >= TLK_LOG_LEVEL_WARN_DEF)
#define TLK_LOG_WARN(log, fmt, ...)                                                                \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_WARN_LEVEL_ENABLED)                                                         \
            TLK_LOG((log), (tlk_log_level_t) TLK_LOG_LEVEL_WARN_DEF, (fmt), ##__VA_ARGS__);        \
    } while (0)
#define TLK_LOG_WARN_ISR(log, msg)                                                                 \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_WARN_LEVEL_ENABLED)                                                         \
            TLK_LOG_ISR((log), (tlk_log_level_t) TLK_LOG_LEVEL_WARN_DEF, (msg));                   \
    } while (0)
#define TLK_LOG_HEXDUMP_WARN(log, data, len)                                                       \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_WARN_LEVEL_ENABLED)                                                         \
            TLK_LOG_HEXDUMP((log), (tlk_log_level_t) TLK_LOG_LEVEL_WARN_DEF, (data), (len));       \
    } while (0)

#define TLK_LOG_IS_ERROR_LEVEL_ENABLED (CONFIG_TLK_DEBUG_LOG_LEVEL >= TLK_LOG_LEVEL_ERROR_DEF)
#define TLK_LOG_ERROR(log, fmt, ...)                                                               \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_ERROR_LEVEL_ENABLED)                                                        \
            TLK_LOG((log), (tlk_log_level_t) TLK_LOG_LEVEL_ERROR_DEF, (fmt), ##__VA_ARGS__);       \
    } while (0)
#define TLK_LOG_ERROR_ISR(log, msg)                                                                \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_ERROR_LEVEL_ENABLED)                                                        \
            TLK_LOG_ISR((log), (tlk_log_level_t) TLK_LOG_LEVEL_ERROR_DEF, (msg));                  \
    } while (0)
#define TLK_LOG_HEXDUMP_ERROR(log, data, len)                                                      \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_ERROR_LEVEL_ENABLED)                                                        \
            TLK_LOG_HEXDUMP((log), (tlk_log_level_t) TLK_LOG_LEVEL_ERROR_DEF, (data), (len));      \
    } while (0)

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PANIC)

#define TLK_LOG_IS_PANIC_LEVEL_ENABLED (CONFIG_TLK_DEBUG_LOG_LEVEL >= TLK_LOG_LEVEL_PANIC_DEF)

/**
 * @brief       This function serves to send the log message synchronously, for fatal or critical
 *              paths. Sends the queued messages first, so the order is kept. Bypasses the queue
 *              and the UART driver locks (tlk_uart_tx_panic), so it works from any context:
 *              task, ISR, exception or OS hooks. Interrupts are disabled for the whole call.
 * @param[in]   log - the log object.
 * @param[in]   fmt - message with formatters.
 * @return      none.
 */
__attribute__((format(printf, 2, 3))) void tlk_debug_log_panic(const tlk_log_t* log,
                                                               const char*      fmt, ...);

#define TLK_LOG_PANIC(log, fmt, ...)                                                               \
    do                                                                                             \
    {                                                                                              \
        if (TLK_LOG_IS_PANIC_LEVEL_ENABLED)                                                        \
            tlk_debug_log_panic(&(log), (fmt), ##__VA_ARGS__);                                     \
    } while (0)

#else

#define TLK_LOG_PANIC(log, fmt, ...) TLK_LOG_ERROR((log), (fmt), ##__VA_ARGS__)

#endif

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_CONSOLE) &&                                                \
    TLK_IS_DISABLED(CONFIG_TLK_DEBUG_LOG_INTERFACE_NONE)

/**
 * @brief       This function serves to send the formatted log line, implemented by the log
 *              interface backend (UART, USB). Blocks until the line is sent, or dropped by
 *              the backend (e.g. timeout, host disconnected).
 * @param[in]   buf - buffer to send, doesn't require null-terminator.
 * @param[in]   len - length of the buffer.
 * @return      none.
 */
void tlk_debug_log_write(const char* buf, size_t len);

#else

static inline void tlk_debug_log_write(const char* buf __unused, size_t len __unused) {}

#endif

#endif
