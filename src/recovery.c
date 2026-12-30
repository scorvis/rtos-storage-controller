#include "recovery.h"
#include "storage_backend.h"

#include <stdint.h>
#include <string.h>

#define SLOT_A    30u
#define SLOT_B    31u
#define MARKER_A  32u
#define MARKER_B  33u

#define RECORD_MAGIC 0x52454344u
#define MARKER_MAGIC 0x4D41524Bu

_Static_assert(STORAGE_BLOCK_SIZE >= 8u + RECOVERY_DATA_SIZE + 4u,
               "Storage block is too small for a recovery record");
_Static_assert(STORAGE_BLOCK_COUNT > MARKER_B,
               "Storage backend needs blocks 0 through 33");

struct marker {
    uint32_t sequence;
    uint32_t block;
    uint8_t slot;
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

static uint32_t slot_block(uint8_t slot)
{
    return slot == 'A' ? SLOT_A : SLOT_B;
}

static int write_synced(uint32_t block_number, const uint8_t *data)
{
    return storage_write(block_number, data, 1) == STORAGE_OK &&
           storage_sync() == STORAGE_OK ? 0 : -1;
}

/*
 * Data block:
 *   0–3:     magic
 *   4–7:     generation
 *   8–135:   payload
 *   136–139: CRC over bytes 0–135
 */
static int write_record(uint8_t slot, uint32_t generation,
                        const char *value)
{
    uint8_t block[STORAGE_BLOCK_SIZE] = {0};
    size_t length = strlen(value);

    put_u32(&block[0], RECORD_MAGIC);
    put_u32(&block[4], generation);
    memcpy(&block[8], value, length);

    put_u32(&block[8 + RECOVERY_DATA_SIZE],
            crc32(block, 8 + RECOVERY_DATA_SIZE));

    return write_synced(slot_block(slot), block);
}

static int read_record(uint8_t slot, uint32_t generation, char *output)
{
    uint8_t block[STORAGE_BLOCK_SIZE];

    if (storage_read(slot_block(slot), block, 1) != STORAGE_OK) {
        return -1;
    }

    if (get_u32(&block[0]) != RECORD_MAGIC ||
        get_u32(&block[4]) != generation ||
        get_u32(&block[8 + RECOVERY_DATA_SIZE]) !=
            crc32(block, 8 + RECOVERY_DATA_SIZE) ||
        memchr(&block[8], '\0', RECOVERY_DATA_SIZE) == NULL) {
        return -1;
    }

    memcpy(output, &block[8], RECOVERY_DATA_SIZE);
    return 0;
}

/*
 * Marker block:
 *   0–3:  magic
 *   4–7:  sequence
 *   8:    active slot
 *   9–12: CRC over bytes 0–8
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

/* Select the newest marker that points to a matching valid record. */
static int recover(struct marker *current)
{
    struct marker a, b;
    char data[RECOVERY_DATA_SIZE];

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

recovery_status_t recovery_format(const char *initial)
{
    if (initial == NULL || strlen(initial) >= RECOVERY_DATA_SIZE) {
        return RECOVERY_INVALID_ARGUMENT;
    }

    if (storage_erase(SLOT_A, 4) != STORAGE_OK ||
        storage_sync() != STORAGE_OK ||
        write_record('A', 0, initial) != 0 ||
        write_marker(MARKER_A, 0, 'A') != 0) {
        return RECOVERY_IO_ERROR;
    }

    return RECOVERY_OK;
}

recovery_status_t recovery_stage(const char *value)
{
    struct marker current;

    if (value == NULL || strlen(value) >= RECOVERY_DATA_SIZE) {
        return RECOVERY_INVALID_ARGUMENT;
    }

    if (recover(&current) != 0) {
        return RECOVERY_NO_VALID_COMMIT;
    }

    if (current.sequence == UINT32_MAX) {
        return RECOVERY_SEQUENCE_EXHAUSTED;
    }

    uint8_t inactive = current.slot == 'A' ? 'B' : 'A';

    if (write_record(inactive, current.sequence + 1, value) != 0) {
        return RECOVERY_IO_ERROR;
    }

    return RECOVERY_OK;
}

recovery_status_t recovery_commit(void)
{
    struct marker current;
    char staged[RECOVERY_DATA_SIZE];

    if (recover(&current) != 0) {
        return RECOVERY_NO_VALID_COMMIT;
    }

    if (current.sequence == UINT32_MAX) {
        return RECOVERY_SEQUENCE_EXHAUSTED;
    }

    uint8_t inactive = current.slot == 'A' ? 'B' : 'A';
    uint32_t next_sequence = current.sequence + 1;

    if (read_record(inactive, next_sequence, staged) != 0) {
        return RECOVERY_INVALID_STAGE;
    }

    uint32_t target = current.block == MARKER_A ? MARKER_B : MARKER_A;

    if (write_marker(target, next_sequence, inactive) != 0) {
        return RECOVERY_IO_ERROR;
    }

    return RECOVERY_OK;
}

recovery_status_t recovery_read(char *output, size_t output_size)
{
    struct marker current;
    char data[RECOVERY_DATA_SIZE];

    if (output == NULL || output_size == 0) {
        return RECOVERY_INVALID_ARGUMENT;
    }

    if (recover(&current) != 0) {
        return RECOVERY_NO_VALID_COMMIT;
    }

    if (read_record(current.slot, current.sequence, data) != 0) {
        return RECOVERY_IO_ERROR;
    }

    size_t length = strlen(data);
    if (length + 1 > output_size) {
        return RECOVERY_INVALID_ARGUMENT;
    }

    memcpy(output, data, length + 1);
    return RECOVERY_OK;
}