#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "storage_backend.h"

#define SLOT_A    30u
#define SLOT_B    31u
#define MARKER_A  32u
#define MARKER_B  33u

#define RECORD_MAGIC 0x52454344u
#define MARKER_MAGIC 0x4D41524Bu
#define DATA_SIZE    128u

struct marker {
    uint32_t sequence;
    uint8_t slot;
    uint32_t block;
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

static int write_synced(uint32_t block, const uint8_t *data)
{
    if (storage_write(block, data, 1) != STORAGE_OK ||
        storage_sync() != STORAGE_OK) {
        return -1;
    }

    return 0;
}

static uint32_t slot_block(uint8_t slot)
{
    return slot == 'A' ? SLOT_A : SLOT_B;
}

/*
 * Record layout:
 *   0–3:   magic
 *   4–7:   generation
 *   8–135: payload
 *   136–139: CRC of bytes 0–135
 */
static int write_record(uint8_t slot, uint32_t generation, const char *text)
{
    uint8_t block[STORAGE_BLOCK_SIZE] = {0};

    if (strlen(text) >= DATA_SIZE) {
        return -1;
    }

    put_u32(&block[0], RECORD_MAGIC);
    put_u32(&block[4], generation);
    memcpy(&block[8], text, strlen(text));

    put_u32(&block[8 + DATA_SIZE], crc32(block, 8 + DATA_SIZE));

    return write_synced(slot_block(slot), block);
}

static int read_record(uint8_t slot, uint32_t expected_generation,
                       char *output)
{
    uint8_t block[STORAGE_BLOCK_SIZE];

    if (storage_read(slot_block(slot), block, 1) != STORAGE_OK) {
        return -1;
    }

    if (get_u32(&block[0]) != RECORD_MAGIC ||
        get_u32(&block[4]) != expected_generation ||
        get_u32(&block[8 + DATA_SIZE]) != crc32(block, 8 + DATA_SIZE) ||
        memchr(&block[8], '\0', DATA_SIZE) == NULL) {
        return -1;
    }

    memcpy(output, &block[8], DATA_SIZE);
    return 0;
}

/*
 * Marker layout:
 *   0–3:  magic
 *   4–7:  sequence number
 *   8:    active slot
 *   9–12: CRC of bytes 0–8
 */
static int read_marker(uint32_t block_number, struct marker *marker)
{
    uint8_t block[STORAGE_BLOCK_SIZE];

    if (storage_read(block_number, block, 1) != STORAGE_OK) {
        return -1;
    }

    if (get_u32(&block[0]) != MARKER_MAGIC ||
        (block[8] != 'A' && block[8] != 'B') ||
        get_u32(&block[9]) != crc32(block, 9)) {
        return -1;
    }

    marker->sequence = get_u32(&block[4]);
    marker->slot = block[8];
    marker->block = block_number;
    return 0;
}

static int write_marker(uint32_t block_number, uint32_t sequence,
                        uint8_t slot)
{
    uint8_t block[STORAGE_BLOCK_SIZE] = {0};

    put_u32(&block[0], MARKER_MAGIC);
    put_u32(&block[4], sequence);
    block[8] = slot;
    put_u32(&block[9], crc32(block, 9));

    return write_synced(block_number, block);
}

/* Select the newest marker whose referenced record is also valid. */
static int recover(struct marker *current)
{
    struct marker a, b;
    char data[DATA_SIZE];

    int valid_a = read_marker(MARKER_A, &a) == 0 &&
                  read_record(a.slot, a.sequence, data) == 0;

    int valid_b = read_marker(MARKER_B, &b) == 0 &&
                  read_record(b.slot, b.sequence, data) == 0;

    if (!valid_a && !valid_b) {
        return -1;
    }

    if (valid_a && (!valid_b || a.sequence >= b.sequence)) {
        *current = a;
    } else {
        *current = b;
    }

    return 0;
}

int main(int argc, char **argv)
{
    struct marker current;
    char data[DATA_SIZE];

    if (argc < 2) {
        puts("Usage: commit_demo init|stage|commit|read|corrupt");
        return 1;
    }

    if (strcmp(argv[1], "init") == 0) {
        /*
         * Reset the demo's four reserved blocks.
         * This deliberately discards previous demo data.
         */
        if (storage_erase(SLOT_A, 4) != STORAGE_OK ||
            storage_sync() != STORAGE_OK ||
            write_record('A', 0, "Old version") != 0 ||
            write_marker(MARKER_A, 0, 'A') != 0) {
            puts("Initialization failed.");
            return 1;
        }

        puts("Initialized: slot A, generation 0.");
        return 0;
    }

    if (recover(&current) != 0) {
        puts("No valid committed record. Run init.");
        return 1;
    }

    uint8_t inactive = current.slot == 'A' ? 'B' : 'A';

    if (strcmp(argv[1], "read") == 0) {
        if (read_record(current.slot, current.sequence, data) != 0) {
            puts("Read failed.");
            return 1;
        }

        printf("Slot %c, generation %u: %s\n",
               current.slot, (unsigned int)current.sequence, data);
        return 0;
    }

    if (strcmp(argv[1], "corrupt-marker") == 0) {
    uint8_t block[STORAGE_BLOCK_SIZE];

    if (storage_read(current.block, block, 1) != STORAGE_OK) {
        puts("Marker read failed.");
        return 1;
    }

    /* Change the marker without updating its CRC. */
    block[0] ^= 1u;

    if (write_synced(current.block, block) != 0) {
        puts("Marker corruption failed.");
        return 1;
    }

    printf("Corrupted marker block %u.\n",
           (unsigned int)current.block);
    return 0;
}

    if (current.sequence == UINT32_MAX) {
        puts("Sequence limit reached.");
        return 1;
    }

    uint32_t next_sequence = current.sequence + 1;

    if (strcmp(argv[1], "stage") == 0) {
        const char *text = argc >= 3 ? argv[2] : "New version";

        if (write_record(inactive, next_sequence, text) != 0) {
            puts("Staging failed.");
            return 1;
        }

        printf("Staged generation %u in slot %c.\n",
               (unsigned int)next_sequence, inactive);

    } else if (strcmp(argv[1], "commit") == 0) {
        if (read_record(inactive, next_sequence, data) != 0) {
            puts("Commit refused: next staged record is missing or invalid.");
            return 1;
        }

        uint32_t target = current.block == MARKER_A ? MARKER_B : MARKER_A;

        if (write_marker(target, next_sequence, inactive) != 0) {
            puts("Marker write failed.");
            return 1;
        }

        printf("Committed slot %c, generation %u.\n",
               inactive, (unsigned int)next_sequence);

    } else if (strcmp(argv[1], "corrupt") == 0) {
        uint8_t block[STORAGE_BLOCK_SIZE];

        if (storage_read(slot_block(inactive), block, 1) != STORAGE_OK) {
            return 1;
        }

        block[8] ^= 1u;

        if (write_synced(slot_block(inactive), block) != 0) {
            return 1;
        }

        puts("Corrupted the inactive slot.");

    } else {
        puts("Use init, stage, commit, read, or corrupt.");
        return 1;
    }

    return 0;
}