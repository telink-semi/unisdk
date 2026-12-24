/********************************************************************************************************
 * @file    main.c
 *
 * @brief   This is the source file for Telink RISC-V MCU
 *
 * @author  Driver Group
 * @date    2019
 *
 * @par     Copyright (c) 2019, Telink Semiconductor (Shanghai) Co., Ltd. ("TELINK")
 *
 *          Licensed under the Apache License, Version 2.0 (the "License");
 *          you may not use this file except in compliance with the License.
 *          You may obtain a copy of the License at
 *
 *              http://www.apache.org/licenses/LICENSE-2.0
 *
 *          Unless required by applicable law or agreed to in writing, software
 *          distributed under the License is distributed on an "AS IS" BASIS,
 *          WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *          See the License for the specific language governing permissions and
 *          limitations under the License.
 *
 *******************************************************************************************************/
#include <string.h>

#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_gpio.h"
#include "core/include/tlk_pm.h"
#include "core/include/tlk_stimer.h"
#include "core/include/tlk_sys.h"
#include "core/include/tlk_uart.h"
#include "drivers/include/tlk_advanced_stimer.h"
#include "system/debug/log/tlk_log.h"
#include "tlk_ble_controller_common.h"
#include "tlk_ble_controller_hci.h"
#include "tlk_ble_controller_initial.h"
#include "tlk_ble_controller_pm.h"

/*
 * BLE controller demo.
 *
 * The controller is shipped as a library with the HCI interface as its only
 * public entry point, so this demo drives everything through HCI commands:
 * a connectable + general discoverable legacy advertisement is started at
 * power-on by injecting the three LE commands locally, and the same UART1 HCI
 * transport is kept for an external host.
 *
 * The main loop also shows the controller power-management contract:
 *   get idle time -> tlk_pm_sleep() -> tlk_ble_ll_pm_resume()
 */

/* CONFIG_TLK_CORE is a bare token (B92, TL321X, TL721X), stringify it. */
#define DEMO_STR1(x)  #x
#define DEMO_STR(x)   DEMO_STR1(x)
#define DEMO_SOC_NAME DEMO_STR(CONFIG_TLK_CORE)

TLK_LOG_CREATE(demo_log, "BLE_CTRL");

#define UART_DEV        (&tlk_uart1)
#define UART_TIMEOUT    TLK_SEC_TO_US(5)
#define HCI_BUFFER_SIZE 256

/* LE Set Advertising Parameters defaults (48 x 0.625 ms = 30 ms). */
#define ADV_INTERVAL_30MS               0x0030
#define ADV_TYPE_CONNECTABLE_UNDIRECTED 0x00
#define ADV_OWN_ADDRESS_PUBLIC          0x00
#define ADV_CHANNEL_ALL                 0x07
#define ADV_FILTER_ALLOW_ALL            0x00

/* HCI LE commands used to start the advertisement. */
#define HCI_OP_LE_SET_ADV_PARAM  0x2006
#define HCI_OP_LE_SET_ADV_DATA   0x2008
#define HCI_OP_LE_SET_ADV_ENABLE 0x200a

static uint8_t           hci_rx_buffer[HCI_BUFFER_SIZE];
static volatile bool     rx_done  = false;
static volatile uint32_t rx_count = 0;

static void rx_handler(struct tlk_uart_xfer_status rx_status)
{
    // On error the received data is dropped
    rx_count = (rx_status.status == TLK_UART_ERROR) ? 0 : rx_status.count;
    rx_done  = true;
}

static void uart_send_bytes(struct tlk_uart_device* dev, const uint8_t* data, uint32_t len,
                            uint32_t timeout_us)
{
    // tlk_uart_tx stops with TLK_UART_TX_INCOMPLETE if the TX FIFO got empty, so send the rest
    while (len)
    {
        struct tlk_uart_xfer_status tx_status = tlk_uart_tx(dev, data, len, timeout_us);

        if (tx_status.status != TLK_UART_TX_INCOMPLETE)
        {
            break;
        }

        data += tx_status.count;
        len -= tx_status.count;
    }
}

/* Controller -> host events. There is no host on UART1 in this demo, so a copy
 * is also logged from the main loop. Only a copy is taken in the interrupt
 * context so the link layer timing is not disturbed. */
static volatile uint8_t  s_hci_evt[16];
static volatile uint32_t s_hci_evt_len;
static volatile uint32_t s_hci_evt_cnt;

static int app_ble_controller_hci_send_data(uint32_t h, uint8_t* para, uint32_t n)
{
    (void) h;
    if (n != 0)
    {
        uint32_t len = (n < sizeof(s_hci_evt)) ? n : sizeof(s_hci_evt);

        for (uint32_t i = 0; i < len; i++)
        {
            s_hci_evt[i] = para[i];
        }

        s_hci_evt_len = len;
        s_hci_evt_cnt++;

        // Send HCI event to UART
        uart_send_bytes(UART_DEV, para, n, UART_TIMEOUT);
    }

    return 0;
}

static void hci_evt_dump(void)
{
    static uint32_t last_cnt = 0;
    uint8_t         evt[sizeof(s_hci_evt)];
    uint32_t        len;

    if (s_hci_evt_cnt == last_cnt)
    {
        return;
    }

    last_cnt = s_hci_evt_cnt;

    len = s_hci_evt_len;
    if (len > sizeof(evt))
    {
        len = sizeof(evt);
    }

    for (uint32_t i = 0; i < len; i++)
    {
        evt[i] = s_hci_evt[i];
    }

    TLK_LOG_INFO(demo_log, "[EVT] n=%" PRIu32, s_hci_evt_cnt);
    TLK_LOG_HEXDUMP_INFO(demo_log, evt, len);
}

/* Feed an HCI command to the controller in H4 framing (0x01, opcode, length). */
static void hci_send_le_command(uint16_t opcode, const uint8_t* params, uint8_t len)
{
    uint8_t frame[4 + 32];

    if (len > sizeof(frame) - 4)
    {
        return;
    }

    frame[0] = 0x01;
    frame[1] = (uint8_t) (opcode & 0xff);
    frame[2] = (uint8_t) (opcode >> 8);
    frame[3] = len;
    if (len)
    {
        memcpy(&frame[4], params, len);
    }

    (void) tlk_ble_controller_hci_handler(frame, 4 + len);
}

/* Connectable + general discoverable advertisement, "TLK721X". */
static void start_advertising(void)
{
    static const uint8_t adv_data[] = {
        0x02,
        0x01,
        0x06, // Flags: LE General Discoverable, BR/EDR not supported
        0x08,
        0x09,
        'T',
        'L',
        'K',
        '7',
        '2',
        '1',
        'X', // Complete Local Name
    };
    uint8_t params[32];

    /* LE Set Advertising Parameters */
    params[0] = ADV_INTERVAL_30MS & 0xff;
    params[1] = ADV_INTERVAL_30MS >> 8;
    params[2] = ADV_INTERVAL_30MS & 0xff;
    params[3] = ADV_INTERVAL_30MS >> 8;
    params[4] = ADV_TYPE_CONNECTABLE_UNDIRECTED;
    params[5] = ADV_OWN_ADDRESS_PUBLIC;
    params[6] = 0;            // peer address type
    memset(&params[7], 0, 6); // peer address
    params[13] = ADV_CHANNEL_ALL;
    params[14] = ADV_FILTER_ALLOW_ALL;
    hci_send_le_command(HCI_OP_LE_SET_ADV_PARAM, params, 15);

    /* LE Set Advertising Data: [length][31 bytes of data] */
    memset(params, 0, sizeof(params));
    params[0] = sizeof(adv_data);
    memcpy(&params[1], adv_data, sizeof(adv_data));
    hci_send_le_command(HCI_OP_LE_SET_ADV_DATA, params, sizeof(params));

    /* LE Set Advertising Enable */
    params[0] = 0x01;
    hci_send_le_command(HCI_OP_LE_SET_ADV_ENABLE, params, 1);
}

/*
 * BLE controller power-management test.
 *
 * The controller only reports for how long the link layer can stay idle; the
 * application is responsible for the actual core sleep:
 *   get idle time -> tlk_pm_sleep() -> tlk_ble_ll_pm_resume()
 */
static uint32_t s_pm_sleep_count   = 0;
static uint32_t s_pm_last_printed  = 0;
static uint32_t s_pm_last_idle_us  = 0;
static uint32_t s_pm_last_slept_us = 0;
static uint32_t s_pm_last_drift_us = 0;
static uint8_t  s_pm_last_timer    = 0;

/* Stimer ticks per 32k tick: 24 MHz / 32768 = 46875 / 64. */
#define PM_STIMER_TICKS_PER_32K_TICKS(num) ((uint32_t) ((uint64_t) (num) * 46875u / 64u))

static void pm_try_sleep(void)
{
    uint32_t idle_us;

    if (!tlk_ble_ll_pm_get_idle_time(&idle_us))
    {
        return;
    }

    /* The 32k counter keeps counting while the core sleeps, so it is an
     * independent reference for the stimer recovery in the PM driver. */
    uint32_t                 t0 = tlk_stimer_get_tick();
    uint32_t                 k0 = tlk_stimer_get_32k_tick();
    enum tlk_pm_sleep_status st =
        tlk_pm_sleep(TLK_PM_SLEEP_MODE_DEEP_RETENTION, TLK_PM_SLEEP_US_TICKS(idle_us));

    if (st != TLK_PM_SLEEP_OK)
    {
        return;
    }

    uint32_t slept_ticks = tlk_stimer_get_tick() - t0;
    uint32_t k1          = tlk_stimer_get_32k_tick();
    tlk_ble_ll_pm_resume(slept_ticks);
    tlk_pm_clear_wakeup_sources();

    s_pm_sleep_count++;
    s_pm_last_idle_us  = idle_us;
    s_pm_last_slept_us = slept_ticks / TLK_STIMER_TICK_1US;

    /* Positive: the recovered stimer is ahead of the 32k reference. */
    {
        uint32_t ref_ticks = PM_STIMER_TICKS_PER_32K_TICKS(k1 - k0);

        s_pm_last_drift_us =
            (slept_ticks > ref_ticks)
                ? (slept_ticks - ref_ticks) / TLK_STIMER_TICK_1US
                : (uint32_t) (-(int32_t) ((ref_ticks - slept_ticks) / TLK_STIMER_TICK_1US));
    }

    /* Judge the wakeup source from the slept window: a near-full sleep means the
     * timer fired (rather than an early GPIO/app wakeup). */
    s_pm_last_timer = (s_pm_last_slept_us <= s_pm_last_idle_us) &&
                      ((s_pm_last_idle_us - s_pm_last_slept_us) < 3000);
}

int main(void)
{
    struct tlk_uart_config config = {
        .baudrate       = 115200,
        .parity         = TLK_UART_PARITY_NONE,
        .stop_bit       = TLK_UART_STOP_BIT_ONE,
        .rx_timeout_mul = TLK_UART_RX_TIMEOUT_MUL_1,
    };
    const struct tlk_gpio_port_pin tx_port_pin = {.port = TLK_GPIO_PORT_B, .pin = TLK_GPIO_PIN_3};
    const struct tlk_gpio_port_pin rx_port_pin = {.port = TLK_GPIO_PORT_B, .pin = TLK_GPIO_PIN_2};

    // HCI transport stays on UART1 (PB3/PB2), the debug console is UART0 and is
    // configured automatically by the log component.
    tlk_uart_configure(UART_DEV, &config);
    tlk_uart_tx_configure(UART_DEV, tx_port_pin);
    tlk_uart_rx_configure(UART_DEV, rx_port_pin);
    tlk_uart_rx_async_set_mode(UART_DEV, TLK_UART_MODE_IRQ);

    // Initialize BLE controller
    int init_status = tlk_ble_controller_initial();

    tlk_ble_controller_hci_registerEventHandler(app_ble_controller_hci_send_data);

    tlk_core_interrupt_enable();

    // Advertising is started through HCI, exactly like a host would do it.
    start_advertising();

    // Receive HCI command from UART
    tlk_uart_rx_async(UART_DEV, hci_rx_buffer, HCI_BUFFER_SIZE, rx_handler);

    TLK_LOG_INFO(
        demo_log, "%s BLE controller demo, init=%d, adv started", DEMO_SOC_NAME, init_status);

    uint32_t beat_ms = tlk_stimer_get_tick() / TLK_STIMER_TICK_1MS;

    // Main loop
    while (1)
    {
        // Drive the BLE link-layer scheduler (starts the systimer IRQ and processes
        // LL state changes such as advertising enable).
        tlk_ble_controller_main_loop_task();

        if (rx_done)
        {
            rx_done = false;

            if (rx_count > 0)
            {
                tlk_ble_controller_hci_handler(hci_rx_buffer, rx_count);
            }

            tlk_uart_rx_async(UART_DEV, hci_rx_buffer, HCI_BUFFER_SIZE, rx_handler);
        }

        // All BLE work is done; if the controller reports an idle window, sleep.
        pm_try_sleep();

        hci_evt_dump();

        /* 1 Hz heartbeat: proves the main loop runs and shows how many events
         * the controller produced (0 means no packet was ever received). */
        {
            uint32_t now_ms = tlk_stimer_get_tick() / TLK_STIMER_TICK_1MS;

            if ((uint32_t) (now_ms - beat_ms) >= 1000)
            {
                beat_ms = now_ms;
                TLK_LOG_INFO(demo_log,
                             "[RUN] t=%" PRIu32 "s pm=%" PRIu32 " evt=%" PRIu32,
                             now_ms / 1000,
                             s_pm_sleep_count,
                             s_hci_evt_cnt);
            }
        }

        if (s_pm_sleep_count != s_pm_last_printed &&
            (s_pm_sleep_count <= 3 || (s_pm_sleep_count % 32) == 0))
        {
            s_pm_last_printed = s_pm_sleep_count;
            TLK_LOG_INFO(demo_log,
                         "[PM] n=%" PRIu32 " idle=%" PRIu32 "us slept=%" PRIu32 "us drift=%" PRId32
                         "us evt=%" PRIu32 " %s",
                         s_pm_sleep_count,
                         s_pm_last_idle_us,
                         s_pm_last_slept_us,
                         (int32_t) s_pm_last_drift_us,
                         s_hci_evt_cnt,
                         s_pm_last_timer ? "timer" : "other");
        }

        // Send the queued log lines here, after the time-critical BLE work.
        TLK_LOG_FLUSH();
    }

    return 0;
}
