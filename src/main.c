#define _POSIX_C_SOURCE 200809L
#include "yp_cli.h"
#include "yp_config.h"
#include "yp_tui.h"
#include "yp_util.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void handle_signal(int sig) {
    (void)sig;
    // Signal handlers will interrupt blocking system calls
}

int main(int argc, char **argv) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    // Ignore SIGPIPE so broken pipes return EPIPE instead of killing process
    signal(SIGPIPE, SIG_IGN);

    struct yp_cli_opts opts;
    if (yp_cli_parse(argc, argv, &opts) != 0) {
        return 2;
    }

    if (opts.verbose) {
        yp_set_log_level(YP_LOG_DEBUG);
    } else if (opts.quiet) {
        yp_set_log_level(YP_LOG_QUIET);
    }

    struct yp_config cfg;
    yp_config_init_default(&cfg);
    yp_config_load(&cfg, opts.config_path[0] ? opts.config_path : NULL);

    int ret = 0;
    if (opts.cmd == YP_CMD_TUI) {
        ret = yp_tui_run(&cfg);
    } else {
        ret = yp_cli_run(&opts, &cfg);
    }

    yp_cli_free_opts(&opts);
    return ret;
}
