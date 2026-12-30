#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "storage_backend.h"

int main(int argc, char **argv)
{
    uint8_t block[STORAGE_BLOCK_SIZE] = {0};

    if (argc != 2) {
        printf("Usage: %s write|read\n", argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "write") == 0) {
        const char message[] = "Hello from persistent storage";
        memcpy(block, message, sizeof(message));

        if (storage_write(10, block, 1) != STORAGE_OK ||
            storage_sync() != STORAGE_OK) {
            puts("Write failed");
            return 1;
        }

        puts("Wrote block 10 and synced it.");
    } else if (strcmp(argv[1], "read") == 0) {
        if (storage_read(10, block, 1) != STORAGE_OK) {
            puts("Read failed");
            return 1;
        }

        block[STORAGE_BLOCK_SIZE - 1] = '\0';
        printf("Block 10: %s\n", (char *)block);
    } else {
        puts("Use write or read.");
        return 1;
    }

    return 0;
}
