#ifndef YP_UTIL_H
#define YP_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>
#include "yp_types.h"

enum yp_log_level {
    YP_LOG_QUIET = 0,
    YP_LOG_ERROR,
    YP_LOG_WARN,
    YP_LOG_INFO,
    YP_LOG_DEBUG
};

void yp_set_log_level(enum yp_log_level level);
enum yp_log_level yp_get_log_level(void);
void yp_log(enum yp_log_level level, const char *fmt, ...);

size_t yp_strlcpy(char *dst, const char *src, size_t size);
size_t yp_strlcat(char *dst, const char *src, size_t size);
char *yp_trim(char *str);

void yp_format_bytes(int64_t bytes, char *buf, size_t size);
void yp_format_duration(double seconds, char *buf, size_t size);
int yp_sanitize_filename(const char *input, char *output, size_t max_len);
int yp_expand_path(const char *input, char *output, size_t max_len);
int yp_path_join(char *output, size_t size, const char *part1, const char *part2);

bool yp_file_exists(const char *path);
int yp_mkdir_p(const char *path);
int yp_find_executable(const char *name, char *resolved_path, size_t size);
bool yp_is_safe_filename(const char *filename);
int64_t yp_time_ms(void);

#endif /* YP_UTIL_H */
