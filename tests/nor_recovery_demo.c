#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nor_sim.h"

#define SECTOR_A 0u
#define SECTOR_B 8u
#define SECTOR_BLOCKS 8u

#define DATA_MAGIC   0x44415441u
#define COMMIT_MAGIC 0x434F4D54u
#define PAYLOAD_SIZE 128u

struct version {
    uint32_t sector;
    uint32_t generation;
};

static uint32_t crc32(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFu;

    for (size_t i = 0; i < length; i++) {
        crc ^= data[i];

        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^
                  ((crc & 1u) ? 0xEDB88320u : 0u);
        }
    }

    return ~crc;
}

static void put_u32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
    dst[2] = (uint8_t)(value >> 16);
    dst[3] = (uint8_t)(value >> 24);
}

static uint32_t get_u32(const uint8_t *src)
{
    return (uint32_t)src[0] |
           ((uint32_t)src[1] << 8) |
           ((uint32_t)src[2] << 16) |
           ((uint32_t)src[3] << 24);
}

/*
 * Data block:
 *   0–3: magic
 *   4–7: generation
 *   8–135: payload
 *   136–139: CRC over bytes 0–135
 */
static int write_data(uint32_t sector, uint32_t generation,
                      const char *text)
{
    uint8_t block[NOR_BLOCK_SIZE];
    size_t length = strlen(text);

    if (length >= PAYLOAD_SIZE) {
        return -1;
    }

    memset(block, 0xFF, sizeof(block));

    put_u32(&block[0], DATA_MAGIC);
    put_u32(&block[4], generation);

    /* Zero-fill the payload so it always has a terminating null. */
    memset(&block[8], 0, PAYLOAD_SIZE);
    memcpy(&block[8], text, length);

    put_u32(&block[8 + PAYLOAD_SIZE],
            crc32(block, 8 + PAYLOAD_SIZE));

    return nor_write(sector, block, 1) == NOR_OK ? 0 : -1;
}

static int read_data(uint32_t sector, uint32_t generation, char *output)
{
    uint8_t block[NOR_BLOCK_SIZE];

    if (nor_read(sector, block, 1) != NOR_OK) {
        return -1;
    }

    if (get_u32(&block[0]) != DATA_MAGIC ||
        get_u32(&block[4]) != generation ||
        get_u32(&block[8 + PAYLOAD_SIZE]) !=
            crc32(block, 8 + PAYLOAD_SIZE) ||
        memchr(&block[8], '\0', PAYLOAD_SIZE) == NULL) {
        return -1;
    }

    memcpy(output, &block[8], PAYLOAD_SIZE);
    return 0;
}

/*
 * Commit block:
 *   0–3: magic
 *   4–7: generation
 *   8–11: CRC over bytes 0–7
 */
static int write_commit(uint32_t sector, uint32_t generation)
{
    uint8_t block[NOR_BLOCK_SIZE];

    memset(block, 0xFF, sizeof(block));

    put_u32(&block[0], COMMIT_MAGIC);
    put_u32(&block[4], generation);
    put_u32(&block[8], crc32(block, 8));

    return nor_write(sector + 1, block, 1) == NOR_OK ? 0 : -1;
}

static int read_version(uint32_t sector, struct version *version)
{
    uint8_t block[NOR_BLOCK_SIZE];
    char data[PAYLOAD_SIZE];

    if (nor_read(sector + 1, block, 1) != NOR_OK ||
        get_u32(&block[0]) != COMMIT_MAGIC ||
        get_u32(&block[8]) != crc32(block, 8)) {
        return -1;
    }

    uint32_t generation = get_u32(&block[4]);

    if (read_data(sector, generation, data) != 0) {
        return -1;
    }

    version->sector = sector;
    version->generation = generation;
    return 0;
}

static int recover(struct version *current)
{
    struct version a, b;

    int valid_a = read_version(SECTOR_A, &a) == 0;
    int valid_b = read_version(SECTOR_B, &b) == 0;

    if (!valid_a && !valid_b) {
        return -1;
    }

    if (valid_a && (!valid_b || a.generation >= b.generation)) {
        *current = a;
    } else {
        *current = b;
    }

    return 0;
}

static int format_storage(const char *initial)
{
    if (nor_erase(SECTOR_A, SECTOR_BLOCKS) != NOR_OK ||
        nor_erase(SECTOR_B, SECTOR_BLOCKS) != NOR_OK ||
        write_data(SECTOR_A, 0, initial) != 0 ||
        write_commit(SECTOR_A, 0) != 0) {
        return -1;
    }

    return 0;
}

/* Stage writes data to the inactive sector, without committing it. */
static int stage(const char *text)
{
    struct version current;

    if (recover(&current) != 0 || current.generation == UINT32_MAX) {
        return -1;
    }

    uint32_t target = current.sector == SECTOR_A ? SECTOR_B : SECTOR_A;

    if (nor_erase(target, SECTOR_BLOCKS) != NOR_OK ||
        write_data(target, current.generation + 1, text) != 0) {
        return -1;
    }

    return 0;
}

static int commit(void)
{
    struct version current;
    char staged[PAYLOAD_SIZE];

    if (recover(&current) != 0 || current.generation == UINT32_MAX) {
        return -1;
    }

    uint32_t target = current.sector == SECTOR_A ? SECTOR_B : SECTOR_A;
    uint32_t next = current.generation + 1;

    if (read_data(target, next, staged) != 0) {
        return -1;
    }

    return write_commit(target, next);
}

static int read_current(char *output)
{
    struct version current;

    if (recover(&current) != 0) {
        return -1;
    }

    return read_data(current.sector, current.generation, output);
}

#define CHECK(condition, message)          \
    do {                                   \
        if (!(condition)) {                \
            printf("FAIL: %s\n", message); \
            return 1;                      \
        }                                  \
    } while (0)

int main(void)
{
    char output[PAYLOAD_SIZE];

    nor_sim_init();

    CHECK(format_storage("Initial") == 0, "format");
    CHECK(read_current(output) == 0 &&
          strcmp(output, "Initial") == 0, "initial read");

    /* Simulate stopping after data is staged, before commit. */
    CHECK(stage("Version one") == 0, "stage version one");
    CHECK(read_current(output) == 0 &&
          strcmp(output, "Initial") == 0, "uncommitted recovery");
    puts("PASS: staged update leaves old version active");

    CHECK(commit() == 0, "commit version one");
    CHECK(read_current(output) == 0 &&
          strcmp(output, "Version one") == 0, "read version one");
    puts("PASS: committed version one");

    /* Alternate back to the other erase sector. */
    CHECK(stage("Version two") == 0, "stage version two");
    CHECK(commit() == 0, "commit version two");
    CHECK(read_current(output) == 0 &&
          strcmp(output, "Version two") == 0, "read version two");
    puts("PASS: alternate-sector update");

    CHECK(commit() != 0, "stale commit was accepted");
    puts("PASS: stale commit rejected");

    puts("All NOR recovery checks passed.");
    return 0;
}