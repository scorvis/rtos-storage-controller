#ifndef NOR_RECOVERY_H
#define NOR_RECOVERY_H

#include <stddef.h>

#define NOR_RECOVERY_PAYLOAD_SIZE 128u

/*
 * These functions are synchronous and must be serialized by the caller.
 * Formatting erases both reserved sectors.
 */
int nor_recovery_format(const char *initial);
int nor_recovery_stage(const char *value);
int nor_recovery_commit(void);
int nor_recovery_read(char *output, size_t output_size);

#endif