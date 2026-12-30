#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nor_sim.h"

#define CHECK(condition, message)          \
    do {                                   \
        if (!(condition)) {                \
            printf("FAIL: %s\n", message); \
            return 1;                      \
        }                                  \
    } while (0)

int main(void)
{
    uint8_t data[NOR_BLOCK_SIZE];
    uint8_t read_back[NOR_BLOCK_SIZE];

    nor_sim_init();

    CHECK(nor_read(0, read_back, 1) == NOR_OK, "initial read");
    for (size_t i = 0; i < sizeof(read_back); i++) {
        CHECK(read_back[i] == 0xFF, "initial erased state");
    }

    /* Program bits from 1 to 0. */
    memset(data, 0xA5, sizeof(data));
    CHECK(nor_write(0, data, 1) == NOR_OK, "first write");
    CHECK(nor_read(0, read_back, 1) == NOR_OK, "read after write");
    CHECK(memcmp(data, read_back, sizeof(data)) == 0, "data mismatch");

    /* Programming more 1 bits to 0 is allowed. */
    memset(data, 0x05, sizeof(data));
    CHECK(nor_write(0, data, 1) == NOR_OK, "additional programming");

    /* Returning bits to 1 without an erase must fail. */
    memset(data, 0xFF, sizeof(data));
    CHECK(nor_write(0, data, 1) == NOR_NEEDS_ERASE,
          "write requiring erase was accepted");

    CHECK(nor_read(0, read_back, 1) == NOR_OK, "read after rejection");
    CHECK(read_back[0] == 0x05, "rejected write changed data");

    /* One 512-byte block is smaller than the erase sector. */
    CHECK(nor_erase(0, 1) == NOR_INVALID_ARGUMENT,
          "partial-sector erase was accepted");

    /* Eight 512-byte blocks make one 4 KB sector. */
    CHECK(nor_erase(0, 8) == NOR_OK, "sector erase");
    CHECK(nor_read(0, read_back, 1) == NOR_OK, "read after erase");

    for (size_t i = 0; i < sizeof(read_back); i++) {
        CHECK(read_back[i] == 0xFF, "sector was not erased");
    }

    CHECK(nor_write(63, data, 2) == NOR_OUT_OF_RANGE,
          "out-of-range write was accepted");

    puts("PASS: NOR flash simulator checks");
    return 0;
}