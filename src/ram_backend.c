#include <stddef.h>
#include <string.h>

#include "storage_backend.h"

static uint8_t storage[STORAGE_BLOCK_SIZE * STORAGE_BLOCK_COUNT];

static int valid_range(uint32_t block, uint32_t count)
{
    return count > 0 &&
           block < STORAGE_BLOCK_COUNT &&
           count <= STORAGE_BLOCK_COUNT - block;
}

storage_status_t storage_read(uint32_t block, void *buffer, uint32_t count)
{
    if (buffer == NULL || count == 0) {
        return STORAGE_INVALID_ARGUMENT;
    }
    if (!valid_range(block, count)) {
        return STORAGE_OUT_OF_RANGE;
    }

    memcpy(buffer, &storage[block * STORAGE_BLOCK_SIZE],
           (size_t)count * STORAGE_BLOCK_SIZE);
    return STORAGE_OK;
}

storage_status_t storage_write(uint32_t block, const void *buffer, uint32_t count)
{
    if (buffer == NULL || count == 0) {
        return STORAGE_INVALID_ARGUMENT;
    }
    if (!valid_range(block, count)) {
        return STORAGE_OUT_OF_RANGE;
    }

    memcpy(&storage[block * STORAGE_BLOCK_SIZE], buffer,
           (size_t)count * STORAGE_BLOCK_SIZE);
    return STORAGE_OK;
}

storage_status_t storage_erase(uint32_t block, uint32_t count)
{
    if (count == 0) {
        return STORAGE_INVALID_ARGUMENT;
    }
    if (!valid_range(block, count)) {
        return STORAGE_OUT_OF_RANGE;
    }

    memset(&storage[block * STORAGE_BLOCK_SIZE], 0xFF,
           (size_t)count * STORAGE_BLOCK_SIZE);
    return STORAGE_OK;
}

storage_status_t storage_sync(void)
{
    return STORAGE_OK;
}