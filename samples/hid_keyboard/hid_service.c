/********************************************************************************************************
 * @file    hid_service.c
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

#include "ble.h"
#include "host/services/inc/svc.h"

#include "hid_service.h"

#define HIDS_START_HDL          SERVICE_HID_START_HDL
#define HIDS_KEYBOARD_REPORT_ID 1
#define HIDS_CCC_LEN            2

/* Attribute indexes in s_hids_attrs, the attribute handle is HIDS_START_HDL + index. */
enum hids_attr_index
{
    HIDS_IDX_SERVICE,
    HIDS_IDX_INCLUDE_BAS,
    HIDS_IDX_PROTOCOL_MODE_DECL,
    HIDS_IDX_PROTOCOL_MODE,
    HIDS_IDX_BOOT_INPUT_DECL,
    HIDS_IDX_BOOT_INPUT,
    HIDS_IDX_BOOT_INPUT_CCC,
    HIDS_IDX_BOOT_OUTPUT_DECL,
    HIDS_IDX_BOOT_OUTPUT,
    HIDS_IDX_REPORT_MAP_DECL,
    HIDS_IDX_REPORT_MAP,
    HIDS_IDX_INFORMATION_DECL,
    HIDS_IDX_INFORMATION,
    HIDS_IDX_CONTROL_POINT_DECL,
    HIDS_IDX_CONTROL_POINT,
    HIDS_IDX_INPUT_DECL,
    HIDS_IDX_INPUT,
    HIDS_IDX_INPUT_CCC,
    HIDS_IDX_INPUT_REFERENCE,
    HIDS_IDX_OUTPUT_DECL,
    HIDS_IDX_OUTPUT,
    HIDS_IDX_OUTPUT_REFERENCE,
    HIDS_IDX_COUNT,
};

/* Battery Service include declaration value, defined by the host's BAS (svc_battery.c). */
extern const uint16_t basIncludeVal[3];

/*
 * Report ID 1: 8-byte keyboard Input Report (modifiers, reserved, 6 key codes)
 * and 1-byte LED Output Report. It matches the Boot Keyboard report layout.
 */
static const uint8_t s_hids_report_map[] = {
    0x05, 0x01,                    // Usage Page (Generic Desktop)
    0x09, 0x06,                    // Usage (Keyboard)
    0xA1, 0x01,                    // Collection (Application)
    0x85, HIDS_KEYBOARD_REPORT_ID, //   Report ID
    0x05, 0x07,                    //   Usage Page (Key Codes)
    0x19, 0xE0,                    //   Usage Minimum (Left Control)
    0x29, 0xE7,                    //   Usage Maximum (Right GUI)
    0x15, 0x00,                    //   Logical Minimum (0)
    0x25, 0x01,                    //   Logical Maximum (1)
    0x75, 0x01,                    //   Report Size (1)
    0x95, 0x08,                    //   Report Count (8)
    0x81, 0x02,                    //   Input (Data, Variable, Absolute) - modifiers
    0x95, 0x01,                    //   Report Count (1)
    0x75, 0x08,                    //   Report Size (8)
    0x81, 0x01,                    //   Input (Constant) - reserved byte
    0x95, 0x05,                    //   Report Count (5)
    0x75, 0x01,                    //   Report Size (1)
    0x05, 0x08,                    //   Usage Page (LEDs)
    0x19, 0x01,                    //   Usage Minimum (Num Lock)
    0x29, 0x05,                    //   Usage Maximum (Kana)
    0x91, 0x02,                    //   Output (Data, Variable, Absolute) - LEDs
    0x95, 0x01,                    //   Report Count (1)
    0x75, 0x03,                    //   Report Size (3)
    0x91, 0x01,                    //   Output (Constant) - LED padding
    0x95, 0x06,                    //   Report Count (6)
    0x75, 0x08,                    //   Report Size (8)
    0x15, 0x00,                    //   Logical Minimum (0)
    0x25, 0x65,                    //   Logical Maximum (101)
    0x05, 0x07,                    //   Usage Page (Key Codes)
    0x19, 0x00,                    //   Usage Minimum (0)
    0x29, 0x65,                    //   Usage Maximum (101)
    0x81, 0x00,                    //   Input (Data, Array) - key codes
    0xC0,                          // End Collection
};
static const uint16_t s_hids_report_mapLen = sizeof(s_hids_report_map);

/*
 * Initial values the attribute table points at. The values the host reads and writes
 * are kept in the state below and served through the read/write callbacks.
 */
static const uint8_t  s_hids_protocol_mode_init    = BLE_HOST_HID_PROTOCOL_MODE_REPORT;
static const uint16_t s_hids_protocol_mode_initLen = sizeof(s_hids_protocol_mode_init);
static const uint8_t  s_hids_keyboard_input_init[8];
static const uint16_t s_hids_keyboard_input_initLen = sizeof(s_hids_keyboard_input_init);
static const uint8_t  s_hids_leds_init;
static const uint16_t s_hids_leds_initLen = sizeof(s_hids_leds_init);

// bcdHID 1.11, country code 0, flags: normally connectable
static const uint8_t  s_hids_information[]  = {0x11, 0x01, 0x00, 0x02};
static const uint16_t s_hids_informationLen = sizeof(s_hids_information);

static const uint8_t  s_hids_input_reference[]   = {HIDS_KEYBOARD_REPORT_ID,
                                                    BLE_HOST_HID_REPORT_TYPE_INPUT};
static const uint16_t s_hids_input_referenceLen  = sizeof(s_hids_input_reference);
static const uint8_t  s_hids_output_reference[]  = {HIDS_KEYBOARD_REPORT_ID,
                                                    BLE_HOST_HID_REPORT_TYPE_OUTPUT};
static const uint16_t s_hids_output_referenceLen = sizeof(s_hids_output_reference);

#define HIDS_REPORT_REFERENCE(value)                                                               \
    ATTS_ATTRIBUTE_INIT_PARAM(ATT_PERMISSIONS_READ,                                                \
                              descriptorReportReferenceAttUuid,                                    \
                              ATTS_SET_NONE,                                                       \
                              sizeof(value),                                                       \
                              &value##Len,                                                         \
                              value)

/* HOGP: every HID characteristic needs an encrypted link, which makes the host pair first. */
static const struct atts_attribute s_hids_attrs[] = {
    ATTS_PRIMARY_SERVICE(serviceHumanInterfaceDeviceAttUuid),
    ATTS_INCLUDE_DEFINE(&basIncludeVal[0]),

    ATTS_CHAR_UUID_ENCR_RDWR_ENTITY_RWCB(
        charPropReadWriteWithout, characteristicProtocolModeAttUuid, s_hids_protocol_mode_init),

    ATTS_CHAR_UUID_ENCR_READ_ENTITY_CB(charPropReadNotify,
                                       characteristicBootKeyboardInputReportAttUuid,
                                       s_hids_keyboard_input_init),
    ATTS_COMMON_CCC_DEFINE_CB,

    ATTS_CHAR_UUID_ENCR_RDWR_ENTITY_RWCB(charPropReadWriteWriteWithout,
                                         characteristicBootKeyboardOutputReportAttUuid,
                                         s_hids_leds_init),

    ATTS_CHAR_UUID_ENCR_READ_POINT_NOCB(charPropRead, characteristicReportMapAttUuid,
                                        s_hids_report_map),

    ATTS_CHAR_UUID_ENCR_READ_ENTITY_NOCB(charPropRead, characteristicHidInformationAttUuid,
                                         s_hids_information),

    ATTS_CHAR_UUID_ENCR_WRITE_NULL(charPropWriteWithout, characteristicHidControlPointAttUuid),

    ATTS_CHAR_UUID_ENCR_READ_ENTITY_CB(charPropReadNotify, characteristicReportAttUuid,
                                       s_hids_keyboard_input_init),
    ATTS_COMMON_CCC_DEFINE_CB,
    HIDS_REPORT_REFERENCE(s_hids_input_reference),

    ATTS_CHAR_UUID_ENCR_RDWR_ENTITY_RWCB(charPropReadWriteWriteWithout, characteristicReportAttUuid,
                                         s_hids_leds_init),
    HIDS_REPORT_REFERENCE(s_hids_output_reference),
};

_Static_assert(sizeof(s_hids_attrs) / sizeof(s_hids_attrs[0]) == HIDS_IDX_COUNT,
               "hids_attr_index does not match s_hids_attrs");

static struct
{
    app_hids_leds_callback                  leds_cb;
    uint8_t                                 protocol_mode;
    uint8_t                                 leds;
    struct ble_host_hid_boot_keyboard_input input;
    // Kept across connections: a bonded host expects its CCC values to persist.
    uint8_t input_ccc[HIDS_CCC_LEN];
    uint8_t boot_input_ccc[HIDS_CCC_LEN];
} s_hids = {.protocol_mode = BLE_HOST_HID_PROTOCOL_MODE_REPORT};

static int hids_read_callback(uint16_t conn_handle, uint8_t opcode, uint16_t attr_handle,
                              uint8_t** out_value, uint16_t* out_value_len)
{
    (void) conn_handle;
    (void) opcode;

    switch (attr_handle - HIDS_START_HDL)
    {
    case HIDS_IDX_PROTOCOL_MODE:
        *out_value     = &s_hids.protocol_mode;
        *out_value_len = sizeof(s_hids.protocol_mode);
        break;

    case HIDS_IDX_BOOT_INPUT:
    case HIDS_IDX_INPUT:
        *out_value     = (uint8_t*) &s_hids.input;
        *out_value_len = sizeof(s_hids.input);
        break;

    case HIDS_IDX_BOOT_OUTPUT:
    case HIDS_IDX_OUTPUT:
        *out_value     = &s_hids.leds;
        *out_value_len = sizeof(s_hids.leds);
        break;

    case HIDS_IDX_BOOT_INPUT_CCC:
        *out_value     = s_hids.boot_input_ccc;
        *out_value_len = HIDS_CCC_LEN;
        break;

    case HIDS_IDX_INPUT_CCC:
        *out_value     = s_hids.input_ccc;
        *out_value_len = HIDS_CCC_LEN;
        break;

    default:
        break;
    }

    return ATT_SUCCESS;
}

static int hids_write_callback(uint16_t conn_handle, uint8_t opcode, uint16_t attr_handle,
                               uint8_t* value, uint16_t value_len)
{
    (void) conn_handle;
    (void) opcode;

    switch (attr_handle - HIDS_START_HDL)
    {
    case HIDS_IDX_PROTOCOL_MODE:
        if (value_len != 1)
        {
            return ATT_ERR_INVALID_ATTRIBUTE_VALUE_LEN;
        }
        if (!HID_CHECK_PROTOCOL_MODE(value[0]))
        {
            return ATT_ERR_VALUE_NOT_ALLOWED;
        }
        s_hids.protocol_mode = value[0];
        break;

    case HIDS_IDX_BOOT_OUTPUT:
    case HIDS_IDX_OUTPUT:
        if (value_len < 1)
        {
            return ATT_ERR_INVALID_ATTRIBUTE_VALUE_LEN;
        }
        s_hids.leds = value[0];
        if (s_hids.leds_cb != NULL)
        {
            s_hids.leds_cb(s_hids.leds);
        }
        break;

    case HIDS_IDX_BOOT_INPUT_CCC:
    case HIDS_IDX_INPUT_CCC:
        if (value_len != HIDS_CCC_LEN)
        {
            return ATT_ERR_INVALID_ATTRIBUTE_VALUE_LEN;
        }
        memcpy(attr_handle - HIDS_START_HDL == HIDS_IDX_INPUT_CCC ? s_hids.input_ccc
                                                                  : s_hids.boot_input_ccc,
               value,
               HIDS_CCC_LEN);
        break;

    case HIDS_IDX_CONTROL_POINT:
        // Suspend / Exit Suspend: nothing to do for this sample.
        if (value_len != 1)
        {
            return ATT_ERR_INVALID_ATTRIBUTE_VALUE_LEN;
        }
        break;

    default:
        break;
    }

    return ATT_SUCCESS;
}

static struct atts_group s_hids_group = {
    NULL,
    s_hids_attrs,
    hids_read_callback,
    hids_write_callback,
    HIDS_START_HDL,
    HIDS_START_HDL + HIDS_IDX_COUNT - 1,
};

void app_hids_init(app_hids_leds_callback leds_cb)
{
    s_hids.leds_cb = leds_cb;
    blc_gatts_addAttributeServiceGroup(&s_hids_group);
}

int app_hids_send_key(uint16_t conn_handle, uint8_t modifiers, uint8_t usage)
{
    uint16_t value_index = s_hids.protocol_mode == BLE_HOST_HID_PROTOCOL_MODE_BOOT
                               ? HIDS_IDX_BOOT_INPUT
                               : HIDS_IDX_INPUT;

    memset(&s_hids.input, 0, sizeof(s_hids.input));
    s_hids.input.modifiers = modifiers;
    s_hids.input.key[0]    = usage;

    return ble_gatts_notify(conn_handle,
                            HIDS_START_HDL + value_index,
                            (const uint8_t*) &s_hids.input,
                            sizeof(s_hids.input));
}

void app_hids_disconnected(void)
{
    s_hids.protocol_mode = BLE_HOST_HID_PROTOCOL_MODE_REPORT;
    memset(&s_hids.input, 0, sizeof(s_hids.input));
}
