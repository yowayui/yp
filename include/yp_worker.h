#ifndef YP_WORKER_H
#define YP_WORKER_H

#include "yp_backend.h"
#include "yp_config.h"
#include "yp_queue.h"
#include <pthread.h>
#include <stdbool.h>

struct yp_pool {
    pthread_t *threads;
    size_t thread_count;
    struct yp_queue *queue;
    const struct yp_config *config;
    char backend_path[512];
    yp_progress_cb progress_cb;
    void *cb_userdata;
    bool running;
};

int yp_pool_start(struct yp_pool *pool, struct yp_queue *q, const struct yp_config *cfg, size_t num_workers, yp_progress_cb cb, void *userdata);
void yp_pool_stop(struct yp_pool *pool);

#endif /* YP_WORKER_H */
