#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#include "storage_backend.h"

#define STORAGE_FILE "storage.img"

static FILE *device;

static int valid_range(uint32_t block, uint32_t count)
{
    return count > 0 &&
           block < STORAGE_BLOCK_COUNT &&
           count <= STORAGE_BLOCK_COUNT - block;
}

/* Open existing storage, or create a fresh erased device. */
static storage_status_t open_device(void)
{
    if (device != NULL) {
        return STORAGE_OK;
    }

    device = fopen(STORAGE_FILE, "r+b");

    if (device == NULL) {
        if (errno != ENOENT) {
            return STORAGE_ERROR;
        }

        device = fopen(STORAGE_FILE, "w+b");
        if (device == NULL) {
            return STORAGE_ERROR;
        }

        uint8_t erased[STORAGE_BLOCK_SIZE];
        memset(erased, 0xFF, sizeof(erased));

        for (uint32_t i = 0; i < STORAGE_BLOCK_COUNT; i++) {
            if (fwrite(erased, 1, sizeof(erased), device) != sizeof(erased)) {
                fclose(device);
                device = NULL;
                return STORAGE_ERROR;
            }
        }

        if (fflush(device) != 0) {
            fclose(device);
            device = NULL;
            return STORAGE_ERROR;
        }
    }

    /* Refuse an existing image with an unexpected size. */
    if (fseek(device, 0, SEEK_END) != 0 ||
        ftell(device) != (long)(STORAGE_BLOCK_SIZE * STORAGE_BLOCK_COUNT)) {
        fclose(device);
        device = NULL;
        return STORAGE_ERROR;
    }

    return STORAGE_OK;
}

storage_status_t storage_read(uint32_t block, void *buffer, uint32_t count)
{
    if (buffer == NULL || count == 0) {
        return STORAGE_INVALID_ARGUMENT;
    }
    if (!valid_range(block, count)) {
        return STORAGE_OUT_OF_RANGE;
    }
    if (open_device() != STORAGE_OK) {
        return STORAGE_ERROR;
    }

    size_t bytes = (size_t)count * STORAGE_BLOCK_SIZE;
    long offset = (long)block * STORAGE_BLOCK_SIZE;

    if (fseek(device, offset, SEEK_SET) != 0 ||
        fread(buffer, 1, bytes, device) != bytes) {
        return STORAGE_ERROR;
    }

    return STORAGE_OK;
}

storage_status_t storage_write(uint32_t block, const void *buffer,
                               uint32_t count)
{
    if (buffer == NULL || count == 0) {
        return STORAGE_INVALID_ARGUMENT;
    }
    if (!valid_range(block, count)) {
        return STORAGE_OUT_OF_RANGE;
    }
    if (open_device() != STORAGE_OK) {
        return STORAGE_ERROR;
    }

    size_t bytes = (size_t)count * STORAGE_BLOCK_SIZE;
    long offset = (long)block * STORAGE_BLOCK_SIZE;

    if (fseek(device, offset, SEEK_SET) != 0 ||
        fwrite(buffer, 1, bytes, device) != bytes) {
        return STORAGE_ERROR;
    }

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

    uint8_t erased[STORAGE_BLOCK_SIZE];
    memset(erased, 0xFF, sizeof(erased));

    for (uint32_t i = 0; i < count; i++) {
        storage_status_t status = storage_write(block + i, erased, 1);
        if (status != STORAGE_OK) {
            return status;
        }
    }

    return STORAGE_OK;
}

storage_status_t storage_sync(void)
{
    if (open_device() != STORAGE_OK) {
        return STORAGE_ERROR;
    }

    /* Flush the C library's buffer to the operating system. */
    if (fflush(device) != 0) {
        return STORAGE_ERROR;
    }

    /* Ask the OS to flush the file's pending changes. */
    if (fsync(fileno(device)) != 0) {
        return STORAGE_ERROR;
    }

    return STORAGE_OK;
}