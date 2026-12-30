#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nor_recovery.h"
#include "nor_sim.h"

#define TOTAL_STEPS (NOR_SECTOR_SIZE + 2u * NOR_BLOCK_SIZE)

static int setup_fresh_inactive_sector(void)
{
    nor_sim_init();

    return nor_recovery_format("Old version");
}

static int setup_used_inactive_sector(void)
{
    nor_sim_init();

    if (nor_recovery_format("Earlier version") != 0 ||
        nor_recovery_stage("Old version") != 0 ||
        nor_recovery_commit() != 0) {
        return -1;
    }

    /*
     * Slot B contains "Old version".
     * Slot A still contains the earlier committed version and must
     * be erased before it can be used for the next update.
     */
    return 0;
}

static int check_interruption(const char *scenario, uint32_t cut,
                              int use_old_sector)
{
    char output[NOR_RECOVERY_PAYLOAD_SIZE];

    int setup_result = use_old_sector
        ? setup_used_inactive_sector()
        : setup_fresh_inactive_sector();

    if (setup_result != 0) {
        printf("FAIL: %s setup at cut %u\n",
               scenario, (unsigned int)cut);
        return -1;
    }

    nor_sim_interrupt_after(cut);

    int stage_result = nor_recovery_stage("New version");
    int commit_result = -1;

    if (stage_result == 0) {
        commit_result = nor_recovery_commit();
    }

    /*
     * Simulate restarting the controller while retaining flash contents.
     */
    nor_sim_clear_interrupt();

    if (nor_recovery_read(output, sizeof(output)) != 0) {
        printf("FAIL: %s could not recover at cut %u\n",
               scenario, (unsigned int)cut);
        return -1;
    }

    if (strcmp(output, "Old version") != 0 &&
        strcmp(output, "New version") != 0) {
        printf("FAIL: %s recovered '%s' at cut %u\n",
               scenario, output, (unsigned int)cut);
        return -1;
    }

    if (commit_result == 0 && strcmp(output, "New version") != 0) {
        printf("FAIL: %s reported successful commit but recovered '%s' "
               "at cut %u\n",
               scenario, output, (unsigned int)cut);
        return -1;
    }

    return 0;
}

static int run_scenario(const char *name, int use_old_sector)
{
    for (uint32_t cut = 0; cut <= TOTAL_STEPS; cut++) {
        if (check_interruption(name, cut, use_old_sector) != 0) {
            return -1;
        }
    }

    printf("PASS: %s at all %u interruption points\n",
           name, (unsigned int)(TOTAL_STEPS + 1));
    return 0;
}

int main(void)
{
    if (run_scenario("fresh inactive sector", 0) != 0 ||
        run_scenario("previously used inactive sector", 1) != 0) {
        return 1;
    }

    puts("All NOR recovery fault scenarios passed.");
    return 0;
}