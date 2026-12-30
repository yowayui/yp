#define _POSIX_C_SOURCE 200809L
#include "yp_config.h"
#include "yp_util.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static bool parse_bool(const char *val, bool fallback) {
    if (!val) return fallback;
    if (strcasecmp(val, "true") == 0 || strcasecmp(val, "yes") == 0 ||
        strcmp(val, "1") == 0 || strcasecmp(val, "on") == 0) {
        return true;
    }
    if (strcasecmp(val, "false") == 0 || strcasecmp(val, "no") == 0 ||
        strcmp(val, "0") == 0 || strcasecmp(val, "off") == 0) {
        return false;
    }
    return fallback;
}

int yp_config_init_default(struct yp_config *cfg) {
    if (!cfg) return -1;
    memset(cfg, 0, sizeof(*cfg));

    yp_expand_path("~/Videos", cfg->download_dir, sizeof(cfg->download_dir));
    cfg->max_concurrent = YP_DEFAULT_MAX_CONCURRENT;
    cfg->overwrite = false;
    yp_strlcpy(cfg->ytdlp_path, "yt-dlp", sizeof(cfg->ytdlp_path));
    yp_strlcpy(cfg->ffmpeg_path, "ffmpeg", sizeof(cfg->ffmpeg_path));
    yp_strlcpy(cfg->default_format, YP_DEFAULT_FORMAT, sizeof(cfg->default_format));
    cfg->retry_count = YP_DEFAULT_RETRY_COUNT;
    cfg->retry_delay = YP_DEFAULT_RETRY_DELAY;
    cfg->concurrent_fragments = YP_DEFAULT_CONCURRENT_FRAGMENTS;
    cfg->refresh_rate = YP_DEFAULT_REFRESH_RATE;
    cfg->show_speed = true;
    cfg->show_eta = true;

    yp_config_get_default_path(cfg->config_file, sizeof(cfg->config_file));
    return 0;
}

int yp_config_get_default_path(char *path, size_t size) {
    if (!path || size == 0) return -1;
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) {
        snprintf(path, size, "%s/yp/config", xdg);
    } else {
        yp_expand_path("~/.config/yp/config", path, size);
    }
    return 0;
}

int yp_config_validate(struct yp_config *cfg) {
    if (!cfg) return -1;
    if (cfg->max_concurrent <= 0) cfg->max_concurrent = YP_DEFAULT_MAX_CONCURRENT;
    if (cfg->max_concurrent > 32) cfg->max_concurrent = 32;
    if (cfg->retry_count < 0) cfg->retry_count = 0;
    if (cfg->retry_delay < 0) cfg->retry_delay = 1;
    if (cfg->concurrent_fragments <= 0) cfg->concurrent_fragments = YP_DEFAULT_CONCURRENT_FRAGMENTS;
    if (cfg->concurrent_fragments > 64) cfg->concurrent_fragments = 64;
    if (cfg->refresh_rate <= 0) cfg->refresh_rate = YP_DEFAULT_REFRESH_RATE;
    if (cfg->download_dir[0] == '\0') {
        yp_expand_path("~/Videos", cfg->download_dir, sizeof(cfg->download_dir));
    }
    if (cfg->ytdlp_path[0] == '\0') {
        yp_strlcpy(cfg->ytdlp_path, "yt-dlp", sizeof(cfg->ytdlp_path));
    }
    if (cfg->default_format[0] == '\0' || strcmp(cfg->default_format, "best[ext=mp4]/best") == 0) {
        yp_strlcpy(cfg->default_format, YP_DEFAULT_FORMAT, sizeof(cfg->default_format));
    }
    return 0;
}

int yp_config_load(struct yp_config *cfg, const char *custom_path) {
    if (!cfg) return -1;
    yp_config_init_default(cfg);

    char filepath[512];
    if (custom_path && *custom_path) {
        yp_expand_path(custom_path, filepath, sizeof(filepath));
    } else {
        yp_config_get_default_path(filepath, sizeof(filepath));
    }
    yp_strlcpy(cfg->config_file, filepath, sizeof(cfg->config_file));

    FILE *f = fopen(filepath, "r");
    if (!f) {
        // File does not exist yet; try creating default config
        char dir[512];
        yp_strlcpy(dir, filepath, sizeof(dir));
        char *last_slash = strrchr(dir, '/');
        if (last_slash) {
            *last_slash = '\0';
            yp_mkdir_p(dir);
            yp_config_save(cfg, filepath);
        }
        return 0;
    }

    char line[1024];
    char section[64] = "";

    while (fgets(line, sizeof(line), f)) {
        char *trimmed = yp_trim(line);
        if (*trimmed == '\0' || *trimmed == '#' || *trimmed == ';') {
            continue;
        }

        if (*trimmed == '[' && trimmed[strlen(trimmed) - 1] == ']') {
            trimmed[strlen(trimmed) - 1] = '\0';
            yp_strlcpy(section, trimmed + 1, sizeof(section));
            continue;
        }

        char *eq = strchr(trimmed, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = yp_trim(trimmed);
        char *val = yp_trim(eq + 1);

        if (strcasecmp(section, "general") == 0) {
            if (strcmp(key, "download_dir") == 0) {
                yp_expand_path(val, cfg->download_dir, sizeof(cfg->download_dir));
            } else if (strcmp(key, "max_concurrent") == 0) {
                cfg->max_concurrent = atoi(val);
            } else if (strcmp(key, "overwrite") == 0) {
                cfg->overwrite = parse_bool(val, cfg->overwrite);
            }
        } else if (strcasecmp(section, "backend") == 0) {
            if (strcmp(key, "ytdlp_path") == 0) {
                yp_expand_path(val, cfg->ytdlp_path, sizeof(cfg->ytdlp_path));
            } else if (strcmp(key, "ffmpeg_path") == 0) {
                yp_expand_path(val, cfg->ffmpeg_path, sizeof(cfg->ffmpeg_path));
            } else if (strcmp(key, "cookies") == 0) {
                yp_expand_path(val, cfg->cookies_file, sizeof(cfg->cookies_file));
            } else if (strcmp(key, "cookies_from_browser") == 0) {
                yp_strlcpy(cfg->cookies_from_browser, val, sizeof(cfg->cookies_from_browser));
            }
        } else if (strcasecmp(section, "download") == 0) {
            if (strcmp(key, "format") == 0) {
                yp_strlcpy(cfg->default_format, val, sizeof(cfg->default_format));
            } else if (strcmp(key, "retry_count") == 0) {
                cfg->retry_count = atoi(val);
            } else if (strcmp(key, "retry_delay") == 0) {
                cfg->retry_delay = atoi(val);
            } else if (strcmp(key, "concurrent_fragments") == 0) {
                cfg->concurrent_fragments = atoi(val);
            }
        } else if (strcasecmp(section, "ui") == 0) {
            if (strcmp(key, "refresh_rate") == 0) {
                cfg->refresh_rate = atoi(val);
            } else if (strcmp(key, "show_speed") == 0) {
                cfg->show_speed = parse_bool(val, cfg->show_speed);
            } else if (strcmp(key, "show_eta") == 0) {
                cfg->show_eta = parse_bool(val, cfg->show_eta);
            }
        }
    }

    fclose(f);
    yp_config_validate(cfg);
    return 0;
}

int yp_config_save(const struct yp_config *cfg, const char *path) {
    if (!cfg || !path || *path == '\0') return -1;
    char dir[512];
    yp_strlcpy(dir, path, sizeof(dir));
    char *last_slash = strrchr(dir, '/');
    if (last_slash) {
        *last_slash = '\0';
        yp_mkdir_p(dir);
    }

    char tmp_path[550];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%d", path, (int)getpid());

    FILE *f = fopen(tmp_path, "w");
    if (!f) return -1;

    fprintf(f, "# YP Configuration File\n\n");
    fprintf(f, "[general]\n");
    fprintf(f, "download_dir = %s\n", cfg->download_dir);
    fprintf(f, "max_concurrent = %d\n", cfg->max_concurrent);
    fprintf(f, "overwrite = %s\n\n", cfg->overwrite ? "true" : "false");

    fprintf(f, "[backend]\n");
    fprintf(f, "ytdlp_path = %s\n", cfg->ytdlp_path);
    fprintf(f, "ffmpeg_path = %s\n", cfg->ffmpeg_path);
    if (cfg->cookies_file[0]) fprintf(f, "cookies = %s\n", cfg->cookies_file);
    if (cfg->cookies_from_browser[0]) fprintf(f, "cookies_from_browser = %s\n", cfg->cookies_from_browser);
    fprintf(f, "\n");

    fprintf(f, "[download]\n");
    fprintf(f, "format = %s\n", cfg->default_format);
    fprintf(f, "retry_count = %d\n", cfg->retry_count);
    fprintf(f, "retry_delay = %d\n", cfg->retry_delay);
    fprintf(f, "concurrent_fragments = %d\n\n", cfg->concurrent_fragments);

    fprintf(f, "[ui]\n");
    fprintf(f, "refresh_rate = %d\n", cfg->refresh_rate);
    fprintf(f, "show_speed = %s\n", cfg->show_speed ? "true" : "false");
    fprintf(f, "show_eta = %s\n", cfg->show_eta ? "true" : "false");

    fclose(f);
    return rename(tmp_path, path);
}

void yp_config_print(const struct yp_config *cfg) {
    if (!cfg) return;
    printf("[general]\n");
    printf("download_dir = %s\n", cfg->download_dir);
    printf("max_concurrent = %d\n", cfg->max_concurrent);
    printf("overwrite = %s\n\n", cfg->overwrite ? "true" : "false");
    printf("[backend]\n");
    printf("ytdlp_path = %s\n", cfg->ytdlp_path);
    printf("ffmpeg_path = %s\n", cfg->ffmpeg_path);
    if (cfg->cookies_file[0]) printf("cookies = %s\n", cfg->cookies_file);
    if (cfg->cookies_from_browser[0]) printf("cookies_from_browser = %s\n", cfg->cookies_from_browser);
    printf("\n");
    printf("[download]\n");
    printf("format = %s\n", cfg->default_format);
    printf("retry_count = %d\n", cfg->retry_count);
    printf("retry_delay = %d\n", cfg->retry_delay);
    printf("concurrent_fragments = %d\n\n", cfg->concurrent_fragments);
    printf("[ui]\n");
    printf("refresh_rate = %d\n", cfg->refresh_rate);
    printf("show_speed = %s\n", cfg->show_speed ? "true" : "false");
    printf("show_eta = %s\n", cfg->show_eta ? "true" : "false");
}
