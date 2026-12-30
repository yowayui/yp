#define _POSIX_C_SOURCE 200809L
#include "yp_queue.h"
#include "yp_backend.h"
#include "yp_process.h"
#include "yp_util.h"
#include <signal.h>
#include <stdlib.h>
#include <string.h>

int yp_queue_init(struct yp_queue *q) {
    if (!q) return -1;
    memset(q, 0, sizeof(*q));
    q->next_id = 1;
    q->capacity = 16;
    q->tasks = calloc(q->capacity, sizeof(struct yp_task *));
    if (!q->tasks) return -1;

    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->cond_work, NULL);
    pthread_cond_init(&q->cond_done, NULL);
    q->shutdown = false;
    return 0;
}

void yp_queue_destroy(struct yp_queue *q) {
    if (!q) return;
    yp_queue_shutdown(q);

    pthread_mutex_lock(&q->mutex);
    for (size_t i = 0; i < q->count; i++) {
        if (q->tasks[i]->backend_pid > 0) {
            yp_process_terminate(q->tasks[i]->backend_pid, 200);
        }
        free(q->tasks[i]);
    }
    free(q->tasks);
    q->tasks = NULL;
    q->count = 0;
    q->capacity = 0;
    pthread_mutex_unlock(&q->mutex);

    pthread_mutex_destroy(&q->mutex);
    pthread_cond_destroy(&q->cond_work);
    pthread_cond_destroy(&q->cond_done);
}

void yp_queue_lock(struct yp_queue *q) {
    if (q) pthread_mutex_lock(&q->mutex);
}

void yp_queue_unlock(struct yp_queue *q) {
    if (q) pthread_mutex_unlock(&q->mutex);
}

static int ensure_capacity(struct yp_queue *q) {
    if (q->count >= q->capacity) {
        size_t ncap = q->capacity ? q->capacity * 2 : 16;
        struct yp_task **nt = realloc(q->tasks, ncap * sizeof(struct yp_task *));
        if (!nt) return -1;
        q->tasks = nt;
        q->capacity = ncap;
    }
    return 0;
}

uint32_t yp_queue_add_task(struct yp_queue *q, const char *url, const char *format, const char *out_dir, const char *out_name, bool playlist, bool overwrite, int max_retries, int retry_delay, bool audio_mp3) {
    if (!q || !url || *url == '\0') return 0;

    char resolved_url[1024];
    char resolved_title[512] = {0};
    char music_dir[512];
    const char *final_url = url;
    const char *final_format = format;
    const char *final_out_dir = out_dir;
    bool is_spotify = false;

    if (yp_backend_resolve_spotify(url, resolved_url, sizeof(resolved_url), resolved_title, sizeof(resolved_title)) == 0) {
        final_url = resolved_url;
        is_spotify = true;
    }

    if (is_spotify || audio_mp3) {
        if (!format || !*format || strcmp(format, YP_DEFAULT_FORMAT) == 0) {
            final_format = YP_DEFAULT_AUDIO_FORMAT;
        }
        char default_vids[512];
        yp_expand_path("~/Videos", default_vids, sizeof(default_vids));
        if (!out_dir || !*out_dir || strcmp(out_dir, default_vids) == 0) {
            yp_expand_path("~/Music", music_dir, sizeof(music_dir));
            final_out_dir = music_dir;
        }
    }

    pthread_mutex_lock(&q->mutex);
    if (ensure_capacity(q) < 0) {
        pthread_mutex_unlock(&q->mutex);
        return 0;
    }

    struct yp_task *task = calloc(1, sizeof(struct yp_task));
    if (!task) {
        pthread_mutex_unlock(&q->mutex);
        return 0;
    }

    task->id = q->next_id++;
    yp_strlcpy(task->url, final_url, sizeof(task->url));
    if (is_spotify && resolved_title[0] != '\0') {
        yp_strlcpy(task->title, resolved_title, sizeof(task->title));
        yp_strlcpy(task->extractor, "spotify", sizeof(task->extractor));
    } else {
        yp_strlcpy(task->title, "Fetching metadata...", sizeof(task->title));
        yp_strlcpy(task->extractor, "generic", sizeof(task->extractor));
    }
    if (final_format && *final_format) yp_strlcpy(task->selected_format, final_format, sizeof(task->selected_format));
    if (final_out_dir && *final_out_dir) yp_strlcpy(task->output_dir, final_out_dir, sizeof(task->output_dir));
    if (out_name && *out_name) yp_strlcpy(task->output_filename, out_name, sizeof(task->output_filename));
    task->is_playlist = playlist;
    task->overwrite = overwrite;
    task->audio_mp3 = audio_mp3;
    task->state = YP_STATE_QUEUED;
    task->created_at = time(NULL);
    task->max_retries = max_retries;
    task->retry_delay = retry_delay;

    q->tasks[q->count++] = task;
    pthread_cond_signal(&q->cond_work);
    pthread_mutex_unlock(&q->mutex);

    return task->id;
}

int yp_queue_insert_task(struct yp_queue *q, const struct yp_task *t) {
    if (!q || !t) return -1;
    pthread_mutex_lock(&q->mutex);
    if (ensure_capacity(q) < 0) {
        pthread_mutex_unlock(&q->mutex);
        return -1;
    }

    struct yp_task *task = calloc(1, sizeof(struct yp_task));
    if (!task) {
        pthread_mutex_unlock(&q->mutex);
        return -1;
    }
    memcpy(task, t, sizeof(struct yp_task));
    if (task->id >= q->next_id) {
        q->next_id = task->id + 1;
    }
    q->tasks[q->count++] = task;
    pthread_mutex_unlock(&q->mutex);
    return 0;
}

struct yp_task *yp_queue_find_unlocked(struct yp_queue *q, uint32_t id) {
    if (!q) return NULL;
    for (size_t i = 0; i < q->count; i++) {
        if (q->tasks[i]->id == id) {
            return q->tasks[i];
        }
    }
    return NULL;
}

int yp_queue_cancel(struct yp_queue *q, uint32_t id) {
    if (!q) return -1;
    pthread_mutex_lock(&q->mutex);
    struct yp_task *t = yp_queue_find_unlocked(q, id);
    if (!t) {
        pthread_mutex_unlock(&q->mutex);
        return -1;
    }

    t->cancel_requested = true;
    if (t->state == YP_STATE_QUEUED || t->state == YP_STATE_PAUSED) {
        yp_task_set_state(t, YP_STATE_CANCELLED);
    } else if (t->backend_pid > 0) {
        yp_process_terminate(t->backend_pid, 500);
    }
    pthread_mutex_unlock(&q->mutex);
    return 0;
}

int yp_queue_pause(struct yp_queue *q, uint32_t id) {
    if (!q) return -1;
    pthread_mutex_lock(&q->mutex);
    struct yp_task *t = yp_queue_find_unlocked(q, id);
    if (!t) {
        pthread_mutex_unlock(&q->mutex);
        return -1;
    }

    if (t->state == YP_STATE_DOWNLOADING) {
        t->pause_requested = true;
        if (t->backend_pid > 0) {
            yp_process_terminate(t->backend_pid, 1000);
        }
    } else if (t->state == YP_STATE_QUEUED) {
        yp_task_set_state(t, YP_STATE_PAUSED);
    }
    pthread_mutex_unlock(&q->mutex);
    return 0;
}

int yp_queue_resume(struct yp_queue *q, uint32_t id) {
    if (!q) return -1;
    pthread_mutex_lock(&q->mutex);
    struct yp_task *t = yp_queue_find_unlocked(q, id);
    if (!t) {
        pthread_mutex_unlock(&q->mutex);
        return -1;
    }

    if (t->state == YP_STATE_PAUSED) {
        t->pause_requested = false;
        t->cancel_requested = false;
        yp_task_set_state(t, YP_STATE_QUEUED);
        pthread_cond_signal(&q->cond_work);
    }
    pthread_mutex_unlock(&q->mutex);
    return 0;
}

int yp_queue_retry(struct yp_queue *q, uint32_t id) {
    if (!q) return -1;
    pthread_mutex_lock(&q->mutex);
    struct yp_task *t = yp_queue_find_unlocked(q, id);
    if (!t) {
        pthread_mutex_unlock(&q->mutex);
        return -1;
    }

    if (t->state == YP_STATE_FAILED || t->state == YP_STATE_CANCELLED) {
        t->cancel_requested = false;
        t->pause_requested = false;
        t->retry_count = 0;
        t->error_msg[0] = '\0';
        yp_task_set_state(t, YP_STATE_QUEUED);
        pthread_cond_signal(&q->cond_work);
    }
    pthread_mutex_unlock(&q->mutex);
    return 0;
}

int yp_queue_remove(struct yp_queue *q, uint32_t id) {
    if (!q) return -1;
    pthread_mutex_lock(&q->mutex);
    size_t found_idx = (size_t)-1;
    for (size_t i = 0; i < q->count; i++) {
        if (q->tasks[i]->id == id) {
            found_idx = i;
            break;
        }
    }

    if (found_idx == (size_t)-1) {
        pthread_mutex_unlock(&q->mutex);
        return -1;
    }

    struct yp_task *t = q->tasks[found_idx];
    if (t->backend_pid > 0) {
        t->cancel_requested = true;
        yp_process_terminate(t->backend_pid, 500);
    }

    free(t);
    for (size_t i = found_idx; i + 1 < q->count; i++) {
        q->tasks[i] = q->tasks[i + 1];
    }
    q->count--;
    pthread_mutex_unlock(&q->mutex);
    return 0;
}

struct yp_task *yp_queue_pop_work(struct yp_queue *q) {
    if (!q) return NULL;
    pthread_mutex_lock(&q->mutex);

    while (!q->shutdown) {
        for (size_t i = 0; i < q->count; i++) {
            if (q->tasks[i]->state == YP_STATE_QUEUED) {
                // Found work - claim it immediately under lock to prevent worker race
                q->active_workers++;
                struct yp_task *work = q->tasks[i];
                work->state = YP_STATE_DOWNLOADING;
                pthread_mutex_unlock(&q->mutex);
                return work;
            }
        }
        pthread_cond_wait(&q->cond_work, &q->mutex);
    }

    pthread_mutex_unlock(&q->mutex);
    return NULL;
}

void yp_queue_task_finished(struct yp_queue *q) {
    if (!q) return;
    pthread_mutex_lock(&q->mutex);
    if (q->active_workers > 0) {
        q->active_workers--;
    }
    if (q->active_workers == 0) {
        // Check if there are any remaining queued tasks
        bool has_queued = false;
        for (size_t i = 0; i < q->count; i++) {
            if (q->tasks[i]->state == YP_STATE_QUEUED) {
                has_queued = true;
                break;
            }
        }
        if (!has_queued) {
            pthread_cond_broadcast(&q->cond_done);
        }
    }
    pthread_mutex_unlock(&q->mutex);
}

void yp_queue_wait_all(struct yp_queue *q) {
    if (!q) return;
    pthread_mutex_lock(&q->mutex);
    while (1) {
        bool active = (q->active_workers > 0);
        for (size_t i = 0; i < q->count && !active; i++) {
            if (q->tasks[i]->state == YP_STATE_QUEUED || q->tasks[i]->state == YP_STATE_DOWNLOADING) {
                active = true;
                break;
            }
        }
        if (!active) break;
        pthread_cond_wait(&q->cond_done, &q->mutex);
    }
    pthread_mutex_unlock(&q->mutex);
}

void yp_queue_shutdown(struct yp_queue *q) {
    if (!q) return;
    pthread_mutex_lock(&q->mutex);
    q->shutdown = true;
    pthread_cond_broadcast(&q->cond_work);
    pthread_cond_broadcast(&q->cond_done);
    pthread_mutex_unlock(&q->mutex);
}

size_t yp_queue_snapshot(struct yp_queue *q, struct yp_task **out_array) {
    if (!q || !out_array) return 0;
    pthread_mutex_lock(&q->mutex);
    size_t cnt = q->count;
    if (cnt == 0) {
        *out_array = NULL;
        pthread_mutex_unlock(&q->mutex);
        return 0;
    }

    struct yp_task *arr = calloc(cnt, sizeof(struct yp_task));
    if (!arr) {
        pthread_mutex_unlock(&q->mutex);
        return 0;
    }

    for (size_t i = 0; i < cnt; i++) {
        memcpy(&arr[i], q->tasks[i], sizeof(struct yp_task));
    }
    *out_array = arr;
    pthread_mutex_unlock(&q->mutex);
    return cnt;
}
