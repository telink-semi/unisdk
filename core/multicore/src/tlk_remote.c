/********************************************************************************************************
 * Remote driver calls between the cores of a multi-core SoC (core/multicore/include/tlk_remote.h):
 * the mailbox's one handler, handing each message to its service - the requests to the server's
 * handlers, the answers to the calls on their way (by sequence number), the events to the
 * client's handlers.
 *******************************************************************************************************/
#include "core/multicore/include/tlk_remote.h"
#include "common/include/tlk_init.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_stimer.h"

#include <stddef.h>

static tlk_remote_server_handler tlk_remote_servers[TLK_REMOTE_SERVICE_COUNT];
static tlk_remote_event_handler  tlk_remote_events[TLK_REMOTE_SERVICE_COUNT];

/* ==== Sending ==== */

static void tlk_remote_copy(uint8_t* to, const void* from, uint32_t size)
{
    const uint8_t* src = from;
    for (uint32_t i = 0; i < size; i++)
    {
        to[i] = src[i];
    }
}

/* Header, an optional 32-bit word (an answer's result), then the data - written in place. */
static bool tlk_remote_send(enum tlk_mailbox_channel        channel,
                            const struct tlk_remote_header* header, const uint32_t* word,
                            const void* data, uint32_t size)
{
    uint32_t word_size = word ? 4u : 0u;

    if (size > TLK_REMOTE_DATA_MAX_SIZE - word_size || (size && data == NULL))
    {
        return false;
    }

    uint8_t* msg = tlk_mailbox_reserve(channel, sizeof(*header) + word_size + size);
    if (msg == NULL)
    {
        return false;
    }

    tlk_remote_copy(msg, header, sizeof(*header));
    if (word)
    {
        tlk_remote_copy(msg + sizeof(*header), word, 4);
    }
    tlk_remote_copy(msg + sizeof(*header) + word_size, data, size);

    tlk_mailbox_commit(channel);
    return true;
}

/* ==== Client: the calls on their way ==== */

struct tlk_remote_pending
{
    bool                    used;
    uint16_t                seq;
    tlk_remote_done_handler done;
    void*                   context;
};

static struct tlk_remote_pending tlk_remote_pending[CONFIG_TLK_REMOTE_MAX_PENDING];
static uint16_t                  tlk_remote_next_seq;

bool tlk_remote_submit(enum tlk_mailbox_channel channel, enum tlk_remote_service service,
                       uint8_t op, uint16_t param, const void* data, uint32_t size,
                       tlk_remote_done_handler done, void* context)
{
    if ((uint32_t) service >= TLK_REMOTE_SERVICE_COUNT)
    {
        return false;
    }

    uint32_t irq = tlk_core_interrupt_disable();

    struct tlk_remote_pending* slot = NULL;
    for (uint32_t i = 0; i < CONFIG_TLK_REMOTE_MAX_PENDING; i++)
    {
        if (!tlk_remote_pending[i].used)
        {
            slot = &tlk_remote_pending[i];
            break;
        }
    }

    bool sent = false;
    if (slot != NULL)
    {
        struct tlk_remote_header header = {
            .kind    = TLK_REMOTE_KIND_REQUEST,
            .service = (uint8_t) service,
            .op      = op,
            .seq     = tlk_remote_next_seq,
            .param   = param,
        };

        /* Taken before sending: the answer may come before tlk_remote_send() returns. */
        *slot = (struct tlk_remote_pending){
            .used = true, .seq = header.seq, .done = done, .context = context};

        sent = tlk_remote_send(channel, &header, NULL, data, size);
        if (sent)
        {
            tlk_remote_next_seq++;
        }
        else
        {
            slot->used = false;
        }
    }

    tlk_core_interrupt_restore(irq);
    return sent;
}

/* Forget a call (its answer, if it still comes, is dropped). */
static void tlk_remote_cancel(void* context)
{
    uint32_t irq = tlk_core_interrupt_disable();

    for (uint32_t i = 0; i < CONFIG_TLK_REMOTE_MAX_PENDING; i++)
    {
        if (tlk_remote_pending[i].used && tlk_remote_pending[i].context == context)
        {
            tlk_remote_pending[i].used = false;
        }
    }

    tlk_core_interrupt_restore(irq);
}

/* ==== Client: waiting for a call ==== */

struct tlk_remote_wait
{
    volatile bool done;
    uint32_t      result;
    uint8_t*      answer;
    uint32_t      answer_size;
};

static void tlk_remote_wait_done(void* context, uint32_t result, const void* data, uint32_t size)
{
    struct tlk_remote_wait* wait = context;

    if (wait->answer != NULL)
    {
        if (size > wait->answer_size)
        {
            size = wait->answer_size;
        }
        tlk_remote_copy(wait->answer, data, size);
    }
    wait->answer_size = size;
    wait->result      = result;
    wait->done        = true;
}

static bool tlk_remote_timed_out(uint32_t start)
{
    return (uint32_t) (tlk_stimer_get_tick() - start) >
           (uint32_t) CONFIG_TLK_MAILBOX_TIMEOUT_US * TLK_STIMER_TICK_1US;
}

uint32_t tlk_remote_call_data(enum tlk_mailbox_channel channel, enum tlk_remote_service service,
                              uint8_t op, uint16_t param, const void* data, uint32_t size,
                              void* answer, uint32_t* answer_size)
{
    struct tlk_remote_wait wait = {
        .done        = false,
        .result      = TLK_REMOTE_ERROR,
        .answer      = answer,
        .answer_size = (answer && answer_size) ? *answer_size : 0,
    };
    uint32_t start = tlk_stimer_get_tick();

    /* A full queue (or all calls on their way): the server is busy - wait for room. */
    while (!tlk_remote_submit(channel, service, op, param, data, size, tlk_remote_wait_done, &wait))
    {
        if (tlk_remote_timed_out(start))
        {
            if (answer_size)
            {
                *answer_size = 0;
            }
            return TLK_REMOTE_ERROR;
        }
        (void) tlk_mailbox_poll();
    }

    while (!wait.done)
    {
        if (tlk_remote_timed_out(start))
        {
            tlk_remote_cancel(&wait);
            wait.result      = TLK_REMOTE_ERROR;
            wait.answer_size = 0;
            break;
        }
        (void) tlk_mailbox_poll();
    }

    if (answer_size)
    {
        *answer_size = wait.answer_size;
    }
    return wait.result;
}

uint32_t tlk_remote_call(enum tlk_remote_service service, uint8_t op, uint16_t param, uint32_t arg)
{
    return tlk_remote_call_data(
        TLK_MAILBOX_CHANNEL_NORMAL, service, op, param, &arg, sizeof(arg), NULL, NULL);
}

void tlk_remote_set_event_handler(enum tlk_remote_service service, tlk_remote_event_handler handler)
{
    if ((uint32_t) service < TLK_REMOTE_SERVICE_COUNT)
    {
        tlk_remote_events[service] = handler;
    }
}

/* ==== Server ==== */

void tlk_remote_server_register(enum tlk_remote_service service, tlk_remote_server_handler handler)
{
    if ((uint32_t) service < TLK_REMOTE_SERVICE_COUNT)
    {
        tlk_remote_servers[service] = handler;
    }
}

bool tlk_remote_answer(const struct tlk_remote_request* request, uint32_t result, const void* data,
                       uint32_t size)
{
    struct tlk_remote_header header = {
        .kind    = TLK_REMOTE_KIND_ANSWER,
        .service = request->service,
        .op      = request->op,
        .seq     = request->seq,
        .param   = request->param,
    };

    return tlk_remote_send(request->channel, &header, &result, data, size);
}

bool tlk_remote_send_event(enum tlk_mailbox_channel channel, enum tlk_remote_service service,
                           uint8_t op, uint16_t param, const void* data, uint32_t size)
{
    struct tlk_remote_header header = {
        .kind    = TLK_REMOTE_KIND_EVENT,
        .service = (uint8_t) service,
        .op      = op,
        .param   = param,
    };

    return tlk_remote_send(channel, &header, NULL, data, size);
}

/* ==== Receiving ==== */

_tlk_attribute_ram_code_sec_ static void tlk_remote_receive(enum tlk_mailbox_channel channel,
                                                            const void* msg, uint32_t size)
{
    const struct tlk_remote_header* header = msg;

    if (size < sizeof(*header) || header->service >= TLK_REMOTE_SERVICE_COUNT)
    {
        return;
    }

    const uint8_t* data      = (const uint8_t*) msg + sizeof(*header);
    uint32_t       data_size = size - sizeof(*header);

    switch (header->kind)
    {
    case TLK_REMOTE_KIND_REQUEST:
    {
        struct tlk_remote_request request = {
            .channel = channel,
            .service = header->service,
            .op      = header->op,
            .seq     = header->seq,
            .param   = header->param,
        };

        tlk_remote_server_handler server = tlk_remote_servers[header->service];
        if (server != NULL)
        {
            server(&request, data, data_size);
        }
        else
        {
            (void) tlk_remote_answer(&request, TLK_REMOTE_ERROR, NULL, 0);
        }
        break;
    }

    case TLK_REMOTE_KIND_ANSWER:
        for (uint32_t i = 0; i < CONFIG_TLK_REMOTE_MAX_PENDING; i++)
        {
            struct tlk_remote_pending* slot = &tlk_remote_pending[i];

            if (slot->used && slot->seq == header->seq)
            {
                /* Freed first: the callback may submit the next call. */
                tlk_remote_done_handler done    = slot->done;
                void*                   context = slot->context;
                slot->used                      = false;

                if (done != NULL)
                {
                    uint32_t result = TLK_REMOTE_ERROR;
                    if (data_size >= 4)
                    {
                        tlk_remote_copy((uint8_t*) &result, data, 4);
                        done(context, result, data + 4, data_size - 4);
                    }
                    else
                    {
                        done(context, result, NULL, 0);
                    }
                }
                break;
            }
        }
        /* No call with that number: one given up on (tlk_remote_call() timed out) - dropped. */
        break;

    case TLK_REMOTE_KIND_EVENT:
        if (tlk_remote_events[header->service] != NULL)
        {
            tlk_remote_events[header->service](header->op, header->param, data, data_size);
        }
        break;

    default:
        break;
    }
}

static void tlk_remote_init(void)
{
    tlk_mailbox_set_handler(tlk_remote_receive);
}

/* Before the services' own init (TLK_INIT_PRIORITY_NORMAL), which register their handlers. */
TLK_REGISTER_PRE_INIT(tlk_remote_init, TLK_INIT_LEVEL_DRIVER, TLK_INIT_PRIORITY_HIGH);
