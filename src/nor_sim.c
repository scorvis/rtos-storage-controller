#include "nor_sim.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define NOR_CAPACITY (NOR_BLOCK_SIZE * NOR_BLOCK_COUNT)

static uint8_t flash_memory[NOR_CAPACITY];
static bool interrupt_enabled;
static uint32_t bytes_remaining;

static int valid_range(uint32_t block, uint32_t count)
{
    return count > 0 &&
           block < NOR_BLOCK_COUNT &&
           count <= NOR_BLOCK_COUNT - block;
}

/* Return false before modifying the next byte when the budget is exhausted. */
static bool can_modify_byte(void)
{
    if (!interrupt_enabled) {
        return true;
    }

    if (bytes_remaining == 0) {
        return false;
    }

    bytes_remaining--;
    return true;
}

void nor_sim_init(void)
{
    memset(flash_memory, 0xFF, sizeof(flash_memory));
    nor_sim_clear_interrupt();
}

void nor_sim_interrupt_after(uint32_t bytes)
{
    interrupt_enabled = true;
    bytes_remaining = bytes;
}

void nor_sim_clear_interrupt(void)
{
    interrupt_enabled = false;
    bytes_remaining = 0;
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

    /* Reject attempts to program a 0 bit back to 1. */
    for (size_t i = 0; i < length; i++) {
        if ((flash_memory[offset + i] & source[i]) != source[i]) {
            return NOR_NEEDS_ERASE;
        }
    }

    for (size_t page = 0; page < length; page += NOR_PAGE_SIZE) {
        for (size_t i = 0; i < NOR_PAGE_SIZE; i++) {
            if (!can_modify_byte()) {
                return NOR_INTERRUPTED;
            }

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

    for (size_t i = 0; i < length; i++) {
        if (!can_modify_byte()) {
            return NOR_INTERRUPTED;
        }

        flash_memory[offset + i] = 0xFF;
    }

    return NOR_OK;
}