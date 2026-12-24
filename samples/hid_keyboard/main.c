/********************************************************************************************************
 * @file    main.c
 *
 * @brief   This is the source file for Telink RISC-V MCU
 *
 * @author  Driver Group
 * @date    2026
 *
 * @par     Copyright (c) 2026, Telink Semiconductor (Shanghai) Co., Ltd. ("TELINK")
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

#include "api/include/tlk_time.h"
#include "ble.h"
#include "common/include/tlk_utils.h"
#include "common/leh.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_gpio.h"
#include "system/debug/log/tlk_log.h"
#include "tlk_ble_controller_common.h"
#include "tlk_ble_host_sal.h"

#if TLK_IS_ENABLED(CONFIG_TLK_PM)
#include "api/include/tlk_led.h"
#include "common/include/tlk_init.h"
#include "core/include/tlk_pm.h"
#include "core/include/tlk_stimer.h"
#include "tlk_ble_controller_pm.h"

#if TLK_IS_ENABLED(CONFIG_TLK_HID_KEYBOARD_SLEEP_DEEP_RETENTION)
#define APP_PM_SLEEP_MODE TLK_PM_SLEEP_MODE_DEEP_RETENTION
#else
#define APP_PM_SLEEP_MODE TLK_PM_SLEEP_MODE_SUSPEND
#endif
#endif

/*
 * Board setup (as in samples/pm_demo):
 * KEY0 wakes the chip up, so the key matrix must stay powered during the sleep. It can't be fed
 * from a GPIO: the pad voltage isn't stable during the sleep, so a key press may not wake the
 * chip. Connect KEY_2 (KEY3 on the board markup) to VBAT on the back side of the board.
 */
#pragma message("Connect KEY_2 (KEY3 on the board) to VBAT, see the top of main.c")

#include "hid_service.h"

TLK_LOG_CREATE(hid_keyboard, "HID_KEYBOARD");

/* Up to 16 characters, so the name fits into the advertising packet. */
#define APP_DEVICE_NAME "TLK HID Keyboard"

/* Typed on each button press, US layout. Unsupported characters are skipped. */
#define APP_TEST_TEXT "Hello from Telink BLE HID keyboard! 0123456789"

#define APP_ADV_INTERVAL_MS     50
#define APP_BOND_MAX_COUNT      4
#define APP_BUTTON_DEBOUNCE_MS  20
#define APP_KEY_INTERVAL_MS     CONFIG_TLK_HID_KEYBOARD_KEY_INTERVAL_MS
#define APP_CONN_HANDLE_INVALID 0xFFFF

#define APP_MODIFIER_LEFT_SHIFT 0x02
#define APP_LED_CAPS_LOCK       0x02

#if TLK_IS_ENABLED(CONFIG_TLK_HID_KEYBOARD_TEXT_ENTER)
#define APP_TEXT APP_TEST_TEXT "\n"
#else
#define APP_TEXT APP_TEST_TEXT
#endif

_Static_assert(sizeof(APP_DEVICE_NAME) - 1 <= 16, "Device name must not exceed 16 characters");

static const struct ad_data_flags s_adv_flags = {
    .header.length                      = 0x02,
    .header.type                        = DT_FLAGS,
    .flags.le_general_discoverable_mode = 1,
    .flags.br_edr_not_supported         = 1,
};

static const struct ad_data_appearance s_adv_appearance = {
    .header.length = 0x03,
    .header.type   = DT_APPEARANCE,
    .appearance    = GAP_APPEARANCE_HID_KEYBOARD,
};

static const struct
{
    struct ltv_data header;
    uint16_t        uuid[1];
} __attribute__((packed)) s_adv_service_uuid = {
    .header.length = 0x03,
    .header.type   = DT_COMPLETE_LIST_16BIT_SERVICE_UUID,
    .uuid          = {SERVICE_UUID_HUMAN_INTERFACE_DEVICE},
};

static const struct ad_data_complete_local_name_complete s_adv_name = {
    .header.length = sizeof(APP_DEVICE_NAME),
    .header.type   = DT_COMPLETE_LOCAL_NAME,
    .name          = APP_DEVICE_NAME,
};

static const struct ltv_data* s_adv_data[] = {
    (const struct ltv_data*) &s_adv_flags,
    (const struct ltv_data*) &s_adv_appearance,
    (const struct ltv_data*) &s_adv_service_uuid,
    (const struct ltv_data*) &s_adv_name,
    NULL, // end of advertisement data
};

static const struct ltv_data* s_scan_rsp_data[] = {
    (const struct ltv_data*) &s_adv_name,
    NULL, // end of scan response data
};

static struct
{
    uint16_t conn_handle;
    bool     secured;
} s_app_link = {.conn_handle = APP_CONN_HANDLE_INVALID};

static struct
{
    bool     active;
    bool     key_down;
    size_t   pos;
    uint32_t last_ms;
} s_app_typing;

static struct
{
    bool     stable_state;
    bool     last_state;
    uint32_t changed_ms;
} s_app_button;

/* ---------------------------------------------------------------------------------------------- */
/* Text to HID usage conversion (US layout) */
/* ---------------------------------------------------------------------------------------------- */

static bool app_char_to_usage(char ch, uint8_t* usage, uint8_t* modifiers)
{
    static const char    plain[]   = "-=[]\\;'`,./";
    static const char    shifted[] = "_+{}|:\"~<>?";
    static const uint8_t codes[]   = {
        0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38};
    static const char digits_shifted[] = "!@#$%^&*()";
    const char*       p;

    *modifiers = 0;

    if (ch >= 'a' && ch <= 'z')
    {
        *usage = 0x04 + (ch - 'a');
    }
    else if (ch >= 'A' && ch <= 'Z')
    {
        *usage     = 0x04 + (ch - 'A');
        *modifiers = APP_MODIFIER_LEFT_SHIFT;
    }
    else if (ch >= '1' && ch <= '9')
    {
        *usage = 0x1E + (ch - '1');
    }
    else if (ch == '0')
    {
        *usage = 0x27;
    }
    else if (ch == '\n')
    {
        *usage = 0x28;
    }
    else if (ch == '\t')
    {
        *usage = 0x2B;
    }
    else if (ch == ' ')
    {
        *usage = 0x2C;
    }
    else if (ch != '\0' && (p = strchr(plain, ch)) != NULL)
    {
        *usage = codes[p - plain];
    }
    else if (ch != '\0' && (p = strchr(shifted, ch)) != NULL)
    {
        *usage     = codes[p - shifted];
        *modifiers = APP_MODIFIER_LEFT_SHIFT;
    }
    else if (ch != '\0' && (p = strchr(digits_shifted, ch)) != NULL)
    {
        *usage     = 0x1E + (p - digits_shifted);
        *modifiers = APP_MODIFIER_LEFT_SHIFT;
    }
    else
    {
        return false;
    }

    return true;
}

/* ---------------------------------------------------------------------------------------------- */
/* Key report sending                                                                             */
/* ---------------------------------------------------------------------------------------------- */

static void app_typing_start(void)
{
    if (!s_app_link.secured)
    {
        TLK_LOG_INFO(hid_keyboard, "[APP] button ignored: no paired host connected");
        return;
    }

    if (s_app_typing.active)
    {
        return;
    }

    TLK_LOG_INFO(hid_keyboard, "[APP] typing: \"%s\"", APP_TEST_TEXT);
    s_app_typing.active   = true;
    s_app_typing.key_down = false;
    s_app_typing.pos      = 0;
}

/* Sends one report per call: key press, then key release, for every character. */
static void app_typing_process(void)
{
    static const char text[] = APP_TEXT;
    uint8_t           usage = 0, modifiers = 0;

    if (!s_app_typing.active)
    {
        return;
    }

    if (!s_app_link.secured)
    {
        s_app_typing.active = false;
        return;
    }

    uint32_t now = tlk_api_time_millis();
    if ((uint32_t) (now - s_app_typing.last_ms) < APP_KEY_INTERVAL_MS)
    {
        return;
    }

    if (!s_app_typing.key_down)
    {
        if (s_app_typing.pos >= sizeof(text) - 1)
        {
            s_app_typing.active = false;
            TLK_LOG_INFO(hid_keyboard, "[APP] typing done");
            return;
        }

        if (!app_char_to_usage(text[s_app_typing.pos], &usage, &modifiers))
        {
            s_app_typing.pos++;
            return;
        }
    }

    /* On failure (e.g. TX buffers full) the same report is retried on the next interval. */
    if (app_hids_send_key(s_app_link.conn_handle, modifiers, usage) == BLE_HOST_ERR_SUCC)
    {
        if (s_app_typing.key_down)
        {
            s_app_typing.pos++;
        }
        s_app_typing.key_down = !s_app_typing.key_down;
    }
    s_app_typing.last_ms = now;
}

/* ---------------------------------------------------------------------------------------------- */
/* Board button and LEDs                                                                          */
/* ---------------------------------------------------------------------------------------------- */

static void app_board_init(void)
{
    tlk_gpio_configure(PINMUX_LED_0_PORT, PINMUX_LED_0_PIN, TLK_GPIO_OUTPUT);
    tlk_gpio_configure(PINMUX_LED_1_PORT, PINMUX_LED_1_PIN, TLK_GPIO_OUTPUT);

    /*
     * EVK keys form a matrix: KEY_2 is wired to VBAT (see the top of the file), so pressing
     * the key reads '1' on KEY_0.
     */
#if TLK_IS_ENABLED(CONFIG_TLK_PM)
    tlk_pm_set_gpio_wakeup(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_PM_GPIO_WAKEUP_LEVEL_HIGH);
#endif

    tlk_gpio_configure(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_GPIO_INPUT_PULL_DOWN);
}

/* Returns true once per debounced button press. */
static bool app_button_pressed(void)
{
    bool     state = tlk_gpio_pin_read(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN);
    uint32_t now   = tlk_api_time_millis();

    if (state != s_app_button.last_state)
    {
        s_app_button.last_state = state;
        s_app_button.changed_ms = now;
        return false;
    }

    if (state != s_app_button.stable_state &&
        (uint32_t) (now - s_app_button.changed_ms) >= APP_BUTTON_DEBOUNCE_MS)
    {
        s_app_button.stable_state = state;
        return s_app_button.stable_state;
    }

    return false;
}

/* LED_0 is on while a paired host is connected over an encrypted link. */
static void app_link_update(void)
{
    bool secured = false;

    if (s_app_link.conn_handle != APP_CONN_HANDLE_INVALID)
    {
        struct ble_host_conn* conn = ble_host_conn_find_by_conn_handle(s_app_link.conn_handle);
        secured                    = conn != NULL && conn->enc_flag;
    }

    if (secured != s_app_link.secured)
    {
        s_app_link.secured = secured;
        tlk_gpio_pin_write(PINMUX_LED_0_PORT, PINMUX_LED_0_PIN, secured);
        TLK_LOG_INFO(
            hid_keyboard, "[APP] link %s", secured ? "encrypted, ready to type" : "not encrypted");
    }
}

static void app_set_caps_lock_led(uint8_t leds)
{
    tlk_gpio_pin_write(PINMUX_LED_1_PORT, PINMUX_LED_1_PIN, (leds & APP_LED_CAPS_LOCK) != 0);
}

/* ---------------------------------------------------------------------------------------------- */
/* Power management                                                                               */
/* ---------------------------------------------------------------------------------------------- */

#if TLK_IS_ENABLED(CONFIG_TLK_PM)

/*
 * The controller only reports for how long the link layer can stay idle; the application
 * does the actual sleep (see samples/ble_controller_demo):
 *   get idle time -> tlk_pm_sleep() -> tlk_ble_ll_pm_resume()
 * The window is also limited by the host's next SAL timer and the next key report, and
 * there is no sleep while the host has work pending or the button is pressed or bouncing
 * (the KEY_0 wakeup is level triggered, so a held key would wake the chip up at once).
 */
static void app_pm_sleep(void)
{
    uint32_t idle_us;
    uint32_t host_ms = tlk_ble_host_next_loop();

    if (host_ms == 0 || s_app_button.last_state || s_app_button.stable_state ||
        tlk_gpio_pin_read(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN))
    {
        return;
    }

    if (!tlk_ble_ll_pm_get_idle_time(&idle_us))
    {
        return;
    }

    if (host_ms < idle_us / 1000)
    {
        idle_us = host_ms * 1000;
    }

    if (s_app_typing.active)
    {
        uint32_t passed_ms = tlk_api_time_millis() - s_app_typing.last_ms;

        if (passed_ms >= APP_KEY_INTERVAL_MS)
        {
            return;
        }

        idle_us = TLK_MIN(idle_us, (APP_KEY_INTERVAL_MS - passed_ms) * 1000);
    }

    // Only the configured mode is used; a window too short for it is not slept through.
    uint32_t                 t0 = tlk_stimer_get_tick();
    enum tlk_pm_sleep_status st = tlk_pm_sleep(APP_PM_SLEEP_MODE, TLK_PM_SLEEP_US_TICKS(idle_us));

    if (st == TLK_PM_SLEEP_OK)
    {
        tlk_ble_ll_pm_resume(tlk_stimer_get_tick() - t0);
    }
}

void before_sleep(void)
{
    tlk_api_led_off(0);
}

void after_sleep(void)
{
    tlk_api_led_on(0);
}

TLK_REGISTER_BEFORE_SLEEP(before_sleep, TLK_INIT_LEVEL_APPLICATION, TLK_INIT_PRIORITY_NORMAL)
TLK_REGISTER_AFTER_SLEEP(after_sleep, TLK_INIT_LEVEL_APPLICATION, TLK_INIT_PRIORITY_NORMAL)
TLK_REGISTER_BEFORE_SUSPEND(before_sleep, TLK_INIT_LEVEL_APPLICATION, TLK_INIT_PRIORITY_NORMAL)
TLK_REGISTER_AFTER_SUSPEND(after_sleep, TLK_INIT_LEVEL_APPLICATION, TLK_INIT_PRIORITY_NORMAL)

#else

static inline void app_pm_sleep(void) {}

#endif

/* ---------------------------------------------------------------------------------------------- */
/* BLE callbacks                                                                                  */
/* ---------------------------------------------------------------------------------------------- */

static void app_connected_callback(struct ble_host_conn* conn)
{
    TLK_LOG_INFO(hid_keyboard, "[APP] connected, ACL handle: 0x%03x", conn->conn_handle);

    if (conn->role == BLE_HOST_ACL_ROLE_PERIPHERAL)
    {
        s_app_link.conn_handle = conn->conn_handle;
    }
}

static void app_disconnected_callback(struct ble_host_conn* conn, uint8_t reason)
{
    TLK_LOG_INFO(hid_keyboard,
                 "[APP] disconnected, ACL handle: 0x%03x, reason: 0x%02x",
                 conn->conn_handle,
                 reason);

    if (conn->conn_handle == s_app_link.conn_handle)
    {
        s_app_link.conn_handle = APP_CONN_HANDLE_INVALID;
        s_app_typing.active    = false;
        app_hids_disconnected();
        app_set_caps_lock_led(0);
    }

    ble_host_gap_adv_start();
}

static const struct ble_host_acl_conn_callbacks s_app_acl_callbacks = {
    .connected    = app_connected_callback,
    .disconnected = app_disconnected_callback,
};

static void app_pairing_start_callback(uint16_t                                  conn_handle,
                                       const struct ble_host_smp_pairing_params* params)
{
    (void) params;
    TLK_LOG_INFO(hid_keyboard, "[APP] pairing started, ACL handle: 0x%03x", conn_handle);
}

static void app_pairing_finish_callback(uint16_t conn_handle, uint8_t reason)
{
    TLK_LOG_INFO(hid_keyboard,
                 "[APP] pairing finished, ACL handle: 0x%03x, reason: 0x%02x",
                 conn_handle,
                 reason);
}

static void app_ble_init(void)
{
    blc_svc_addCoreGroup();
    blc_svc_addDisGroup();
    blc_svc_addBasGroup();
    blc_svc_basSetBatteryLevel(100);

    // After the BAS group: the HID service includes the Battery Service.
    app_hids_init(app_set_caps_lock_led);

    blc_svc_calculateDatabaseHash();
    blc_svc_setDeviceName(APP_DEVICE_NAME);
    blc_svc_setAppearance(GAP_APPEARANCE_HID_KEYBOARD);

    ble_host_gap_adv_set_adv_ind_param(APP_ADV_INTERVAL_MS, s_adv_data, s_scan_rsp_data);

    ble_host_acl_conn_register_user_data(BLE_HOST_APP_DATA1_USER_ID, &s_app_acl_callbacks);
    ble_host_smp_initial(
        BLE_HOST_SMP_LEGACY_JUST_WORKS(app_pairing_start_callback, app_pairing_finish_callback));
    ble_host_smp_store_init(APP_BOND_MAX_COUNT, 0);
}

int main(void)
{
    TLK_LOG_INFO(hid_keyboard, "BLE HID keyboard starting...");

    app_board_init();

    ble_host_v1_init(NULL, NULL);
    tlk_core_interrupt_enable();

    app_ble_init();
    ble_host_gap_adv_start();
    TLK_LOG_INFO(hid_keyboard, "[APP] advertising as \"%s\"", APP_DEVICE_NAME);

    while (1)
    {
        tlk_ble_controller_main_loop_task();

        if (tlk_ble_host_next_loop() == 0)
            tlk_ble_host_loop();

        app_link_update();

        if (app_button_pressed())
        {
            app_typing_start();
        }

        app_typing_process();

        // All BLE and application work is done: sleep through the idle window, if any.
        app_pm_sleep();

        // Send the queued log lines here, after the time-critical BLE work.
        TLK_LOG_FLUSH();
    }

    return 0;
}
