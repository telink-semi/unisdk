/********************************************************************************************************
 * @file    hid_service.h
 *
 * @brief   This is the header file for Telink RISC-V MCU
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
#pragma once

#include <stdint.h>

/*
 * HID over GATT keyboard service, defined by the application rather than by the BLE host
 * library, so its reports don't depend on how the library was built.
 */

typedef void (*app_hids_leds_callback)(uint8_t leds);

/**
 * @brief      Add the HID service to the GATT database. Call it after the Battery Service
 *             group is added (the HID service includes it) and before the database hash
 *             is calculated.
 * @param[in]  leds_cb - called with the LED Output Report the host writes (Caps Lock, ...).
 * @return     none.
 */
void app_hids_init(app_hids_leds_callback leds_cb);

/**
 * @brief      Notify the host of a key state: in the Boot Keyboard Input Report in Boot
 *             protocol mode, otherwise in the keyboard Input Report.
 * @param[in]  conn_handle - ACL connection handle.
 * @param[in]  modifiers   - modifier key bits (bit 1: Left Shift, ...).
 * @param[in]  usage       - key usage code, 0 releases all keys.
 * @return     BLE_HOST_ERR_SUCC if the notification was queued, otherwise an error code.
 */
int app_hids_send_key(uint16_t conn_handle, uint8_t modifiers, uint8_t usage);

/**
 * @brief      Reset the per-connection state (protocol mode, pressed keys) on disconnection.
 * @return     none.
 */
void app_hids_disconnected(void);
