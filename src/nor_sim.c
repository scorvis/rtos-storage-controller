#include "nor_sim.h"

#include <stddef.h>
#include <string.h>

#define NOR_CAPACITY (NOR_BLOCK_SIZE * NOR_BLOCK_COUNT)

static uint8_t flash_memory[NOR_CAPACITY];

static int valid_range(uint32_t block, uint32_t count)
{
    return count > 0 &&
           block < NOR_BLOCK_COUNT &&
           count <= NOR_BLOCK_COUNT - block;
}

void nor_sim_init(void)
{
    memset(flash_memory, 0xFF, sizeof(flash_memory));
}

nor_status_t nor_read(uint32_t block, void *buffer, uint32_t count)
{
    if (buffer == NULL || count == 0) {
        return NOR_INVALID_ARGUMENT;
    }

    if (!valid_range(block, count)) {
        return NOR_OUT_OF_RANGE;
    }

    size_t offset = (size_t)block * NOR_BLOCK_SIZE;
    size_t length = (size_t)count * NOR_BLOCK_SIZE;

    memcpy(buffer, &flash_memory[offset], length);
    return NOR_OK;
}

nor_status_t nor_write(uint32_t block, const void *buffer, uint32_t count)
{
    if (buffer == NULL || count == 0) {
        return NOR_INVALID_ARGUMENT;
    }

    if (!valid_range(block, count)) {
        return NOR_OUT_OF_RANGE;
    }

    const uint8_t *source = buffer;
    size_t offset = (size_t)block * NOR_BLOCK_SIZE;
    size_t length = (size_t)count * NOR_BLOCK_SIZE;

    /*
     * Validate the whole request first. A bit may change from 1 to 0,
     * but changing 0 back to 1 requires an erase.
     */
    for (size_t i = 0; i < length; i++) {
        if ((flash_memory[offset + i] & source[i]) != source[i]) {
            return NOR_NEEDS_ERASE;
        }
    }

    /*
     * Process one program page at a time. This loop models the page
     * boundaries; it does not model actual device commands or timing.
     */
    for (size_t page = 0; page < length; page += NOR_PAGE_SIZE) {
        for (size_t i = 0; i < NOR_PAGE_SIZE; i++) {
            flash_memory[offset + page + i] &= source[page + i];
        }
    }

    return NOR_OK;
}

nor_status_t nor_erase(uint32_t block, uint32_t count)
{
    if (count == 0) {
        return NOR_INVALID_ARGUMENT;
    }

    if (!valid_range(block, count)) {
        return NOR_OUT_OF_RANGE;
    }

    size_t offset = (size_t)block * NOR_BLOCK_SIZE;
    size_t length = (size_t)count * NOR_BLOCK_SIZE;

    if (offset % NOR_SECTOR_SIZE != 0 ||
        length % NOR_SECTOR_SIZE != 0) {
        return NOR_INVALID_ARGUMENT;
    }

    memset(&flash_memory[offset], 0xFF, length);
    return NOR_OK;
}