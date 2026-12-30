#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "storage_backend.h"

#define CHECK(condition, message)             \
    do {                                      \
        if (!(condition)) {                   \
            printf("FAIL: %s\n", message);    \
            return 1;                         \
        }                                     \
    } while (0)

int main(void)
{
    uint8_t a[STORAGE_BLOCK_SIZE];
    uint8_t b[STORAGE_BLOCK_SIZE];
    uint8_t read_back[STORAGE_BLOCK_SIZE];

    /* A block write and read must preserve all bytes. */
    memset(a, 0xA5, sizeof(a));
    CHECK(storage_write(10, a, 1) == STORAGE_OK, "write block");
    CHECK(storage_read(10, read_back, 1) == STORAGE_OK, "read block");
    CHECK(memcmp(a, read_back, sizeof(a)) == 0, "read-back mismatch");

    /* Writing block 11 must not alter block 10. */
    memset(b, 0x3C, sizeof(b));
    CHECK(storage_write(11, b, 1) == STORAGE_OK, "write neighbour");
    CHECK(storage_read(10, read_back, 1) == STORAGE_OK, "reread block 10");
    CHECK(memcmp(a, read_back, sizeof(a)) == 0, "neighbour was changed");

    /* Erasing block 10 sets every byte to 0xFF. */
    CHECK(storage_erase(10, 1) == STORAGE_OK, "erase block");
    CHECK(storage_read(10, read_back, 1) == STORAGE_OK, "read erased block");
    for (size_t i = 0; i < sizeof(read_back); i++) {
        CHECK(read_back[i] == 0xFF, "erased byte is not 0xFF");
    }

    /* Last valid block works; crossing the end is rejected. */
    CHECK(storage_write(255, b, 1) == STORAGE_OK, "last block should work");
    CHECK(storage_write(255, b, 2) == STORAGE_OUT_OF_RANGE,
          "write crossing device end was accepted");
    CHECK(storage_read(256, read_back, 1) == STORAGE_OUT_OF_RANGE,
          "read beyond device was accepted");

    /* Invalid arguments are rejected. */
    CHECK(storage_read(0, NULL, 1) == STORAGE_INVALID_ARGUMENT,
          "NULL read buffer was accepted");
    CHECK(storage_write(0, a, 0) == STORAGE_INVALID_ARGUMENT,
          "zero-length write was accepted");
    CHECK(storage_erase(0, 0) == STORAGE_INVALID_ARGUMENT,
          "zero-length erase was accepted");

    CHECK(storage_sync() == STORAGE_OK, "sync");
    puts("PASS: all storage tests");
    return 0;
}