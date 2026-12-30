#ifndef STORAGE_BACKEND_H
#define STORAGE_BACKEND_H

#include <stdint.h>

#define STORAGE_BLOCK_SIZE  512u
#ifndef STORAGE_BLOCK_COUNT
#define STORAGE_BLOCK_COUNT 256u
#endif

typedef enum {
    STORAGE_OK = 0,
    STORAGE_ERROR,
    STORAGE_INVALID_ARGUMENT,
    STORAGE_OUT_OF_RANGE
} storage_status_t;

storage_status_t storage_read(uint32_t block, void *buffer, uint32_t count);
storage_status_t storage_write(uint32_t block, const void *buffer, uint32_t count);
storage_status_t storage_erase(uint32_t block, uint32_t count);
storage_status_t storage_sync(void);

#endif