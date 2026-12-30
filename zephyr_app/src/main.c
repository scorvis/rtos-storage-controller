#include <errno.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include "storage_backend.h"

#define BLOCK_SIZE  STORAGE_BLOCK_SIZE
#define BLOCK_COUNT STORAGE_BLOCK_COUNT
#define QUEUE_DEPTH 8

enum operation {
    OP_READ,
    OP_WRITE,
    OP_ERASE,
    OP_SYNC
};

struct request {
    enum operation op;
    uint16_t block;
    uint16_t count;

    const uint8_t *write_buffer;
    uint8_t *read_buffer;

    int result;
    struct k_sem *done;
};

/* The queue holds pointers to requests, not copies of the requests. */
K_MSGQ_DEFINE(request_queue, sizeof(struct request *), QUEUE_DEPTH,
              sizeof(void *));



static int process_request(struct request *req)
{
    storage_status_t status;

    switch (req->op) {
    case OP_READ:
        status = storage_read(req->block, req->read_buffer, req->count);
        break;

    case OP_WRITE:
        status = storage_write(req->block, req->write_buffer, req->count);
        break;

    case OP_ERASE:
        status = storage_erase(req->block, req->count);
        break;

    case OP_SYNC:
        status = storage_sync();
        break;

    default:
        return -EINVAL;
    }

    if (status == STORAGE_OK) {
        return 0;
    }

    if (status == STORAGE_INVALID_ARGUMENT ||
        status == STORAGE_OUT_OF_RANGE) {
        return -EINVAL;
    }

    return -EIO;
}

static void storage_worker(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg1);
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);

    if (storage_erase(0, BLOCK_COUNT) != STORAGE_OK) {
    printk("worker: storage initialization failed\n");
    return;
}

    while (1) {
        struct request *req;

        k_msgq_get(&request_queue, &req, K_FOREVER);

        req->result = process_request(req);
        k_sem_give(req->done);
    }
}

K_THREAD_DEFINE(worker_id, 2048, storage_worker,
                NULL, NULL, NULL, 5, 0, 0);

/*
 * Submit a request and wait for its completion.
 * Buffers must hold at least count * BLOCK_SIZE bytes.
 */
static int submit(enum operation op, uint16_t block, uint16_t count,
                  const uint8_t *write_buffer, uint8_t *read_buffer)
{
    struct k_sem done;
    k_sem_init(&done, 0, 1);

    struct request req = {
        .op = op,
        .block = block,
        .count = count,
        .write_buffer = write_buffer,
        .read_buffer = read_buffer,
        .result = 0,
        .done = &done
    };

    struct request *req_ptr = &req;

    int rc = k_msgq_put(&request_queue, &req_ptr, K_MSEC(100));
    if (rc != 0) {
        return rc;
    }

    /* Keep req and its buffers alive until the worker finishes. */
    k_sem_take(&done, K_FOREVER);
    return req.result;
}

/* Each client gets separate buffers, avoiding large thread-stack arrays. */
struct client_context {
    uint16_t block;
    uint8_t write_data[2 * BLOCK_SIZE];
    uint8_t read_data[2 * BLOCK_SIZE];
};

static struct client_context client_a = { .block = 10 };
static struct client_context client_b = { .block = 13 };

static void client_thread(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);

    struct client_context *client = arg1;
    int rc;

    /* Give each byte a pattern that depends on its position and client. */
    for (size_t i = 0; i < sizeof(client->write_data); i++) {
        client->write_data[i] = (uint8_t)(i + client->block);
    }

    rc = submit(OP_WRITE, client->block, 2, client->write_data, NULL);
    if (rc != 0) {
        printk("client %u: write failed: %d\n", client->block, rc);
        return;
    }

    rc = submit(OP_READ, client->block, 2, NULL, client->read_data);
    if (rc != 0) {
        printk("client %u: read failed: %d\n", client->block, rc);
        return;
    }

    if (memcmp(client->write_data, client->read_data,
               sizeof(client->write_data)) != 0) {
        printk("client %u: data mismatch\n", client->block);
        return;
    }

    printk("client %u: two-block write/read PASS\n", client->block);

    rc = submit(OP_SYNC, 0, 0, NULL, NULL);
    if (rc != 0) {
        printk("client %u: sync failed: %d\n", client->block, rc);
        return;
    }
    printk("client %u: sync PASS\n", client->block);

    rc = submit(OP_ERASE, client->block, 2, NULL, NULL);
    if (rc == 0) {
        rc = submit(OP_READ, client->block, 2, NULL, client->read_data);
    }

    if (rc != 0) {
        printk("client %u: erase/read failed: %d\n", client->block, rc);
        return;
    }

    for (size_t i = 0; i < sizeof(client->read_data); i++) {
        if (client->read_data[i] != 0xFF) {
            printk("client %u: erase check FAILED\n", client->block);
            return;
        }
    }

    printk("client %u: erase PASS\n", client->block);

    rc = submit(OP_READ, BLOCK_COUNT - 1, 2, NULL, client->read_data);
    printk("client %u: crossing-end check %s\n", client->block,
           rc == -EINVAL ? "PASS" : "FAILED");
}

K_THREAD_DEFINE(client_a_id, 2048, client_thread,
                &client_a, NULL, NULL, 6, 0, 0);
K_THREAD_DEFINE(client_b_id, 2048, client_thread,
                &client_b, NULL, NULL, 6, 0, 0);

int main(void)
{
    printk("Storage controller started\n");
    return 0;
}