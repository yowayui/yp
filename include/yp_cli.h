#ifndef YP_CLI_H
#define YP_CLI_H

#include <stdbool.h>
#include "yp_config.h"

enum yp_cmd {
    YP_CMD_DOWNLOAD = 0,
    YP_CMD_INFO,
    YP_CMD_FORMATS,
    YP_CMD_LIST,
    YP_CMD_STATUS,
    YP_CMD_CANCEL,
    YP_CMD_REMOVE,
    YP_CMD_HISTORY,
    YP_CMD_CONFIG,
    YP_CMD_TUI,
    YP_CMD_HELP,
    YP_CMD_VERSION
};

struct yp_cli_opts {
    enum yp_cmd cmd;
    char **urls;
    size_t url_count;
    char target_id[64];
    char custom_format[128];
    char output_dir[512];
    char output_filename[512];
    char config_path[512];
    char cookies_file[512];
    char cookies_from_browser[128];
    bool json_output;
    bool quiet;
    bool verbose;
    bool overwrite;
    bool playlist;
    bool audio_mp3;
    int max_concurrent;
    int retry_count;
    int timeout_sec;
    int concurrent_fragments;
};

int yp_cli_parse(int argc, char **argv, struct yp_cli_opts *opts);
void yp_cli_free_opts(struct yp_cli_opts *opts);
int yp_cli_run(const struct yp_cli_opts *opts, struct yp_config *cfg);

#endif /* YP_CLI_H */
