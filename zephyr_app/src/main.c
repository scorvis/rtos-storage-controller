#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "nor_recovery.h"
#include "nor_sim.h"

#define QUEUE_DEPTH        8
#define UPDATES_PER_CLIENT 20

enum request_type {
    REQUEST_UPDATE,
    REQUEST_READ,
    REQUEST_INTERRUPTED_UPDATE
};

struct request {
    enum request_type type;
    const char *new_value;
    char *read_buffer;
    size_t read_buffer_size;
    uint32_t interrupt_after;

    int result;

    uint32_t submitted_cycles;
    uint32_t started_cycles;
    uint32_t completed_cycles;

    struct k_sem done;
};

struct metrics {
    uint32_t count;
    uint64_t total_wait_us;
    uint64_t total_service_us;
    uint32_t min_wait_us;
    uint32_t max_wait_us;
    uint32_t min_service_us;
    uint32_t max_service_us;
};

struct client_context {
    const char *name;
    const char *value;
    unsigned int successful;
    unsigned int failed;
};

K_MSGQ_DEFINE(request_queue, sizeof(struct request *), QUEUE_DEPTH,
              sizeof(void *));

K_SEM_DEFINE(clients_finished, 0, 2);

static struct metrics update_metrics = {
    .min_wait_us = UINT32_MAX,
    .min_service_us = UINT32_MAX
};

static uint32_t cycles_to_us(uint32_t cycles)
{
    return (uint32_t)k_cyc_to_us_floor64(cycles);
}

static void record_update_metrics(const struct request *req)
{
    /*
     * Unsigned subtraction handles one counter wrap, provided the
     * measured interval is shorter than one full counter period.
     */
    uint32_t wait_us =
        cycles_to_us(req->started_cycles - req->submitted_cycles);

    uint32_t service_us =
        cycles_to_us(req->completed_cycles - req->started_cycles);

    update_metrics.count++;
    update_metrics.total_wait_us += wait_us;
    update_metrics.total_service_us += service_us;

    if (wait_us < update_metrics.min_wait_us) {
        update_metrics.min_wait_us = wait_us;
    }
    if (wait_us > update_metrics.max_wait_us) {
        update_metrics.max_wait_us = wait_us;
    }
    if (service_us < update_metrics.min_service_us) {
        update_metrics.min_service_us = service_us;
    }
    if (service_us > update_metrics.max_service_us) {
        update_metrics.max_service_us = service_us;
    }
}

static int perform_update(const char *value)
{
    if (nor_recovery_stage(value) != 0) {
        return -1;
    }

    return nor_recovery_commit();
}

static void storage_worker(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg1);
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);

    while (1) {
        struct request *req;

        k_msgq_get(&request_queue, &req, K_FOREVER);
        req->started_cycles = k_cycle_get_32();

        switch (req->type) {
        case REQUEST_UPDATE:
            req->result = perform_update(req->new_value);
            break;

        case REQUEST_READ:
            req->result = nor_recovery_read(req->read_buffer, req->read_buffer_size);
            break;

        case REQUEST_INTERRUPTED_UPDATE:
            nor_sim_interrupt_after(req->interrupt_after);
            req->result = perform_update(req->new_value);
            nor_sim_clear_interrupt();
            break;

        default:
            req->result = -1;
            break;
        }

        req->completed_cycles = k_cycle_get_32();

        if (req->type == REQUEST_UPDATE && req->result == 0) {
            record_update_metrics(req);
        }

        k_sem_give(&req->done);
    }
}

K_THREAD_DEFINE(worker_id, 4096, storage_worker,
                NULL, NULL, NULL, 5, 0, 0);

static int submit(struct request *req)
{
    struct request *pointer = req;

    k_sem_init(&req->done, 0, 1);
    req->submitted_cycles = k_cycle_get_32();

    int rc = k_msgq_put(&request_queue, &pointer, K_MSEC(100));
    if (rc != 0) {
        return rc;
    }

    k_sem_take(&req->done, K_FOREVER);
    return 0;
}

static int run_interruption_check(void)
{
    char output[NOR_RECOVERY_PAYLOAD_SIZE];

    struct request interrupted = {
        .type = REQUEST_INTERRUPTED_UPDATE,
        .new_value = "Interrupted update",
        .interrupt_after = NOR_SECTOR_SIZE + NOR_BLOCK_SIZE
    };

    if (submit(&interrupted) != 0 || interrupted.result == 0) {
        return -1;
    }

    struct request read = {
        .type = REQUEST_READ,
        .read_buffer = output,
        .read_buffer_size = sizeof(output)
    };

    if (submit(&read) != 0 || read.result != 0 ||
        strcmp(output, "Initial value") != 0) {
        return -1;
    }

    return 0;
}

static void client_thread(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);

    struct client_context *client = arg1;

    for (unsigned int i = 0; i < UPDATES_PER_CLIENT; i++) {
        struct request update = {
            .type = REQUEST_UPDATE,
            .new_value = client->value
        };

        if (submit(&update) == 0 && update.result == 0) {
            client->successful++;
        } else {
            client->failed++;
        }
    }

    k_sem_give(&clients_finished);
}

static struct client_context client_a = {
    .name = "A",
    .value = "Update from A"
};

static struct client_context client_b = {
    .name = "B",
    .value = "Update from B"
};

K_THREAD_STACK_DEFINE(client_a_stack, 2048);
K_THREAD_STACK_DEFINE(client_b_stack, 2048);

static struct k_thread client_a_thread;
static struct k_thread client_b_thread;

int main(void)
{
    nor_sim_init();

    if (nor_recovery_format("Initial value") != 0 ||
        run_interruption_check() != 0) {
        printk("FAIL: initialization or recovery check\n");
        return 1;
    }

    printk("PASS: interrupted update recovered old value\n");

    uint32_t workload_start = k_cycle_get_32();

    k_thread_create(&client_a_thread, client_a_stack,
                    K_THREAD_STACK_SIZEOF(client_a_stack),
                    client_thread, &client_a, NULL, NULL,
                    6, 0, K_NO_WAIT);

    k_thread_create(&client_b_thread, client_b_stack,
                    K_THREAD_STACK_SIZEOF(client_b_stack),
                    client_thread, &client_b, NULL, NULL,
                    6, 0, K_NO_WAIT);

    k_sem_take(&clients_finished, K_FOREVER);
    k_sem_take(&clients_finished, K_FOREVER);

    uint32_t workload_us = cycles_to_us(k_cycle_get_32() - workload_start);

    printk("Client A: %u successful, %u failed\n",
           client_a.successful, client_a.failed);
    printk("Client B: %u successful, %u failed\n",
           client_b.successful, client_b.failed);

    if (update_metrics.count > 0) {
        printk("Successful updates: %u\n", update_metrics.count);
        printk("Queue wait us: min=%u avg=%u max=%u\n",
               update_metrics.min_wait_us,
               (uint32_t)(update_metrics.total_wait_us /
                          update_metrics.count),
               update_metrics.max_wait_us);
        printk("Service us: min=%u avg=%u max=%u\n",
               update_metrics.min_service_us,
               (uint32_t)(update_metrics.total_service_us /
                          update_metrics.count),
               update_metrics.max_service_us);
    }

    printk("Workload duration: %u us\n", workload_us);

    if (client_a.failed != 0 || client_b.failed != 0 ||
        update_metrics.count != 2 * UPDATES_PER_CLIENT) {
        printk("FAIL: workload had errors\n");
        return 1;
    }

    printk("PASS: benchmark completed\n");
    return 0;
}