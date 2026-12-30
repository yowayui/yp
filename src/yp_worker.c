#define _POSIX_C_SOURCE 200809L
#include "yp_worker.h"
#include "yp_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void *worker_thread(void *arg) {
    struct yp_pool *pool = (struct yp_pool *)arg;
    struct yp_queue *q = pool->queue;

    while (!q->shutdown) {
        struct yp_task *task = yp_queue_pop_work(q);
        if (!task) {
            // Queue was shutdown
            break;
        }

        if (task->cancel_requested) {
            yp_task_set_state(task, YP_STATE_CANCELLED);
            yp_queue_task_finished(q);
            continue;
        }

        // Download loop with retries (metadata streamed via YP_META during download)
        while (!q->shutdown && !task->cancel_requested) {
            int dl_res = yp_backend_download(pool->backend_path, pool->config, task, pool->progress_cb, pool->cb_userdata);

            if (dl_res == 0) {
                // Download success
                break;
            }

            if (task->cancel_requested || task->pause_requested) {
                break;
            }

            // Retry handling
            if (task->retry_count < task->max_retries) {
                task->retry_count++;
                yp_task_set_state(task, YP_STATE_RETRYING);
                yp_log(YP_LOG_INFO, "Retrying task %u (attempt %d/%d) in %ds...",
                       task->id, task->retry_count, task->max_retries, task->retry_delay);

                // Sleep in small increments to stay responsive to cancel/shutdown
                int sleep_steps = task->retry_delay * 10;
                struct timespec ts = { .tv_sec = 0, .tv_nsec = 100000000L };
                for (int s = 0; s < sleep_steps; s++) {
                    if (q->shutdown || task->cancel_requested) break;
                    nanosleep(&ts, NULL);
                }

                if (q->shutdown || task->cancel_requested) {
                    yp_task_set_state(task, YP_STATE_CANCELLED);
                    break;
                }
            } else {
                // Max retries reached, already set to FAILED in backend
                break;
            }
        }

        yp_queue_task_finished(q);
    }

    return NULL;
}

int yp_pool_start(struct yp_pool *pool, struct yp_queue *q, const struct yp_config *cfg, size_t num_workers, yp_progress_cb cb, void *userdata) {
    if (!pool || !q || !cfg) return -1;
    memset(pool, 0, sizeof(*pool));

    pool->queue = q;
    pool->config = cfg;
    pool->progress_cb = cb;
    pool->cb_userdata = userdata;

    if (yp_backend_detect(cfg->ytdlp_path, pool->backend_path, sizeof(pool->backend_path), NULL, 0) != 0) {
        yp_log(YP_LOG_ERROR, "Backend executable '%s' not found!", cfg->ytdlp_path);
        return -1;
    }

    if (num_workers == 0) num_workers = 1;
    pool->threads = calloc(num_workers, sizeof(pthread_t));
    if (!pool->threads) return -1;

    pool->thread_count = num_workers;
    pool->running = true;

    for (size_t i = 0; i < num_workers; i++) {
        if (pthread_create(&pool->threads[i], NULL, worker_thread, pool) != 0) {
            yp_log(YP_LOG_ERROR, "Failed to spawn worker thread %zu", i);
            pool->thread_count = i;
            yp_pool_stop(pool);
            return -1;
        }
    }

    return 0;
}

void yp_pool_stop(struct yp_pool *pool) {
    if (!pool || !pool->running) return;

    pool->running = false;
    yp_queue_shutdown(pool->queue);

    for (size_t i = 0; i < pool->thread_count; i++) {
        pthread_join(pool->threads[i], NULL);
    }

    free(pool->threads);
    pool->threads = NULL;
    pool->thread_count = 0;
}
