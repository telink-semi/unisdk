#ifndef TLK_INCLUDE_DRIVERS_REMOTE_DATA_H_
#define TLK_INCLUDE_DRIVERS_REMOTE_DATA_H_

#if TLK_IS_DISABLED(CONFIG_TLK_REMOTE_DATA)
#warning REMOTE_DATA is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

#include <stdbool.h>
#include <stdint.h>

#include "core/multicore/include/tlk_remote.h"

/*
 * Raw data between the CPU cores of a multi-core SoC (e.g. TL322X: D25 <-> N22), in both
 * directions - the same API on each core. The data service of core/multicore/include/tlk_remote.h.
 *
 * - A send is one message: 1 to TLK_REMOTE_DATA_MAX_SIZE bytes, received as it was sent (its
 *   boundaries kept), in order per channel.
 * - Each message has a port (0..255): which stream it belongs to (e.g. radio frames, logs) - the
 *   meaning is the application's.
 * - It goes on a channel: TLK_MAILBOX_CHANNEL_HIGH is received before TLK_MAILBOX_CHANNEL_NORMAL
 *   (e.g. radio data before the peripheral calls).
 * - Nothing is answered: a sent message is in the other core's queue; it gets it in its mailbox
 *   interrupt (or tlk_mailbox_poll()), in the handler of tlk_remote_data_set_handler().
 * - A full queue (the other core not keeping up) fails the send - or it waits for room up to
 *   timeout_us.
 */

/* Largest message: TLK_REMOTE_DATA_MAX_SIZE (core/multicore/include/tlk_remote.h, 248 bytes on
 * TL322X). */

/**
 * @brief Incoming data handler.
 *
 * @param channel Channel it came on.
 * @param port    Its port.
 * @param data    The message, in the queue: valid until the handler returns (copy what it keeps).
 * @param size    Its size in bytes.
 *
 * Called in the mailbox interrupt (CONFIG_TLK_MAILBOX_IRQ) or from tlk_mailbox_poll(), with the
 * interrupts disabled: keep it short.
 */
typedef void (*tlk_remote_data_handler)(enum tlk_mailbox_channel channel, uint8_t port,
                                        const void* data, uint32_t size);

/**
 * @brief Set the handler of the data coming from the other core (NULL drops it).
 */
void tlk_remote_data_set_handler(tlk_remote_data_handler handler);

/**
 * @brief Send data to the other core.
 *
 * @param channel    Channel.
 * @param port       Port (0..255).
 * @param data       The data.
 * @param size       Its size, 1 to TLK_REMOTE_DATA_MAX_SIZE bytes.
 * @param timeout_us How long to wait for room in the queue: 0 - not at all. Not from a mailbox
 *                   handler (the room comes from the other core, which may be waiting for this
 * one).
 *
 * @return true if queued for the other core, false if there was no room in time (or the size is
 *         out of range).
 */
bool tlk_remote_data_send(enum tlk_mailbox_channel channel, uint8_t port, const void* data,
                          uint32_t size, uint32_t timeout_us);

#endif
