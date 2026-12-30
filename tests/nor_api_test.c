#include <stdio.h>
#include <string.h>
#include "nor_recovery.h"
#include "nor_sim.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main(void)
{
    char output[NOR_RECOVERY_PAYLOAD_SIZE];
    char long_value[NOR_RECOVERY_PAYLOAD_SIZE + 1];
    char small[4] = {'x', 'x', 'x', 'x'};
    memset(long_value, 'a', sizeof(long_value) - 1);
    long_value[sizeof(long_value) - 1] = '\0';
    nor_sim_init();
    CHECK(nor_recovery_read(output, sizeof(output)) != 0);
    CHECK(nor_recovery_format(NULL) != 0);
    CHECK(nor_recovery_format("initial") == 0);
    CHECK(nor_recovery_read(NULL, sizeof(output)) != 0);
    CHECK(nor_recovery_read(small, sizeof(small)) != 0);
    CHECK(small[0] == 'x');
    CHECK(nor_recovery_stage(NULL) != 0);
    CHECK(nor_recovery_stage(long_value) != 0);
    CHECK(nor_recovery_read(output, sizeof(output)) == 0);
    CHECK(strcmp(output, "initial") == 0);
    CHECK(nor_recovery_stage("updated") == 0);
    CHECK(nor_recovery_commit() == 0);
    CHECK(nor_recovery_commit() != 0);
    CHECK(nor_recovery_read(output, sizeof(output)) == 0);
    CHECK(strcmp(output, "updated") == 0);
    puts("PASS: NOR recovery API boundaries");
    return 0;
}
