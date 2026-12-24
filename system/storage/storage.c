#include "storage.h"
#include "common/include/tlk_utils.h"
#include "storage_device.h"
#include <errno.h>
#include <string.h>

static int tlk_storage_modify_pages(struct tlk_storage_device* dev, uintptr_t addr, const void* buf,
                                    size_t len)
{
    int result = 0;

    while (len)
    {
        size_t page_offset = addr % dev->page;
        size_t page_len    = TLK_MIN(len, dev->page - page_offset);

        result = dev->read(dev, addr, &dev->buffer[page_offset], page_len);
        if (result)
        {
            break;
        }
        bool no_erase = true, same_data = true;

        for (size_t i = 0; (no_erase || same_data) && i < page_len; ++i)
        {
            uint8_t bt_old = dev->buffer[page_offset + i];
            uint8_t bt_new = buf ? ((const uint8_t*) buf)[i] : dev->clean_byte;

            if (same_data && (bt_old != bt_new))
            {
                same_data = false;
            }
            if (no_erase && (bt_new & (~bt_old)))
            {
                no_erase = false;
            }
        }
        if (!same_data)
        {
            if (!no_erase)
            {
                if (page_offset)
                {
                    result = dev->read(dev, addr - page_offset, dev->buffer, page_offset);
                    if (result)
                    {
                        break;
                    }
                }
                if (buf)
                {
                    memcpy(&dev->buffer[page_offset], buf, page_len);
                }
                else
                {
                    memset(&dev->buffer[page_offset], dev->clean_byte, page_len);
                }
                if (page_offset + page_len < dev->page)
                {
                    result = dev->read(dev,
                                       addr + page_len,
                                       &dev->buffer[page_offset + page_len],
                                       dev->page - (page_offset + page_len));
                    if (result)
                    {
                        break;
                    }
                }
                result = dev->erase(dev, addr - page_offset, dev->page);
                if (result)
                {
                    break;
                }
                /* erased, need to restore from buffer */
                /* remove tail and head clean bytes */
                size_t head_clean = 0, tail_clean = 0;
                bool   head_count = true, tail_count = true;

                for (size_t i = 0; (head_count || tail_count) && i < dev->page; ++i)
                {
                    if (dev->buffer[i] != dev->clean_byte)
                    {
                        head_count = false;
                    }
                    if (dev->buffer[dev->page - 1 - i] != dev->clean_byte)
                    {
                        tail_count = false;
                    }
                    if (head_count)
                    {
                        head_clean++;
                    }
                    if (tail_count)
                    {
                        tail_clean++;
                    }
                    if (head_clean + tail_clean >= dev->page)
                    {
                        /* empty array detected */
                        break;
                    }
                }
                if (head_clean + tail_clean < dev->page)
                {
                    result = dev->write(dev,
                                        addr - page_offset + head_clean,
                                        &dev->buffer[head_clean],
                                        dev->page - head_clean - tail_clean);
                    if (result)
                    {
                        break;
                    }
                }
            }
            else if (buf)
            {
                /* no erase, so just write required area */
                result = dev->write(dev, addr, buf, page_len);
                if (result)
                {
                    break;
                }
            }
        }
        len -= page_len;
        addr += page_len;
        if (buf)
        {
            buf = (const uint8_t*) buf + page_len;
        }
    }
    return result;
}

/* No page access, so just write the area with clean bytes */
static int tlk_storage_erase_area(struct tlk_storage_device* dev, uintptr_t addr, size_t len)
{
    int result = 0;

    if (!dev->write || !dev->buffer)
    {
        return -ENOSYS;
    }

    memset(dev->buffer, dev->clean_byte, TLK_MIN(len, STORAGE_DEVICE_DEFAULT_BUFFER_SIZE));
    while (len)
    {
        size_t tmp_len = TLK_MIN(len, STORAGE_DEVICE_DEFAULT_BUFFER_SIZE);

        result = dev->write(dev, addr, dev->buffer, tmp_len);
        if (result)
        {
            break;
        }
        len -= tmp_len;
        addr += tmp_len;
    }
    return result;
}

/* Page access: update (or erase if buf is NULL) the required pages, keep head & tail if exist */
static int tlk_storage_update_pages(struct tlk_storage_device* dev, uintptr_t addr, const void* buf,
                                    size_t len)
{
    if (!dev->read || !dev->buffer || !dev->erase || !dev->write)
    {
        return -ENOSYS;
    }
    return tlk_storage_modify_pages(dev, addr, buf, len);
}

int tlk_storage_read(uintptr_t addr, void* buf, size_t len)
{
    if (!buf || !len)
    {
        return -EINVAL;
    }
    struct tlk_storage_device* dev = tlk_storage_find_device(addr, len);

    if (!dev)
    {
        return -ENODEV;
    }
    if (!dev->read)
    {
        return -ENOSYS;
    }

    /* Also against a concurrent page update (the page is erased in between) */
    TLK_OSAL_PRIV_MUTEX_TAKE(dev->mutex, TLK_OSAL_MAX_DELAY);
    int result = dev->read(dev, addr, buf, len);
    TLK_OSAL_PRIV_MUTEX_GIVE(dev->mutex);

    return result;
}

int tlk_storage_erase(uintptr_t addr, size_t len)
{
    if (!len)
    {
        return -EINVAL;
    }
    struct tlk_storage_device* dev = tlk_storage_find_device(addr, len);

    if (!dev)
    {
        return -ENODEV;
    }

    TLK_OSAL_PRIV_MUTEX_TAKE(dev->mutex, TLK_OSAL_MAX_DELAY);
    int result = dev->page ? tlk_storage_update_pages(dev, addr, NULL, len)
                           : tlk_storage_erase_area(dev, addr, len);
    TLK_OSAL_PRIV_MUTEX_GIVE(dev->mutex);

    return result;
}

int tlk_storage_write(uintptr_t addr, const void* buf, size_t len)
{
    if (!buf || !len)
    {
        return -EINVAL;
    }
    struct tlk_storage_device* dev = tlk_storage_find_device(addr, len);

    if (!dev)
    {
        return -ENODEV;
    }

    int result;

    TLK_OSAL_PRIV_MUTEX_TAKE(dev->mutex, TLK_OSAL_MAX_DELAY);
    if (dev->page)
    {
        result = tlk_storage_update_pages(dev, addr, buf, len);
    }
    else
    {
        /* No page access, so just overwrite the area with new bytes */
        result = dev->write ? dev->write(dev, addr, buf, len) : -ENOSYS;
    }
    TLK_OSAL_PRIV_MUTEX_GIVE(dev->mutex);

    return result;
}
