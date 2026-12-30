#ifndef YP_QUEUE_H
#define YP_QUEUE_H

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "yp_types.h"

struct yp_queue {
    struct yp_task **tasks;
    size_t count;
    size_t capacity;
    uint32_t next_id;
    int active_workers;
    pthread_mutex_t mutex;
    pthread_cond_t cond_work;
    pthread_cond_t cond_done;
    bool shutdown;
};

int yp_queue_init(struct yp_queue *q);
void yp_queue_destroy(struct yp_queue *q);

void yp_queue_lock(struct yp_queue *q);
void yp_queue_unlock(struct yp_queue *q);

uint32_t yp_queue_add_task(struct yp_queue *q, const char *url, const char *format, const char *out_dir, const char *out_name, bool playlist, bool overwrite, int max_retries, int retry_delay, bool audio_mp3);
int yp_queue_insert_task(struct yp_queue *q, const struct yp_task *task);

struct yp_task *yp_queue_find_unlocked(struct yp_queue *q, uint32_t id);
int yp_queue_cancel(struct yp_queue *q, uint32_t id);
int yp_queue_pause(struct yp_queue *q, uint32_t id);
int yp_queue_resume(struct yp_queue *q, uint32_t id);
int yp_queue_retry(struct yp_queue *q, uint32_t id);
int yp_queue_remove(struct yp_queue *q, uint32_t id);

struct yp_task *yp_queue_pop_work(struct yp_queue *q);
void yp_queue_task_finished(struct yp_queue *q);
void yp_queue_wait_all(struct yp_queue *q);
void yp_queue_shutdown(struct yp_queue *q);

size_t yp_queue_snapshot(struct yp_queue *q, struct yp_task **out_array);

#endif /* YP_QUEUE_H */
