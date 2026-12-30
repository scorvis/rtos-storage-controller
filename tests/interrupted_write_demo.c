#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "storage_backend.h"

static int write_pattern(uint32_t block, uint8_t pattern)
{
    uint8_t data[STORAGE_BLOCK_SIZE];
    memset(data, pattern, sizeof(data));

    if (storage_write(block, data, 1) != STORAGE_OK ||
        storage_sync() != STORAGE_OK) {
        return 1;
    }

    return 0;
}

int main(int argc, char **argv)
{
    uint8_t data[STORAGE_BLOCK_SIZE];

    if (argc != 2) {
        puts("Usage: interrupted_write_demo init|interrupt|inspect");
        return 1;
    }

    if (strcmp(argv[1], "init") == 0) {
        /* Both blocks start with the old version. */
        if (write_pattern(20, 0x11) || write_pattern(21, 0x11)) {
            puts("Initialization failed");
            return 1;
        }
        puts("Initialized blocks 20 and 21 to 0x11.");

    } else if (strcmp(argv[1], "interrupt") == 0) {
        /* Simulate stopping after updating only the first block. */
        if (write_pattern(20, 0x22)) {
            puts("Update failed");
            return 1;
        }
        puts("Updated block 20; stopping before block 21.");

    } else if (strcmp(argv[1], "inspect") == 0) {
        for (uint32_t block = 20; block <= 21; block++) {
            if (storage_read(block, data, 1) != STORAGE_OK) {
                puts("Read failed");
                return 1;
            }
            printf("Block %u: first byte = 0x%02x\n",
                   (unsigned int)block, data[0]);
        }
    } else {
        puts("Use init, interrupt, or inspect.");
        return 1;
    }

    return 0;
}