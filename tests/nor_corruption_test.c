#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nor_recovery.h"
#include "nor_sim.h"

#define SECTOR_A 0u
#define SECTOR_B 8u

#define CHECK(condition, message)          \
    do {                                   \
        if (!(condition)) {                \
            printf("FAIL: %s\n", message); \
            return 1;                      \
        }                                  \
    } while (0)

/*
 * Clear one bit in the first byte. This models corruption using an
 * allowed NOR 1-to-0 transition without erasing the sector.
 */
static int corrupt_block(uint32_t block_number)
{
    uint8_t block[NOR_BLOCK_SIZE];

    if (nor_read(block_number, block, 1) != NOR_OK || block[0] == 0) {
        return -1;
    }

    /* Clear the lowest set bit. */
    block[0] &= (uint8_t)(block[0] - 1u);

    return nor_write(block_number, block, 1) == NOR_OK ? 0 : -1;
}

static int setup_two_versions(void)
{
    nor_sim_init();

    if (nor_recovery_format("Older") != 0 ||
        nor_recovery_stage("Newer") != 0 ||
        nor_recovery_commit() != 0) {
        return -1;
    }

    /* Older is in sector A; newer is in sector B. */
    return 0;
}

int main(void)
{
    char output[NOR_RECOVERY_PAYLOAD_SIZE];

    CHECK(setup_two_versions() == 0, "setup for marker corruption");
    CHECK(corrupt_block(SECTOR_B + 1) == 0, "corrupt newest marker");
    CHECK(nor_recovery_read(output, sizeof(output)) == 0 &&
          strcmp(output, "Older") == 0,
          "fallback after marker corruption");
    puts("PASS: damaged newest marker falls back to older version");

    CHECK(setup_two_versions() == 0, "setup for data corruption");
    CHECK(corrupt_block(SECTOR_B) == 0, "corrupt newest data");
    CHECK(nor_recovery_read(output, sizeof(output)) == 0 &&
          strcmp(output, "Older") == 0,
          "fallback after data corruption");
    puts("PASS: damaged newest data falls back to older version");

    CHECK(corrupt_block(SECTOR_A) == 0, "corrupt older data");
    CHECK(nor_recovery_read(output, sizeof(output)) != 0,
          "read accepted when both records are invalid");
    puts("PASS: recovery fails when both records are invalid");

    CHECK(setup_two_versions() == 0, "setup for stale commit");
    CHECK(nor_recovery_commit() != 0, "stale commit accepted");
    CHECK(nor_recovery_read(output, sizeof(output)) == 0 &&
          strcmp(output, "Newer") == 0,
          "stale commit changed active value");
    puts("PASS: stale commit rejected");

    puts("All NOR corruption checks passed.");
    return 0;
}