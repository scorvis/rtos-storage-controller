#include <stdio.h>
#include <string.h>

#include "recovery.h"

int main(int argc, char **argv)
{
    recovery_status_t status;
    char value[RECOVERY_DATA_SIZE];

    if (argc < 2) {
        puts("Usage: recovery_client init|stage|commit|read [value]");
        return 1;
    }

    if (strcmp(argv[1], "init") == 0) {
        status = recovery_format(argc >= 3 ? argv[2] : "Initial value");

    } else if (strcmp(argv[1], "stage") == 0 && argc >= 3) {
        status = recovery_stage(argv[2]);

    } else if (strcmp(argv[1], "commit") == 0) {
        status = recovery_commit();

    } else if (strcmp(argv[1], "read") == 0) {
        status = recovery_read(value, sizeof(value));
        if (status == RECOVERY_OK) {
            printf("Committed value: %s\n", value);
        }

    } else {
        puts("Usage: recovery_client init|stage|commit|read [value]");
        return 1;
    }

    if (status != RECOVERY_OK) {
        printf("Operation failed: status %d\n", (int)status);
        return 1;
    }

    return 0;
}