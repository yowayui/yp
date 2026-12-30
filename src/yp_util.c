#define _POSIX_C_SOURCE 200809L
#include "yp_util.h"
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static enum yp_log_level g_log_level = YP_LOG_INFO;

void yp_set_log_level(enum yp_log_level level) {
    g_log_level = level;
}

enum yp_log_level yp_get_log_level(void) {
    return g_log_level;
}

void yp_log(enum yp_log_level level, const char *fmt, ...) {
    if (level > g_log_level || level == YP_LOG_QUIET) return;
    FILE *out = (level == YP_LOG_ERROR || level == YP_LOG_WARN) ? stderr : stdout;
    
    time_t now = time(NULL);
    struct tm tm_buf;
    localtime_r(&now, &tm_buf);
    char time_str[32];
    strftime(time_str, sizeof(time_str), "%H:%M:%S", &tm_buf);

    const char *prefix = "INFO";
    if (level == YP_LOG_ERROR) prefix = "ERROR";
    else if (level == YP_LOG_WARN) prefix = "WARN";
    else if (level == YP_LOG_DEBUG) prefix = "DEBUG";

    fprintf(out, "[%s] [%s] ", time_str, prefix);
    va_list args;
    va_start(args, fmt);
    vfprintf(out, fmt, args);
    va_end(args);
    fprintf(out, "\n");
    fflush(out);
}

size_t yp_strlcpy(char *dst, const char *src, size_t size) {
    if (!dst || !src || size == 0) return 0;
    size_t srclen = strlen(src);
    if (srclen + 1 < size) {
        memcpy(dst, src, srclen + 1);
    } else {
        memcpy(dst, src, size - 1);
        dst[size - 1] = '\0';
    }
    return srclen;
}

size_t yp_strlcat(char *dst, const char *src, size_t size) {
    if (!dst || !src || size == 0) return 0;
    size_t dstlen = strlen(dst);
    size_t srclen = strlen(src);
    if (dstlen >= size) return size + srclen;
    if (dstlen + srclen + 1 < size) {
        memcpy(dst + dstlen, src, srclen + 1);
    } else {
        memcpy(dst + dstlen, src, size - dstlen - 1);
        dst[size - 1] = '\0';
    }
    return dstlen + srclen;
}

char *yp_trim(char *str) {
    if (!str) return NULL;
    while (isspace((unsigned char)*str)) str++;
    if (*str == 0) return str;
    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    end[1] = '\0';
    return str;
}

void yp_format_bytes(int64_t bytes, char *buf, size_t size) {
    if (!buf || size == 0) return;
    if (bytes < 0) {
        snprintf(buf, size, "Unknown");
        return;
    }
    const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    int unit_idx = 0;
    double dbytes = (double)bytes;
    while (dbytes >= 1024.0 && unit_idx < 4) {
        dbytes /= 1024.0;
        unit_idx++;
    }
    if (unit_idx == 0) {
        snprintf(buf, size, "%lld %s", (long long)bytes, units[unit_idx]);
    } else {
        snprintf(buf, size, "%.2f %s", dbytes, units[unit_idx]);
    }
}

void yp_format_duration(double seconds, char *buf, size_t size) {
    if (!buf || size == 0) return;
    if (seconds <= 0) {
        snprintf(buf, size, "--:--");
        return;
    }
    long total_sec = (long)seconds;
    long hours = total_sec / 3600;
    long minutes = (total_sec % 3600) / 60;
    long secs = total_sec % 60;
    if (hours > 0) {
        snprintf(buf, size, "%02ld:%02ld:%02ld", hours, minutes, secs);
    } else {
        snprintf(buf, size, "%02ld:%02ld", minutes, secs);
    }
}

int yp_sanitize_filename(const char *input, char *output, size_t max_len) {
    if (!input || !output || max_len == 0) return -1;
    size_t out_idx = 0;
    for (size_t i = 0; input[i] != '\0' && out_idx + 1 < max_len; i++) {
        unsigned char c = (unsigned char)input[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|' || c < 32 || c == 127) {
            output[out_idx++] = '_';
        } else {
            output[out_idx++] = (char)c;
        }
    }
    output[out_idx] = '\0';
    if (out_idx == 0 || strcmp(output, ".") == 0 || strcmp(output, "..") == 0) {
        yp_strlcpy(output, "download", max_len);
    }
    return 0;
}

int yp_expand_path(const char *input, char *output, size_t max_len) {
    if (!input || !output || max_len == 0) return -1;
    if (input[0] == '~') {
        const char *home = getenv("HOME");
        if (!home) home = "/tmp";
        if (input[1] == '/' || input[1] == '\0') {
            snprintf(output, max_len, "%s%s", home, input + 1);
            return 0;
        }
    }
    yp_strlcpy(output, input, max_len);
    return 0;
}

int yp_path_join(char *output, size_t size, const char *part1, const char *part2) {
    if (!output || size == 0 || !part1 || !part2) return -1;
    size_t len1 = strlen(part1);
    bool trailing_slash = (len1 > 0 && part1[len1 - 1] == '/');
    if (trailing_slash) {
        snprintf(output, size, "%s%s", part1, part2);
    } else {
        snprintf(output, size, "%s/%s", part1, part2);
    }
    return 0;
}

bool yp_file_exists(const char *path) {
    if (!path) return false;
    return access(path, F_OK) == 0;
}

int yp_mkdir_p(const char *path) {
    if (!path || *path == '\0') return -1;
    char tmp[1024];
    yp_strlcpy(tmp, path, sizeof(tmp));
    size_t len = strlen(tmp);
    if (tmp[len - 1] == '/') tmp[len - 1] = '\0';

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                return -1;
            }
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

int yp_find_executable(const char *name, char *resolved_path, size_t size) {
    if (!name || !resolved_path || size == 0) return -1;
    if (strchr(name, '/')) {
        if (access(name, X_OK) == 0) {
            yp_strlcpy(resolved_path, name, size);
            return 0;
        }
        return -1;
    }

    const char *path_env = getenv("PATH");
    if (!path_env) path_env = "/usr/local/bin:/usr/bin:/bin";

    char path_copy[4096];
    yp_strlcpy(path_copy, path_env, sizeof(path_copy));

    char *saveptr = NULL;
    char *token = strtok_r(path_copy, ":", &saveptr);
    while (token) {
        char full[1024];
        yp_path_join(full, sizeof(full), token, name);
        if (access(full, X_OK) == 0) {
            yp_strlcpy(resolved_path, full, size);
            return 0;
        }
        token = strtok_r(NULL, ":", &saveptr);
    }
    return -1;
}

bool yp_is_safe_filename(const char *filename) {
    if (!filename || *filename == '\0') return false;
    if (strcmp(filename, ".") == 0 || strcmp(filename, "..") == 0) return false;
    if (strchr(filename, '/') || strchr(filename, '\\')) return false;
    return true;
}

int64_t yp_time_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ((int64_t)ts.tv_sec * 1000) + (ts.tv_nsec / 1000000);
}

const char *yp_state_to_string(enum yp_task_state state) {
    switch (state) {
        case YP_STATE_QUEUED:      return "QUEUED";
        case YP_STATE_INSPECTING:  return "INSPECTING";
        case YP_STATE_READY:       return "READY";
        case YP_STATE_DOWNLOADING: return "DOWNLOADING";
        case YP_STATE_PAUSED:      return "PAUSED";
        case YP_STATE_RETRYING:    return "RETRYING";
        case YP_STATE_FINALIZING:  return "FINALIZING";
        case YP_STATE_COMPLETED:   return "COMPLETED";
        case YP_STATE_FAILED:      return "FAILED";
        case YP_STATE_CANCELLED:   return "CANCELLED";
        default:                   return "UNKNOWN";
    }
}

enum yp_task_state yp_state_from_string(const char *str) {
    if (!str) return YP_STATE_FAILED;
    if (strcmp(str, "QUEUED") == 0)      return YP_STATE_QUEUED;
    if (strcmp(str, "INSPECTING") == 0)  return YP_STATE_INSPECTING;
    if (strcmp(str, "READY") == 0)       return YP_STATE_READY;
    if (strcmp(str, "DOWNLOADING") == 0) return YP_STATE_DOWNLOADING;
    if (strcmp(str, "PAUSED") == 0)      return YP_STATE_PAUSED;
    if (strcmp(str, "RETRYING") == 0)    return YP_STATE_RETRYING;
    if (strcmp(str, "FINALIZING") == 0)  return YP_STATE_FINALIZING;
    if (strcmp(str, "COMPLETED") == 0)   return YP_STATE_COMPLETED;
    if (strcmp(str, "FAILED") == 0)      return YP_STATE_FAILED;
    if (strcmp(str, "CANCELLED") == 0)   return YP_STATE_CANCELLED;
    return YP_STATE_QUEUED;
}

bool yp_is_valid_transition(enum yp_task_state from, enum yp_task_state to) {
    if (from == to) return true;
    if (to == YP_STATE_CANCELLED) {
        return (from != YP_STATE_COMPLETED && from != YP_STATE_CANCELLED);
    }
    switch (from) {
        case YP_STATE_QUEUED:
            return (to == YP_STATE_INSPECTING || to == YP_STATE_READY || to == YP_STATE_DOWNLOADING || to == YP_STATE_PAUSED || to == YP_STATE_CANCELLED);
        case YP_STATE_INSPECTING:
            return (to == YP_STATE_READY || to == YP_STATE_DOWNLOADING || to == YP_STATE_FAILED || to == YP_STATE_CANCELLED);
        case YP_STATE_READY:
            return (to == YP_STATE_DOWNLOADING || to == YP_STATE_CANCELLED);
        case YP_STATE_DOWNLOADING:
            return (to == YP_STATE_PAUSED || to == YP_STATE_RETRYING || to == YP_STATE_FINALIZING || to == YP_STATE_COMPLETED || to == YP_STATE_FAILED || to == YP_STATE_CANCELLED);
        case YP_STATE_PAUSED:
            return (to == YP_STATE_QUEUED || to == YP_STATE_DOWNLOADING || to == YP_STATE_CANCELLED);
        case YP_STATE_RETRYING:
            return (to == YP_STATE_DOWNLOADING || to == YP_STATE_FAILED || to == YP_STATE_CANCELLED);
        case YP_STATE_FINALIZING:
            return (to == YP_STATE_COMPLETED || to == YP_STATE_FAILED || to == YP_STATE_CANCELLED);
        case YP_STATE_COMPLETED:
            return false;
        case YP_STATE_FAILED:
            return (to == YP_STATE_QUEUED || to == YP_STATE_DOWNLOADING || to == YP_STATE_RETRYING);
        case YP_STATE_CANCELLED:
            return (to == YP_STATE_QUEUED);
        default:
            return false;
    }
}

bool yp_task_set_state(struct yp_task *task, enum yp_task_state new_state) {
    if (!task) return false;
    if (!yp_is_valid_transition(task->state, new_state)) {
        yp_log(YP_LOG_WARN, "Invalid task %u state transition: %s -> %s",
               task->id, yp_state_to_string(task->state), yp_state_to_string(new_state));
        return false;
    }
    task->state = new_state;
    if (new_state == YP_STATE_COMPLETED || new_state == YP_STATE_FAILED || new_state == YP_STATE_CANCELLED) {
        task->completed_at = time(NULL);
    }
    return true;
}
