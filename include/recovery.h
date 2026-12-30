#ifndef RECOVERY_H
#define RECOVERY_H

#include <stddef.h>

#define RECOVERY_DATA_SIZE 128

typedef enum {
    RECOVERY_OK = 0,
    RECOVERY_INVALID_ARGUMENT,
    RECOVERY_IO_ERROR,
    RECOVERY_NO_VALID_COMMIT,
    RECOVERY_INVALID_STAGE,
    RECOVERY_SEQUENCE_EXHAUSTED
} recovery_status_t;

/*
 * Format the reserved blocks and write the initial value.
 * This deliberately discards any existing recovery data.
 */
recovery_status_t recovery_format(const char *initial);

/* Write and sync a new value to the inactive slot. */
recovery_status_t recovery_stage(const char *value);

/* Validate the staged value and make it active. */
recovery_status_t recovery_commit(void);

/* Read the most recent valid committed value. */
recovery_status_t recovery_read(char *output, size_t output_size);

#endif