#ifndef YP_STORAGE_H
#define YP_STORAGE_H

#include <stddef.h>
#include "yp_types.h"

int yp_storage_get_default_path(char *path, size_t size);
int yp_storage_save_tasks(const char *path, const struct yp_task *tasks, size_t count);
int yp_storage_load_tasks(const char *path, struct yp_task **out_tasks, size_t *out_count);
int yp_storage_append_history(const char *path, const struct yp_task *task);
int yp_storage_print_history(const char *path, bool json_output);

#endif /* YP_STORAGE_H */
