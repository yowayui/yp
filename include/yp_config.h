#ifndef YP_CONFIG_H
#define YP_CONFIG_H

#include "yp_types.h"

int yp_config_init_default(struct yp_config *cfg);
int yp_config_get_default_path(char *path, size_t size);
int yp_config_load(struct yp_config *cfg, const char *custom_path);
int yp_config_save(const struct yp_config *cfg, const char *path);
int yp_config_validate(struct yp_config *cfg);
void yp_config_print(const struct yp_config *cfg);

#endif /* YP_CONFIG_H */
