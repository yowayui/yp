#ifndef YP_BACKEND_H
#define YP_BACKEND_H

#include "yp_config.h"
#include "yp_types.h"

int yp_backend_detect(const char *custom_path, char *resolved_path, size_t size, char *version, size_t ver_size);
int yp_backend_inspect(const char *backend_path, const char *url, bool playlist, struct yp_media_info *info, char *err_buf, size_t err_size);
int yp_backend_inspect_ex(const char *backend_path, const char *url, bool playlist, const struct yp_config *cfg, struct yp_media_info *info, char *err_buf, size_t err_size);
void yp_media_info_free(struct yp_media_info *info);

int yp_backend_parse_progress_line(const char *line, struct yp_progress *prog);
int yp_backend_download(const char *backend_path, const struct yp_config *cfg, struct yp_task *task, yp_progress_cb cb, void *cb_data);
int yp_backend_resolve_spotify(const char *url, char *resolved_url, size_t url_size, char *title, size_t title_size);

#endif /* YP_BACKEND_H */
