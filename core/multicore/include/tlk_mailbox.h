#ifndef TLK_INCLUDE_DRIVERS_MAILBOX_H_
#define TLK_INCLUDE_DRIVERS_MAILBOX_H_

#if TLK_IS_DISABLED(CONFIG_TLK_MAILBOX)
#warning MAILBOX driver is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

#include <stdbool.h>
#include <stdint.h>

#include "properties/tlk_mailbox.h"

/*
 * Messages between the CPU cores of a multi-core SoC (e.g. TL322X: D25 and N22): message queues
 * in memory both cores reach, with the mailbox interrupt as their doorbell.
 *
 * - Per direction, one queue per channel (enum tlk_mailbox_channel). A message is 1 to
 *   TLK_MAILBOX_MSG_MAX_SIZE bytes, written once into the queue (tlk_mailbox_send(), or in place:
 *   tlk_mailbox_reserve() + tlk_mailbox_commit()) and read in place by the receiver.
 * - Sending never waits: with the queue full (or the other core not set up), it fails at once -
 *   the caller decides whether to retry, drop or report busy.
 * - A sent message rings the other core's doorbell, only if it isn't ringing already: one
 *   interrupt can carry a whole batch.
 * - The receiver empties its queues, the high priority channel first, in its mailbox interrupt
 *   (CONFIG_TLK_MAILBOX_IRQ) or in tlk_mailbox_poll(), and hands each message to the handler.
 *
 * Each queue has one writer and one reader: a core's sends (and its receiving) are serialized
 * with its interrupts disabled for that short time.
 *
 * The remote drivers use it through core/multicore/include/tlk_remote.h.
 */

/** Largest message, in bytes. */
#define TLK_MAILBOX_MSG_MAX_SIZE UNISDK_MAILBOX_MSG_MAX_SIZE

/** Message channel: one queue per direction each. */
enum tlk_mailbox_channel
{
    TLK_MAILBOX_CHANNEL_HIGH = 0, /**< received first, e.g. radio data */
    TLK_MAILBOX_CHANNEL_NORMAL,   /**< e.g. the peripheral calls */
    TLK_MAILBOX_CHANNEL_COUNT,
};

/**
 * @brief Incoming message handler.
 *
 * @param channel Channel the message came on.
 * @param data    The message, in the queue: valid until the handler returns (copy what it keeps).
 *                4-byte aligned.
 * @param size    Its size in bytes.
 */
typedef void (*tlk_mailbox_handler)(enum tlk_mailbox_channel channel, const void* data,
                                    uint32_t size);

/**
 * @brief Set the handler of the incoming messages (one per image; NULL drops them).
 *
 * @param handler Handler, called in the mailbox interrupt (CONFIG_TLK_MAILBOX_IRQ) or from
 *                tlk_mailbox_poll(), with the interrupts disabled.
 */
void tlk_mailbox_set_handler(tlk_mailbox_handler handler);

/**
 * @brief Send a message to the other core: copy it into the channel's queue, ring the doorbell.
 *
 * Doesn't wait. Can be called from the handler (e.g. to answer).
 *
 * @param channel Channel.
 * @param data    The message.
 * @param size    Its size in bytes, 1 to TLK_MAILBOX_MSG_MAX_SIZE.
 *
 * @return true if queued, false if the queue has no room for it (or the other core's queues
 *         aren't set up: TL322X, the D25 sets them up when it starts the N22).
 */
bool tlk_mailbox_send(enum tlk_mailbox_channel channel, const void* data, uint32_t size);

/**
 * @brief Reserve room for a message in the channel's queue, to write it there in place.
 *
 * On success the core's interrupts stay disabled until tlk_mailbox_commit(), which must follow
 * at once (without any other mailbox call in between).
 *
 * @param channel Channel.
 * @param size    Message size in bytes, 1 to TLK_MAILBOX_MSG_MAX_SIZE.
 *
 * @return Where to write the message (4-byte aligned), or NULL if there's no room for it (then
 *         nothing to commit).
 */
void* tlk_mailbox_reserve(enum tlk_mailbox_channel channel, uint32_t size);

/**
 * @brief Send the message written at tlk_mailbox_reserve()'s address, ring the doorbell.
 *
 * @param channel The channel of the reservation.
 */
void tlk_mailbox_commit(enum tlk_mailbox_channel channel);

/**
 * @brief Set the queues up empty for both cores (TL322X: the D25, when it starts the N22).
 *
 * The other core must be held in reset: what either core sent before is dropped. The CPU interrupts
 * are not enabled here: tlk_multicore_start() does it.
 *
 * Only in the image of the main core.
 */
void tlk_mailbox_set_up(void);

/**
 * @brief Handle the incoming messages that are waiting, with the handler.
 *
 * For a core without CONFIG_TLK_MAILBOX_IRQ (e.g. the TL322X N22), or to wait for an answer with
 * the interrupts off.
 *
 * @return The number of messages handled.
 */
uint32_t tlk_mailbox_poll(void);

#endif
