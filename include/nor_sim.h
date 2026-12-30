#ifndef NOR_SIM_H
#define NOR_SIM_H

#include <stdint.h>

#define NOR_BLOCK_SIZE  512u
#define NOR_BLOCK_COUNT 64u
#define NOR_PAGE_SIZE   256u
#define NOR_SECTOR_SIZE 4096u

typedef enum {
    NOR_OK = 0,
    NOR_INVALID_ARGUMENT,
    NOR_OUT_OF_RANGE,
    NOR_NEEDS_ERASE,
    NOR_INTERRUPTED
} nor_status_t;

void nor_sim_init(void);

/*
 * Interrupt after this many bytes have been erased/programmed.
 * Reads do not consume the budget.
 */
void nor_sim_interrupt_after(uint32_t bytes);

/* Disable fault injection without changing flash contents. */
void nor_sim_clear_interrupt(void);

nor_status_t nor_read(uint32_t block, void *buffer, uint32_t count);
nor_status_t nor_write(uint32_t block, const void *buffer, uint32_t count);
nor_status_t nor_erase(uint32_t block, uint32_t count);

#endif