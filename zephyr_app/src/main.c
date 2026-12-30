#include <stdint.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "recovery.h"
#include "storage_backend.h"

#define QUEUE_DEPTH 8

enum request_type {
    REQUEST_UPDATE,
    REQUEST_READ
};

struct request {
    enum request_type type;

    const char *new_value;
    char *read_buffer;
    size_t read_buffer_size;

    recovery_status_t result;
    struct k_sem done;
};

/* Queue holds pointers; the submitting client waits until completion. */
K_MSGQ_DEFINE(request_queue, sizeof(struct request *), QUEUE_DEPTH,
              sizeof(void *));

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
            /*
             * The worker owns the complete transaction:
             * no other request runs between stage and commit.
             */
            req->result = recovery_stage(req->new_value);

            if (req->result == RECOVERY_OK) {
                req->result = recovery_commit();
            }
            break;

        case REQUEST_READ:
            req->result = recovery_read(req->read_buffer,
                                        req->read_buffer_size);
            break;

        default:
            req->result = RECOVERY_INVALID_ARGUMENT;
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

    /*
     * The request and its buffers stay valid while this thread waits.
     * Once the worker signals completion, it no longer uses them.
     */
    k_sem_take(&req->done, K_FOREVER);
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

    if (rc != 0 || update.result != RECOVERY_OK) {
        printk("%s: update failed (queue=%d, recovery=%d)\n",
               client->name, rc, (int)update.result);
        return;
    }

    printk("%s: committed \"%s\"\n", client->name, client->value);

    char buffer[RECOVERY_DATA_SIZE];

    struct request read = {
        .type = REQUEST_READ,
        .read_buffer = buffer,
        .read_buffer_size = sizeof(buffer)
    };

    rc = submit(&read);

    if (rc != 0 || read.result != RECOVERY_OK) {
        printk("%s: read failed (queue=%d, recovery=%d)\n",
               client->name, rc, (int)read.result);
        return;
    }

    printk("%s: latest committed value = \"%s\"\n",
           client->name, buffer);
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
    /*
     * Initialize once before starting clients.
     * This is volatile RAM, so formatting is required on each boot.
     */
    if (storage_erase(0, STORAGE_BLOCK_COUNT) != STORAGE_OK ||
        recovery_format("Initial value") != RECOVERY_OK) {
        printk("Storage initialization failed\n");
        return 1;
    }

    printk("RTOS storage controller started\n");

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