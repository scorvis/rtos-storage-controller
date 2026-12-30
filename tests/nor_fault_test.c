#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nor_recovery.h"
#include "nor_sim.h"

int main(void)
{
    const uint32_t total_steps =
        NOR_SECTOR_SIZE + 2u * NOR_BLOCK_SIZE;

    for (uint32_t cut = 0; cut <= total_steps; cut++) {
        char output[NOR_RECOVERY_PAYLOAD_SIZE];

        nor_sim_init();

        if (nor_recovery_format("Old version") != 0) {
            printf("FAIL: setup at cut %u\n", (unsigned int)cut);
            return 1;
        }

        nor_sim_interrupt_after(cut);

        if (nor_recovery_stage("New version") == 0) {
            (void)nor_recovery_commit();
        }

        /* Retain simulated flash contents, as after a restart. */
        nor_sim_clear_interrupt();

        if (nor_recovery_read(output) != 0) {
            printf("FAIL: recovery at cut %u\n", (unsigned int)cut);
            return 1;
        }

        if (strcmp(output, "Old version") != 0 &&
            strcmp(output, "New version") != 0) {
            printf("FAIL: unexpected value at cut %u: %s\n",
                   (unsigned int)cut, output);
            return 1;
        }
    }

    printf("PASS: reusable module recovered at all %u interruption points\n",
           (unsigned int)(total_steps + 1));
    return 0;
}