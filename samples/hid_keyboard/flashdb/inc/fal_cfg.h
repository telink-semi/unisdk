/********************************************************************************************************
 * @file    fal_cfg.h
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

#ifndef _FAL_CFG_H_
#define _FAL_CFG_H_

#include "properties/tlk_chip.h"

/* Disable logs */
#define FAL_PRINTF(...)
#define FDB_PRINT(...)

#define TLK_FLASH0_DEV_NAME "tlk_flash0"
/* ===================== Flash device Configuration ========================= */
extern struct fal_flash_dev tlk_flash0;

/* flash device table */
#define FAL_FLASH_DEV_TABLE                                                                        \
    {                                                                                              \
        &tlk_flash0,                                                                               \
    }

/* ====================== Partition Configuration ========================== */
/*
 * The BLE host keeps SMP bonds in the "t_sm00" partition (see
 * BLE_HOST_SMP_STORE_PARTITION_NAME in ble_smp_store.c). It is placed 256 KB
 * below the end of the flash, clear of the application image and of the
 * calibration/MAC sectors at the very end of the flash.
 */
#define HID_KEYBOARD_FLASH_SIZE      (UNISDK_CHIP_MEMORY_ROM_SIZE * 1024)
#define HID_KEYBOARD_BOND_PART_SIZE  (32 * 1024)
#define HID_KEYBOARD_BOND_PART_START (HID_KEYBOARD_FLASH_SIZE - 256 * 1024)

#define FAL_PART_HAS_TABLE_CFG
#ifdef FAL_PART_HAS_TABLE_CFG
/* partition table */
#define FAL_PART_TABLE                                                                             \
    {                                                                                              \
        {FAL_PART_MAGIC_WORD,                                                                      \
         "t_sm00",                                                                                 \
         TLK_FLASH0_DEV_NAME,                                                                      \
         HID_KEYBOARD_BOND_PART_START,                                                             \
         HID_KEYBOARD_BOND_PART_SIZE,                                                              \
         0},                                                                                       \
    }
#endif /* FAL_PART_HAS_TABLE_CFG */

#endif /* _FAL_CFG_H_ */
