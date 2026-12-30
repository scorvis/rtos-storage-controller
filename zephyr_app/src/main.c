#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "nor_recovery.h"
#include "nor_sim.h"

#define QUEUE_DEPTH 8

enum request_type {
    REQUEST_UPDATE,
    REQUEST_READ,
    REQUEST_INTERRUPTED_UPDATE
};

struct request {
    enum request_type type;

    const char *new_value;
    char *read_buffer;

    /* Used only by REQUEST_INTERRUPTED_UPDATE. */
    uint32_t interrupt_after;

    int result;
    struct k_sem done;
};

K_MSGQ_DEFINE(request_queue, sizeof(struct request *), QUEUE_DEPTH,
              sizeof(void *));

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

        switch (req->type) {
        case REQUEST_UPDATE:
            req->result = perform_update(req->new_value);
            break;

        case REQUEST_READ:
            req->result = nor_recovery_read(req->read_buffer);
            break;

        case REQUEST_INTERRUPTED_UPDATE:
            nor_sim_interrupt_after(req->interrupt_after);
            req->result = perform_update(req->new_value);

            /*
             * Simulate restarting the controller while preserving
             * the simulated flash contents.
             */
            nor_sim_clear_interrupt();
            break;

        default:
            req->result = -1;
            break;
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

    /*
     * Allow the sector erase and data write to finish, then interrupt
     * before the first byte of the commit block is programmed.
     */
    struct request interrupted = {
        .type = REQUEST_INTERRUPTED_UPDATE,
        .new_value = "Interrupted update",
        .interrupt_after = NOR_SECTOR_SIZE + NOR_BLOCK_SIZE
    };

    if (submit(&interrupted) != 0 || interrupted.result == 0) {
        printk("FAIL: update was expected to be interrupted\n");
        return -1;
    }

    struct request read = {
        .type = REQUEST_READ,
        .read_buffer = output
    };

    if (submit(&read) != 0 || read.result != 0 ||
        strcmp(output, "Initial value") != 0) {
        printk("FAIL: old value was not recovered\n");
        return -1;
    }

    printk("PASS: interrupted update recovered \"%s\"\n", output);
    return 0;
}

struct client_context {
    const char *name;
    const char *value;
};

static void client_thread(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);

    struct client_context *client = arg1;

    struct request update = {
        .type = REQUEST_UPDATE,
        .new_value = client->value
    };

    int rc = submit(&update);

    if (rc != 0 || update.result != 0) {
        printk("%s: update failed (queue=%d, recovery=%d)\n",
               client->name, rc, update.result);
        return;
    }

    printk("%s: committed \"%s\"\n", client->name, client->value);

    char buffer[NOR_RECOVERY_PAYLOAD_SIZE];

    struct request read = {
        .type = REQUEST_READ,
        .read_buffer = buffer
    };

    rc = submit(&read);

    if (rc != 0 || read.result != 0) {
        printk("%s: read failed (queue=%d, recovery=%d)\n",
               client->name, rc, read.result);
        return;
    }

    printk("%s: latest value = \"%s\"\n", client->name, buffer);
}

static struct client_context client_a = {
    .name = "client A",
    .value = "Update from A"
};

static struct client_context client_b = {
    .name = "client B",
    .value = "Update from B"
};

K_THREAD_STACK_DEFINE(client_a_stack, 2048);
K_THREAD_STACK_DEFINE(client_b_stack, 2048);

static struct k_thread client_a_thread;
static struct k_thread client_b_thread;

int main(void)
{
    nor_sim_init();

    if (nor_recovery_format("Initial value") != 0) {
        printk("FAIL: NOR recovery initialization\n");
        return 1;
    }

    printk("NOR storage controller started\n");

    if (run_interruption_check() != 0) {
        return 1;
    }

    k_thread_create(&client_a_thread, client_a_stack,
                    K_THREAD_STACK_SIZEOF(client_a_stack),
                    client_thread, &client_a, NULL, NULL,
                    6, 0, K_NO_WAIT);

    k_thread_create(&client_b_thread, client_b_stack,
                    K_THREAD_STACK_SIZEOF(client_b_stack),
                    client_thread, &client_b, NULL, NULL,
                    6, 0, K_NO_WAIT);

    return 0;
}