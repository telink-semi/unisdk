/********************************************************************************************************
 * Raw data between the cores of a multi-core SoC (core/multicore/include/tlk_remote_data.h): the
 * data service of core/multicore/include/tlk_remote.h, the same on both cores.
 *
 * Message: an event of TLK_REMOTE_SERVICE_DATA - operation = the port, parameter = 0, data = the
 * bytes. Events aren't answered: a send is done once the message is in the other core's queue.
 *******************************************************************************************************/
#include "core/multicore/include/tlk_remote_data.h"
#include "common/include/tlk_init.h"
#include "core/include/tlk_stimer.h"

#include <stddef.h>

static volatile tlk_remote_data_handler tlk_remote_data_rx_handler;

/* A receiving channel isn't known to the event handler: the data arrives on either. The channel
 * the message came on is passed through the parameter (set by the sender). */
_tlk_attribute_ram_code_sec_ static void tlk_remote_data_receive(uint8_t op, uint16_t param,
                                                                 const void* data, uint32_t size)
{
    tlk_remote_data_handler handler = tlk_remote_data_rx_handler;

    if (handler != NULL && size != 0)
    {
        handler((enum tlk_mailbox_channel) param, op, data, size);
    }
}

void tlk_remote_data_set_handler(tlk_remote_data_handler handler)
{
    tlk_remote_data_rx_handler = handler;
}

bool tlk_remote_data_send(enum tlk_mailbox_channel channel, uint8_t port, const void* data,
                          uint32_t size, uint32_t timeout_us)
{
    if (size == 0 || size > TLK_REMOTE_DATA_MAX_SIZE || data == NULL ||
        (uint32_t) channel >= TLK_MAILBOX_CHANNEL_COUNT)
    {
        return false;
    }

    uint32_t start = tlk_stimer_get_tick();

    while (!tlk_remote_send_event(
        channel, TLK_REMOTE_SERVICE_DATA, port, (uint16_t) channel, data, size))
    {
        if ((uint32_t) (tlk_stimer_get_tick() - start) >= timeout_us * TLK_STIMER_TICK_1US)
        {
            return false;
        }

        /* Room comes from the other core; meanwhile take what it sends this core (its answers may
         * be what it is waiting to send). */
        (void) tlk_mailbox_poll();
    }

    return true;
}

static void tlk_remote_data_init(void)
{
    tlk_remote_set_event_handler(TLK_REMOTE_SERVICE_DATA, tlk_remote_data_receive);
}

TLK_REGISTER_PRE_INIT(tlk_remote_data_init, TLK_INIT_LEVEL_DRIVER, TLK_INIT_PRIORITY_NORMAL);
