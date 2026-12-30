#define _POSIX_C_SOURCE 200809L
#include "yp_storage.h"
#include "yp_json.h"
#include "yp_util.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int yp_storage_get_default_path(char *path, size_t size) {
    if (!path || size == 0) return -1;
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg && *xdg) {
        snprintf(path, size, "%s/yp/tasks.json", xdg);
    } else {
        yp_expand_path("~/.local/share/yp/tasks.json", path, size);
    }
    return 0;
}

int yp_storage_save_tasks(const char *path, const struct yp_task *tasks, size_t count) {
    if (!path || *path == '\0') return -1;

    char dir[512];
    yp_strlcpy(dir, path, sizeof(dir));
    char *last_slash = strrchr(dir, '/');
    if (last_slash) {
        *last_slash = '\0';
        yp_mkdir_p(dir);
    }

    yp_json_val *root = yp_json_new_object();
    if (!root) return -1;

    yp_json_object_add(root, "version", yp_json_new_number(1));
    yp_json_val *arr = yp_json_new_array();
    if (!arr) {
        yp_json_free(root);
        return -1;
    }
    yp_json_object_add(root, "tasks", arr);

    for (size_t i = 0; i < count; i++) {
        const struct yp_task *t = &tasks[i];
        yp_json_val *to = yp_json_new_object();
        if (!to) continue;

        yp_json_object_add(to, "id", yp_json_new_number((double)t->id));
        yp_json_object_add(to, "url", yp_json_new_string(t->url));
        yp_json_object_add(to, "title", yp_json_new_string(t->title));
        yp_json_object_add(to, "extractor", yp_json_new_string(t->extractor));
        yp_json_object_add(to, "format", yp_json_new_string(t->selected_format));
        yp_json_object_add(to, "output_dir", yp_json_new_string(t->output_dir));
        yp_json_object_add(to, "output_filename", yp_json_new_string(t->output_filename));
        yp_json_object_add(to, "progress_percent", yp_json_new_number(t->progress_percent));
        yp_json_object_add(to, "downloaded_bytes", yp_json_new_number((double)t->downloaded_bytes));
        yp_json_object_add(to, "total_bytes", yp_json_new_number((double)t->total_bytes));
        yp_json_object_add(to, "state", yp_json_new_string(yp_state_to_string(t->state)));
        yp_json_object_add(to, "created_at", yp_json_new_number((double)t->created_at));
        yp_json_object_add(to, "completed_at", yp_json_new_number((double)t->completed_at));
        yp_json_object_add(to, "error_msg", yp_json_new_string(t->error_msg));
        yp_json_object_add(to, "overwrite", yp_json_new_bool(t->overwrite));
        yp_json_object_add(to, "is_playlist", yp_json_new_bool(t->is_playlist));
        yp_json_object_add(to, "audio_mp3", yp_json_new_bool(t->audio_mp3));

        yp_json_array_add(arr, to);
    }

    char *json_str = yp_json_stringify(root);
    yp_json_free(root);

    if (!json_str) return -1;

    char tmp_path[550];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%d", path, (int)getpid());

    FILE *f = fopen(tmp_path, "w");
    if (!f) {
        free(json_str);
        return -1;
    }

    fputs(json_str, f);
    free(json_str);

    fflush(f);
    fsync(fileno(f));
    fclose(f);

    return rename(tmp_path, path);
}

int yp_storage_load_tasks(const char *path, struct yp_task **out_tasks, size_t *out_count) {
    if (!path || !out_tasks || !out_count) return -1;
    *out_tasks = NULL;
    *out_count = 0;

    FILE *f = fopen(path, "r");
    if (!f) return 0; // Not an error if file doesn't exist yet

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (sz <= 0) {
        fclose(f);
        return 0;
    }

    char *buffer = malloc(sz + 1);
    if (!buffer) {
        fclose(f);
        return -1;
    }

    size_t read_bytes = fread(buffer, 1, sz, f);
    buffer[read_bytes] = '\0';
    fclose(f);

    char err_buf[256];
    yp_json_val *root = yp_json_parse(buffer, err_buf, sizeof(err_buf));
    free(buffer);

    if (!root || root->type != YP_JSON_OBJECT) {
        if (root) yp_json_free(root);
        return -1;
    }

    yp_json_val *tasks_arr = yp_json_get(root, "tasks");
    if (!tasks_arr || tasks_arr->type != YP_JSON_ARRAY) {
        yp_json_free(root);
        return 0;
    }

    size_t count = yp_json_array_len(tasks_arr);
    if (count == 0) {
        yp_json_free(root);
        return 0;
    }

    struct yp_task *arr = calloc(count, sizeof(struct yp_task));
    if (!arr) {
        yp_json_free(root);
        return -1;
    }

    for (size_t i = 0; i < count; i++) {
        yp_json_val *to = yp_json_array_get(tasks_arr, i);
        if (!to || to->type != YP_JSON_OBJECT) continue;

        struct yp_task *t = &arr[i];
        t->id = (uint32_t)yp_json_get_number(to, "id", (double)(i + 1));
        yp_strlcpy(t->url, yp_json_get_string(to, "url", ""), sizeof(t->url));
        yp_strlcpy(t->title, yp_json_get_string(to, "title", ""), sizeof(t->title));
        yp_strlcpy(t->extractor, yp_json_get_string(to, "extractor", "generic"), sizeof(t->extractor));
        yp_strlcpy(t->selected_format, yp_json_get_string(to, "format", ""), sizeof(t->selected_format));
        yp_strlcpy(t->output_dir, yp_json_get_string(to, "output_dir", ""), sizeof(t->output_dir));
        yp_strlcpy(t->output_filename, yp_json_get_string(to, "output_filename", ""), sizeof(t->output_filename));
        t->progress_percent = yp_json_get_number(to, "progress_percent", 0.0);
        t->downloaded_bytes = (int64_t)yp_json_get_number(to, "downloaded_bytes", 0.0);
        t->total_bytes = (int64_t)yp_json_get_number(to, "total_bytes", 0.0);

        const char *state_str = yp_json_get_string(to, "state", "QUEUED");
        enum yp_task_state st = yp_state_from_string(state_str);
        // Interrupted task recovery: if it was in-progress when last killed, mark PAUSED for resumption
        if (st == YP_STATE_DOWNLOADING || st == YP_STATE_INSPECTING || st == YP_STATE_RETRYING) {
            st = YP_STATE_PAUSED;
        }
        t->state = st;

        t->created_at = (time_t)yp_json_get_number(to, "created_at", 0.0);
        t->completed_at = (time_t)yp_json_get_number(to, "completed_at", 0.0);
        yp_strlcpy(t->error_msg, yp_json_get_string(to, "error_msg", ""), sizeof(t->error_msg));
        t->overwrite = yp_json_get_bool(to, "overwrite", false);
        t->is_playlist = yp_json_get_bool(to, "is_playlist", false);
        t->audio_mp3 = yp_json_get_bool(to, "audio_mp3", false);
    }

    yp_json_free(root);
    *out_tasks = arr;
    *out_count = count;
    return 0;
}

int yp_storage_append_history(const char *path, const struct yp_task *task) {
    if (!task) return -1;
    char hist_path[512];
    if (path && *path) {
        yp_strlcpy(hist_path, path, sizeof(hist_path));
    } else {
        const char *xdg = getenv("XDG_DATA_HOME");
        if (xdg && *xdg) {
            snprintf(hist_path, sizeof(hist_path), "%s/yp/history.tsv", xdg);
        } else {
            yp_expand_path("~/.local/share/yp/history.tsv", hist_path, sizeof(hist_path));
        }
    }

    char dir[512];
    yp_strlcpy(dir, hist_path, sizeof(dir));
    char *last_slash = strrchr(dir, '/');
    if (last_slash) {
        *last_slash = '\0';
        yp_mkdir_p(dir);
    }

    FILE *f = fopen(hist_path, "a");
    if (!f) return -1;

    char date_str[64];
    struct tm tm_buf;
    localtime_r(&task->completed_at, &tm_buf);
    strftime(date_str, sizeof(date_str), "%Y-%m-%d %H:%M:%S", &tm_buf);

    fprintf(f, "%u\t%s\t%s\t%s\t%s\t%s\t%lld\n",
            task->id,
            date_str,
            yp_state_to_string(task->state),
            task->extractor,
            task->title,
            task->url,
            (long long)task->total_bytes);

    fclose(f);
    return 0;
}

int yp_storage_print_history(const char *path, bool json_output) {
    char task_path[512];
    if (path && *path) {
        yp_strlcpy(task_path, path, sizeof(task_path));
    } else {
        yp_storage_get_default_path(task_path, sizeof(task_path));
    }

    struct yp_task *tasks = NULL;
    size_t count = 0;
    if (yp_storage_load_tasks(task_path, &tasks, &count) != 0 || count == 0) {
        if (json_output) {
            printf("[]\n");
        } else {
            printf("No download history found.\n");
        }
        return 0;
    }

    if (json_output) {
        yp_json_val *arr = yp_json_new_array();
        for (size_t i = 0; i < count; i++) {
            struct yp_task *t = &tasks[i];
            yp_json_val *to = yp_json_new_object();
            yp_json_object_add(to, "id", yp_json_new_number(t->id));
            yp_json_object_add(to, "state", yp_json_new_string(yp_state_to_string(t->state)));
            yp_json_object_add(to, "title", yp_json_new_string(t->title));
            yp_json_object_add(to, "url", yp_json_new_string(t->url));
            yp_json_object_add(to, "progress", yp_json_new_number(t->progress_percent));
            yp_json_array_add(arr, to);
        }
        char *str = yp_json_stringify(arr);
        printf("%s\n", str);
        free(str);
        yp_json_free(arr);
    } else {
        printf("%-6s  %-12s  %-8s  %-35s  %s\n", "ID", "STATUS", "PROGRESS", "TITLE", "URL");
        printf("------------------------------------------------------------------------------------\n");
        for (size_t i = 0; i < count; i++) {
            struct yp_task *t = &tasks[i];
            char prog_str[16];
            snprintf(prog_str, sizeof(prog_str), "%.1f%%", t->progress_percent);
            char short_title[36];
            yp_strlcpy(short_title, t->title, sizeof(short_title));
            printf("%-6u  %-12s  %-8s  %-35s  %s\n",
                   t->id, yp_state_to_string(t->state), prog_str, short_title, t->url);
        }
    }

    free(tasks);
    return 0;
}
