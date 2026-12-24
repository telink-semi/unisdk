#ifndef TLK_INCLUDE_DRIVERS_REMOTE_H_
#define TLK_INCLUDE_DRIVERS_REMOTE_H_

#if TLK_IS_DISABLED(CONFIG_TLK_REMOTE)
#warning REMOTE is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until a driver of a slave core or a server (e.g. TLK_GPIO_SERVER) enables it.
#endif

#include <stdbool.h>
#include <stdint.h>

#include "core/multicore/include/tlk_mailbox.h"

/*
 * Remote driver calls between the CPU cores of a multi-core SoC (e.g. TL322X: the N22 uses the
 * peripherals of the D25), over the mailbox message queues (core/multicore/include/tlk_mailbox.h).
 * This layer is the mailbox's one handler and hands each message to the service it belongs to, so
 * any number of remote drivers (GPIO, UART, SPI, radio data, ...) share it.
 *
 * - client: a slave core, without the peripheral (e.g. its TLK_GPIO). It submits requests -
 *   several can be on their way at once, each with its sequence number - and gets each answer in
 *   its completion callback (tlk_remote_submit()), or waits for it (tlk_remote_call()).
 * - server: the master core, it drives the peripheral (e.g. TLK_GPIO_SERVER). One handler per
 * service (tlk_remote_server_register()) gets each request, in the mailbox interrupt: it answers it
 *   with tlk_remote_answer() at once, or later (e.g. when a DMA transfer is done) - from a copy
 *   of the request. The handler must not wait.
 * - events: what the server sends without being asked (e.g. received data, a GPIO interrupt):
 *   tlk_remote_send_event(), to the client's tlk_remote_set_event_handler() handler.
 *
 * Each message goes on a channel: TLK_MAILBOX_CHANNEL_HIGH (e.g. radio data) is received before
 * TLK_MAILBOX_CHANNEL_NORMAL. An answer goes on the channel of its request.
 *
 * Message: struct tlk_remote_header, then the data (up to TLK_REMOTE_DATA_MAX_SIZE bytes):
 *   request  the arguments
 *   answer   the 32-bit result, then the answer's data
 *   event    the event's data
 */

/** Message kind. */
enum tlk_remote_kind
{
    TLK_REMOTE_KIND_REQUEST = 0x1,
    TLK_REMOTE_KIND_ANSWER  = 0x2,
    TLK_REMOTE_KIND_EVENT   = 0x3,
};

/** Service: one per remote driver. Keep the numbers - both images use them. */
enum tlk_remote_service
{
    TLK_REMOTE_SERVICE_GPIO   = 0x1, /* the package's tlk_gpio.c */
    TLK_REMOTE_SERVICE_UART   = 0x2, /* the package's tlk_uart.c */
    TLK_REMOTE_SERVICE_DATA   = 0x3, /* core/multicore/src/tlk_remote_data.c */
    TLK_REMOTE_SERVICE_DMA    = 0x4, /* the package's tlk_dma.c */
    TLK_REMOTE_SERVICE_PM     = 0x5, /* the package's tlk_pm.c */
    TLK_REMOTE_SERVICE_WAKEUP = 0x6, /* core/multicore/src/tlk_remote_wakeup.c */
    TLK_REMOTE_SERVICE_COUNT  = 0x10,
};

/** Message header (8 bytes). */
struct tlk_remote_header
{
    uint8_t  kind;    /* enum tlk_remote_kind */
    uint8_t  service; /* enum tlk_remote_service */
    uint8_t  op;      /* operation, service-defined */
    uint8_t  reserved;
    uint16_t seq;   /* request and its answer: the call's sequence number */
    uint16_t param; /* service-defined (e.g. GPIO: port and pin, UART: the device) */
};

/** Most data in one message. */
#define TLK_REMOTE_DATA_MAX_SIZE (TLK_MAILBOX_MSG_MAX_SIZE - sizeof(struct tlk_remote_header))

/** Result of a call that failed: not sent, not answered in time, or not executed by the server. */
#define TLK_REMOTE_ERROR 0xffffffffu

/** A request, as the server's handler gets it - keep a copy to answer it later. */
struct tlk_remote_request
{
    enum tlk_mailbox_channel channel;
    uint8_t                  service;
    uint8_t                  op;
    uint16_t                 seq;
    uint16_t                 param;
};

/**
 * @brief Client: a call's completion.
 * @param context What tlk_remote_submit() got.
 * @param result  The server's result, or TLK_REMOTE_ERROR.
 * @param data    The answer's data (valid during the callback), size bytes.
 */
typedef void (*tlk_remote_done_handler)(void* context, uint32_t result, const void* data,
                                        uint32_t size);

/**
 * @brief Client: an event of a service.
 */
typedef void (*tlk_remote_event_handler)(uint8_t op, uint16_t param, const void* data,
                                         uint32_t size);

/**
 * @brief Server: a request of its service. Answer it with tlk_remote_answer(), now or later.
 *        Called in the mailbox interrupt: don't wait in it.
 */
typedef void (*tlk_remote_server_handler)(const struct tlk_remote_request* request,
                                          const void* data, uint32_t size);

/**
 * @brief Client: send a request without waiting; its answer goes to done (from the mailbox
 *        interrupt or tlk_mailbox_poll()).
 *
 * @return true if sent; false if CONFIG_TLK_REMOTE_MAX_PENDING calls are already on their way,
 *         or the channel's queue is full - done isn't called then.
 */
bool tlk_remote_submit(enum tlk_mailbox_channel channel, enum tlk_remote_service service,
                       uint8_t op, uint16_t param, const void* data, uint32_t size,
                       tlk_remote_done_handler done, void* context);

/**
 * @brief Client: send a request and wait for its answer (CONFIG_TLK_MAILBOX_TIMEOUT_US), polling
 * the mailbox meanwhile. Not from a mailbox handler.
 *
 * @param answer      Where to copy the answer's data (NULL: not needed), up to answer_size bytes.
 * @param answer_size In: the room at answer; out: the bytes copied. NULL with answer NULL.
 *
 * @return The result, or TLK_REMOTE_ERROR.
 */
uint32_t tlk_remote_call_data(enum tlk_mailbox_channel channel, enum tlk_remote_service service,
                              uint8_t op, uint16_t param, const void* data, uint32_t size,
                              void* answer, uint32_t* answer_size);

/**
 * @brief Client: tlk_remote_call_data() with one 32-bit argument, on the normal channel.
 */
uint32_t tlk_remote_call(enum tlk_remote_service service, uint8_t op, uint16_t param, uint32_t arg);

/**
 * @brief Client: set the handler of a service's events (NULL drops them).
 */
void tlk_remote_set_event_handler(enum tlk_remote_service  service,
                                  tlk_remote_event_handler handler);

/**
 * @brief Server: set the handler of a service's requests (NULL: they are answered with
 *        TLK_REMOTE_ERROR).
 */
void tlk_remote_server_register(enum tlk_remote_service service, tlk_remote_server_handler handler);

/**
 * @brief Server: answer a request (once).
 * @return true if sent; false if the channel's queue is full (the client's call then times out).
 */
bool tlk_remote_answer(const struct tlk_remote_request* request, uint32_t result, const void* data,
                       uint32_t size);

/**
 * @brief Server: send an event to the other core (e.g. received data).
 * @return true if sent; false if the channel's queue is full.
 */
bool tlk_remote_send_event(enum tlk_mailbox_channel channel, enum tlk_remote_service service,
                           uint8_t op, uint16_t param, const void* data, uint32_t size);

#endif
