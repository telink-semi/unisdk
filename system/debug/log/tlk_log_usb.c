#include "common/include/tlk_init.h"
#include "common/include/tlk_utils.h"
#include "include/tlk_mtimer.h"
#include "properties/tlk_mtimer.h"
#include "system/osal/tlk_osal_priv.h"
#include "tlk_log.h"
#include "tusb.h"

tusb_desc_device_t const desc_device = {
    .bLength         = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB          = 0x0200,

    // Use Miscellaneous Class (0xEF) to support Interface Association Descriptor (IAD)
    // This is best practice for CDC to ensure drivers load correctly on Windows/Linux
    .bDeviceClass    = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,

    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor  = CONFIG_TLK_USB_VENDOR_ID,  // Example Vendor ID
    .idProduct = CONFIG_TLK_USB_PRODUCT_ID, // Example Product ID
    .bcdDevice = CONFIG_TLK_USB_DEVICE_VERSION,

    .iManufacturer = 0x01,
    .iProduct      = 0x02,
    .iSerialNumber = 0x03,

    .bNumConfigurations = 0x01,
};

uint8_t const* tud_descriptor_device_cb(void)
{
    return (uint8_t const*) &desc_device;
}

// --------------------------------------------------------------------+
// Configuration Descriptor
// --------------------------------------------------------------------+

// Define Endpoint Numbers
#define EPNUM_CDC_NOTIF CONFIG_TLK_USB_CDC_NOTIF_EP
#define EPNUM_CDC_OUT   CONFIG_TLK_USB_CDC_OUT_EP
#define EPNUM_CDC_IN    CONFIG_TLK_USB_CDC_IN_EP

// Define Interface Indices (Fixes your "invalid interface number" error)
enum
{
    ITF_NUM_CDC = 0,
    ITF_NUM_CDC_DATA,
    ITF_NUM_TOTAL // EQUALS 2. This fixes "descriptor's value: 1" error.
};

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

uint8_t const desc_configuration[] = {
    // Config number, interface count, string index, total length, attributes, power in mA
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

    // Interface number, string index, EP notification address and size, EP data address (out, in)
    // and size.
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 4, EPNUM_CDC_NOTIF, 8, EPNUM_CDC_OUT, EPNUM_CDC_IN, 64),
};

uint8_t const* tud_descriptor_configuration_cb(uint8_t index)
{
    (void) index; // ignore index
    return desc_configuration;
}

// --------------------------------------------------------------------+
// String Descriptors
// --------------------------------------------------------------------+
char const* string_desc_arr[] = {
    (const char[]){0x09, 0x04},                       // 0: Supported Language is English (0x0409)
    TLK_TO_STR(CONFIG_TLK_USB_DEVICE_MANUFACTURER),   // 1: Manufacturer
    TLK_TO_STR(CONFIG_TLK_USB_DEVICE_PRODUCT_NAME),   // 2: Product
    TLK_TO_STR(CONFIG_TLK_USB_DEVICE_SERIAL_NUMBER),  // 3: Serials
    TLK_TO_STR(CONFIG_TLK_USB_DEVICE_INTERFACE_NAME), // 4: Interface Name
};

static uint16_t _desc_str[32];

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void) langid;
    uint8_t chr_count;

    if (index == 0)
    {
        memcpy(&_desc_str[1], string_desc_arr[0], 2);
        chr_count = 1;
    }
    else
    {
        if (!(index < sizeof(string_desc_arr) / sizeof(string_desc_arr[0])))
            return NULL;

        const char* str = string_desc_arr[index];
        chr_count       = strlen(str);

        if (chr_count > sizeof(_desc_str) / sizeof(_desc_str[0]))
            return NULL;

        // Convert ASCII string into UTF-16
        for (uint8_t i = 0; i < chr_count; i++)
            _desc_str[1 + i] = str[i];
    }

    // first byte is length, second byte is descriptor type
    _desc_str[0] = (TUSB_DESC_STRING << 8) | (2 * chr_count + 2);

    return _desc_str;
}

//--------------------------------------------------------------------+
// Logger backend implementation
//--------------------------------------------------------------------+

#define TLK_DEBUG_LOG_USB_TIMEOUT_US 100000

void tlk_debug_log_write(const char* buf, size_t len)
{
    if (!tud_cdc_connected()) // mounted + DTR, i.e. a terminal is open
    {
        return;
    }

    uint64_t last_progress = tlk_mtimer_get_mtime();

    while (len)
    {
        uint32_t written = tud_cdc_write(buf, len); // takes what fits in the TX FIFO
        tud_cdc_write_flush();

        if (written)
        {
            buf += written;
            len -= written;
            last_progress = tlk_mtimer_get_mtime();
            continue;
        }

        if (!tud_cdc_connected() ||
            tlk_mtimer_get_mtime() - last_progress > ((uint64_t) TLK_DEBUG_LOG_USB_TIMEOUT_US *
                                                      UNISDK_MTIMER_CYCLES_PER_SECOND / 1000000))
        {
            break; // host is gone or stopped reading, the rest of the line is dropped
        }

#if TLK_IS_ENABLED(CONFIG_TLK_OS)
        // TX FIFO is full: the USB device task completes the transfer, wait a tick if possible
        if (!tlk_osal_priv_can_block())
        {
            break;
        }
        TLK_OSAL_PRIV_DELAY(1);
#else
        tud_task(); // TX FIFO is full: process the USB events, so the transfer completes
#endif
    }

    tud_cdc_write_flush(); // flush in the loop does nothing while the previous transfer is busy
}

void tlk_debug_log_usb_init(void)
{
    tusb_init();
}

TLK_REGISTER_PRE_INIT(tlk_debug_log_usb_init, TLK_INIT_LEVEL_APPLICATION, TLK_INIT_PRIORITY_HIGH)

//--------------------------------------------------------------------+
// TinyUSB Callbacks (Required to avoid linker errors in some setups)
//--------------------------------------------------------------------+

// Invoked when device is mounted (configured)
void tud_mount_cb(void) {}

// Invoked when device is unmounted
void tud_umount_cb(void) {}

// Invoked when USB bus is suspended
// remote_wakeup_en: if host allows us to perform remote wakeup
void tud_suspend_cb(bool remote_wakeup_en)
{
    (void) remote_wakeup_en;
}

// Invoked when USB bus is resumed
void tud_resume_cb(void) {}

// Invoked when CDC line coding is changed (baud rate, parity, etc.)
void tud_cdc_line_coding_cb(uint8_t itf, const cdc_line_coding_t* p_line_coding)
{
    (void) itf;
    (void) p_line_coding;
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts)
{
    (void) itf;
    (void) dtr;
    (void) rts;
}
