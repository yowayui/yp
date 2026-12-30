#define _POSIX_C_SOURCE 200809L
#include "yp_cli.h"
#include "yp_backend.h"
#include "yp_json.h"
#include "yp_queue.h"
#include "yp_storage.h"
#include "yp_util.h"
#include "yp_worker.h"
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_version(void) {
    printf("yp version %s (Universal Video Downloader)\n", YP_VERSION);
}

static void print_help(const char *prog) {
    printf("Usage:\n");
    printf("  %s [options] URL...\n", prog);
    printf("  %s download [options] URL...\n", prog);
    printf("  %s info URL\n", prog);
    printf("  %s formats URL\n", prog);
    printf("  %s list\n", prog);
    printf("  %s status [ID]\n", prog);
    printf("  %s cancel ID\n", prog);
    printf("  %s remove ID\n", prog);
    printf("  %s history\n", prog);
    printf("  %s config\n", prog);
    printf("  %s tui\n\n", prog);

    printf("Options:\n");
    printf("  -f, --format FORMAT       Specify video format (e.g. best, 22, bestvideo+bestaudio)\n");
    printf("  -a, --mp3                 Download audio and convert to MP3 (saved to ~/Music)\n");
    printf("  -o, --output NAME         Output filename or template\n");
    printf("  -d, --directory DIR       Download destination directory\n");
    printf("      --playlist            Enable playlist downloading\n");
    printf("      --no-playlist         Disable playlist downloading (default)\n");
    printf("      --overwrite           Overwrite existing files\n");
    printf("      --max-concurrent N    Maximum concurrent downloads (default: 3)\n");
    printf("  -N, --concurrent-fragments N Number of parallel download fragments (default: 16)\n");
    printf("      --retry COUNT         Number of retries on error (default: 3)\n");
    printf("      --timeout SECONDS     Process timeout in seconds\n");
    printf("      --cookies FILE        Pass a Netscape cookie file to yt-dlp (for YouTube sign-in)\n");
    printf("      --cookies-from-browser BROWSER\n");
    printf("                            Load cookies from a browser (e.g. chrome, firefox)\n");
    printf("  -j, --json                Output in JSON format\n");
    printf("  -q, --quiet               Suppress informational output\n");
    printf("  -V, --verbose             Verbose debug logging\n");
    printf("  -c, --config PATH         Path to custom configuration file\n");
    printf("  -v, --version             Show version\n");
    printf("  -h, --help                Show this help message\n");
}

int yp_cli_parse(int argc, char **argv, struct yp_cli_opts *opts) {
    if (!opts) return -1;
    memset(opts, 0, sizeof(*opts));
    opts->cmd = YP_CMD_DOWNLOAD;
    opts->max_concurrent = -1;
    opts->retry_count = -1;
    opts->timeout_sec = 0;
    opts->concurrent_fragments = -1;

    static struct option long_options[] = {
        {"help",           no_argument,       0, 'h'},
        {"version",        no_argument,       0, 'v'},
        {"quiet",          no_argument,       0, 'q'},
        {"verbose",        no_argument,       0, 'V'},
        {"json",           no_argument,       0, 'j'},
        {"config",         required_argument, 0, 'c'},
        {"format",         required_argument, 0, 'f'},
        {"output",         required_argument, 0, 'o'},
        {"directory",      required_argument, 0, 'd'},
        {"overwrite",      no_argument,       0, 1001},
        {"playlist",       no_argument,       0, 1002},
        {"no-playlist",    no_argument,       0, 1003},
        {"max-concurrent", required_argument, 0, 1004},
        {"retry",          required_argument, 0, 1005},
        {"timeout",        required_argument, 0, 1006},
        {"concurrent-fragments", required_argument, 0, 'N'},
        {"mp3",            no_argument,       0, 'a'},
        {"cookies",        required_argument, 0, 1007},
        {"cookies-from-browser", required_argument, 0, 1008},
        {0, 0, 0, 0}
    };

    // First check if first positional arg is a known subcommand
    int opt_start = 1;
    if (argc > 1 && argv[1][0] != '-') {
        const char *cmd_str = argv[1];
        if (strcmp(cmd_str, "download") == 0) { opts->cmd = YP_CMD_DOWNLOAD; opt_start = 2; }
        else if (strcmp(cmd_str, "info") == 0) { opts->cmd = YP_CMD_INFO; opt_start = 2; }
        else if (strcmp(cmd_str, "formats") == 0) { opts->cmd = YP_CMD_FORMATS; opt_start = 2; }
        else if (strcmp(cmd_str, "list") == 0) { opts->cmd = YP_CMD_LIST; opt_start = 2; }
        else if (strcmp(cmd_str, "status") == 0) { opts->cmd = YP_CMD_STATUS; opt_start = 2; }
        else if (strcmp(cmd_str, "cancel") == 0) { opts->cmd = YP_CMD_CANCEL; opt_start = 2; }
        else if (strcmp(cmd_str, "remove") == 0) { opts->cmd = YP_CMD_REMOVE; opt_start = 2; }
        else if (strcmp(cmd_str, "history") == 0) { opts->cmd = YP_CMD_HISTORY; opt_start = 2; }
        else if (strcmp(cmd_str, "config") == 0) { opts->cmd = YP_CMD_CONFIG; opt_start = 2; }
        else if (strcmp(cmd_str, "tui") == 0) { opts->cmd = YP_CMD_TUI; opt_start = 2; }
        else if (strcmp(cmd_str, "help") == 0) { opts->cmd = YP_CMD_HELP; return 0; }
        else if (strcmp(cmd_str, "version") == 0) { opts->cmd = YP_CMD_VERSION; return 0; }
    }

    optind = opt_start;
    while (1) {
        int opt = getopt_long(argc, argv, "hvqVjac:f:o:d:N:", long_options, NULL);
        if (opt == -1) break;

        switch (opt) {
            case 'h': opts->cmd = YP_CMD_HELP; return 0;
            case 'v': opts->cmd = YP_CMD_VERSION; return 0;
            case 'q': opts->quiet = true; break;
            case 'V': opts->verbose = true; break;
            case 'j': opts->json_output = true; break;
            case 'c': yp_strlcpy(opts->config_path, optarg, sizeof(opts->config_path)); break;
            case 'f': yp_strlcpy(opts->custom_format, optarg, sizeof(opts->custom_format)); break;
            case 'o': yp_strlcpy(opts->output_filename, optarg, sizeof(opts->output_filename)); break;
            case 'd': yp_strlcpy(opts->output_dir, optarg, sizeof(opts->output_dir)); break;
            case 'N': opts->concurrent_fragments = atoi(optarg); break;
            case 'a': opts->audio_mp3 = true; break;
            case 1001: opts->overwrite = true; break;
            case 1002: opts->playlist = true; break;
            case 1003: opts->playlist = false; break;
            case 1004: opts->max_concurrent = atoi(optarg); break;
            case 1005: opts->retry_count = atoi(optarg); break;
            case 1006: opts->timeout_sec = atoi(optarg); break;
            case 1007: yp_strlcpy(opts->cookies_file, optarg, sizeof(opts->cookies_file)); break;
            case 1008: yp_strlcpy(opts->cookies_from_browser, optarg, sizeof(opts->cookies_from_browser)); break;
            default: return -1;
        }
    }

    // Process remaining positional arguments
    while (optind < argc) {
        const char *arg = argv[optind++];
        if (opts->cmd == YP_CMD_CANCEL || opts->cmd == YP_CMD_REMOVE || opts->cmd == YP_CMD_STATUS) {
            if (opts->target_id[0] == '\0') {
                yp_strlcpy(opts->target_id, arg, sizeof(opts->target_id));
                continue;
            }
        }

        // Collect URLs
        size_t ncnt = opts->url_count + 1;
        char **nu = realloc(opts->urls, ncnt * sizeof(char *));
        if (nu) {
            opts->urls = nu;
            opts->urls[opts->url_count++] = strdup(arg);
        }
    }

    return 0;
}

void yp_cli_free_opts(struct yp_cli_opts *opts) {
    if (!opts) return;
    for (size_t i = 0; i < opts->url_count; i++) {
        free(opts->urls[i]);
    }
    free(opts->urls);
    opts->urls = NULL;
    opts->url_count = 0;
}

static void progress_callback(struct yp_task *task, const struct yp_progress *prog, void *userdata) {
    bool *quiet = (bool *)userdata;
    if (quiet && *quiet) return;

    // Draw compact CLI progress line
    char size_buf[96] = "";
    if (prog->downloaded_bytes >= 0 && prog->total_bytes > 0) {
        char d_str[32], t_str[32];
        yp_format_bytes(prog->downloaded_bytes, d_str, sizeof(d_str));
        yp_format_bytes(prog->total_bytes, t_str, sizeof(t_str));
        snprintf(size_buf, sizeof(size_buf), "[%s / %s]", d_str, t_str);
    }

    printf("\r[Task %u] %5.1f%% %-18s %-12s ETA: %-6s",
           task->id, prog->percent, size_buf, prog->speed, prog->eta);
    fflush(stdout);
}

static int run_info(const struct yp_cli_opts *opts, const struct yp_config *cfg) {
    if (opts->url_count == 0) {
        fprintf(stderr, "Error: URL required for 'info' command\n");
        return 1;
    }

    char resolved[512];
    if (yp_backend_detect(cfg->ytdlp_path, resolved, sizeof(resolved), NULL, 0) != 0) {
        fprintf(stderr, "Error: yt-dlp executable not found at '%s'\n", cfg->ytdlp_path);
        return 1;
    }

    struct yp_media_info info;
    char err[512] = {0};
    if (yp_backend_inspect_ex(resolved, opts->urls[0], opts->playlist, cfg, &info, err, sizeof(err)) != 0) {
        fprintf(stderr, "Error inspecting URL: %s\n", err);
        return 1;
    }

    if (opts->json_output) {
        yp_json_val *root = yp_json_new_object();
        yp_json_object_add(root, "id", yp_json_new_string(info.id));
        yp_json_object_add(root, "title", yp_json_new_string(info.title));
        yp_json_object_add(root, "extractor", yp_json_new_string(info.extractor));
        yp_json_object_add(root, "webpage_url", yp_json_new_string(info.webpage_url));
        yp_json_object_add(root, "duration", yp_json_new_number(info.duration));
        yp_json_object_add(root, "thumbnail", yp_json_new_string(info.thumbnail));
        yp_json_object_add(root, "format_count", yp_json_new_number((double)info.format_count));

        char *jstr = yp_json_stringify(root);
        printf("%s\n", jstr);
        free(jstr);
        yp_json_free(root);
    } else {
        char dur_str[32];
        yp_format_duration(info.duration, dur_str, sizeof(dur_str));
        printf("Title:        %s\n", info.title);
        printf("ID:           %s\n", info.id);
        printf("Extractor:    %s\n", info.extractor);
        printf("Duration:     %s (%.1fs)\n", dur_str, info.duration);
        printf("URL:          %s\n", info.webpage_url);
        if (info.thumbnail[0]) printf("Thumbnail:    %s\n", info.thumbnail);
        printf("Formats:      %zu available\n", info.format_count);
    }

    yp_media_info_free(&info);
    return 0;
}

static int run_formats(const struct yp_cli_opts *opts, const struct yp_config *cfg) {
    if (opts->url_count == 0) {
        fprintf(stderr, "Error: URL required for 'formats' command\n");
        return 1;
    }

    char resolved[512];
    if (yp_backend_detect(cfg->ytdlp_path, resolved, sizeof(resolved), NULL, 0) != 0) {
        fprintf(stderr, "Error: yt-dlp executable not found at '%s'\n", cfg->ytdlp_path);
        return 1;
    }

    struct yp_media_info info;
    char err[512] = {0};
    if (yp_backend_inspect_ex(resolved, opts->urls[0], opts->playlist, cfg, &info, err, sizeof(err)) != 0) {
        fprintf(stderr, "Error inspecting formats: %s\n", err);
        return 1;
    }

    if (opts->json_output) {
        yp_json_val *arr = yp_json_new_array();
        for (size_t i = 0; i < info.format_count; i++) {
            struct yp_format *f = &info.formats[i];
            yp_json_val *fo = yp_json_new_object();
            yp_json_object_add(fo, "format_id", yp_json_new_string(f->id));
            yp_json_object_add(fo, "ext", yp_json_new_string(f->ext));
            yp_json_object_add(fo, "resolution", yp_json_new_string(f->resolution));
            yp_json_object_add(fo, "filesize", yp_json_new_number((double)f->filesize));
            yp_json_object_add(fo, "vcodec", yp_json_new_string(f->vcodec));
            yp_json_object_add(fo, "acodec", yp_json_new_string(f->acodec));
            yp_json_object_add(fo, "fps", yp_json_new_number(f->fps));
            yp_json_array_add(arr, fo);
        }
        char *jstr = yp_json_stringify(arr);
        printf("%s\n", jstr);
        free(jstr);
        yp_json_free(arr);
    } else {
        printf("Available formats for '%s':\n\n", info.title);
        printf("%-10s  %-6s  %-14s  %-12s  %-10s  %-10s  %s\n",
               "ID", "EXT", "RESOLUTION", "FILESIZE", "VCODEC", "ACODEC", "INFO");
        printf("------------------------------------------------------------------------------------\n");
        for (size_t i = 0; i < info.format_count; i++) {
            struct yp_format *f = &info.formats[i];
            char sz_buf[32];
            yp_format_bytes(f->filesize, sz_buf, sizeof(sz_buf));
            char type_info[64] = "";
            if (f->has_video && f->has_audio) yp_strlcpy(type_info, "video+audio", sizeof(type_info));
            else if (f->has_video) yp_strlcpy(type_info, "video only", sizeof(type_info));
            else if (f->has_audio) yp_strlcpy(type_info, "audio only", sizeof(type_info));

            printf("%-10s  %-6s  %-14s  %-12s  %-10.10s  %-10.10s  %s\n",
                   f->id, f->ext, f->resolution, sz_buf, f->vcodec, f->acodec, type_info);
        }
    }

    yp_media_info_free(&info);
    return 0;
}

static int run_download(const struct yp_cli_opts *opts, struct yp_config *cfg) {
    if (opts->url_count == 0) {
        fprintf(stderr, "Error: No URLs provided for download\n");
        return 1;
    }

    // Apply CLI overrides to config
    if (opts->max_concurrent > 0) cfg->max_concurrent = opts->max_concurrent;
    if (opts->retry_count >= 0) cfg->retry_count = opts->retry_count;
    if (opts->concurrent_fragments > 0) cfg->concurrent_fragments = opts->concurrent_fragments;
    if (opts->output_dir[0]) yp_strlcpy(cfg->download_dir, opts->output_dir, sizeof(cfg->download_dir));
    if (opts->custom_format[0]) yp_strlcpy(cfg->default_format, opts->custom_format, sizeof(cfg->default_format));

    // Initialize queue and pool
    struct yp_queue queue;
    if (yp_queue_init(&queue) != 0) {
        fprintf(stderr, "Error initializing task queue\n");
        return 1;
    }

    // Add tasks
    const char *dl_format = opts->custom_format[0] ? opts->custom_format :
                            (opts->audio_mp3 ? YP_DEFAULT_AUDIO_FORMAT : cfg->default_format);
    for (size_t i = 0; i < opts->url_count; i++) {
        yp_queue_add_task(&queue,
                          opts->urls[i],
                          dl_format,
                          cfg->download_dir,
                          opts->output_filename,
                          opts->playlist,
                          opts->overwrite || cfg->overwrite,
                          cfg->retry_count,
                          cfg->retry_delay,
                          opts->audio_mp3);
    }

    struct yp_pool pool;
    bool quiet = opts->quiet || opts->json_output;
    if (yp_pool_start(&pool, &queue, cfg, (size_t)cfg->max_concurrent, progress_callback, &quiet) != 0) {
        fprintf(stderr, "Error starting download pool\n");
        yp_queue_destroy(&queue);
        return 1;
    }

    if (!quiet) {
        printf("Enqueued %zu task(s). Starting downloads (concurrent limit: %d)...\n",
               opts->url_count, cfg->max_concurrent);
    }

    // Wait until all downloads complete
    yp_queue_wait_all(&queue);
    yp_pool_stop(&pool);

    if (!quiet) {
        printf("\n\nAll tasks completed.\n");
    }

    // Save state and append history
    struct yp_task *snapshot = NULL;
    size_t count = yp_queue_snapshot(&queue, &snapshot);

    char state_path[512];
    yp_storage_get_default_path(state_path, sizeof(state_path));
    yp_storage_save_tasks(state_path, snapshot, count);

    for (size_t i = 0; i < count; i++) {
        if (snapshot[i].state == YP_STATE_COMPLETED) {
            yp_storage_append_history(NULL, &snapshot[i]);
        }
    }

    if (opts->json_output) {
        yp_json_val *arr = yp_json_new_array();
        for (size_t i = 0; i < count; i++) {
            struct yp_task *t = &snapshot[i];
            yp_json_val *to = yp_json_new_object();
            yp_json_object_add(to, "id", yp_json_new_number(t->id));
            yp_json_object_add(to, "state", yp_json_new_string(yp_state_to_string(t->state)));
            yp_json_object_add(to, "title", yp_json_new_string(t->title));
            yp_json_object_add(to, "url", yp_json_new_string(t->url));
            yp_json_object_add(to, "progress", yp_json_new_number(t->progress_percent));
            yp_json_object_add(to, "error", yp_json_new_string(t->error_msg));
            yp_json_array_add(arr, to);
        }
        char *jstr = yp_json_stringify(arr);
        printf("%s\n", jstr);
        free(jstr);
        yp_json_free(arr);
    } else {
        printf("%-6s  %-12s  %-8s  %-35s\n", "ID", "STATUS", "PROGRESS", "TITLE");
        printf("------------------------------------------------------------------------------------\n");
        for (size_t i = 0; i < count; i++) {
            struct yp_task *t = &snapshot[i];
            char prog_str[16];
            snprintf(prog_str, sizeof(prog_str), "%.1f%%", t->progress_percent);
            char short_title[36];
            yp_strlcpy(short_title, t->title, sizeof(short_title));
            printf("%-6u  %-12s  %-8s  %-35s\n", t->id, yp_state_to_string(t->state), prog_str, short_title);
            if (t->state == YP_STATE_FAILED && t->error_msg[0]) {
                printf("       Error: %s\n", t->error_msg);
            }
        }
    }

    free(snapshot);
    yp_queue_destroy(&queue);
    return 0;
}

static int run_list_or_status(const struct yp_cli_opts *opts) {
    char state_path[512];
    yp_storage_get_default_path(state_path, sizeof(state_path));

    struct yp_task *tasks = NULL;
    size_t count = 0;
    if (yp_storage_load_tasks(state_path, &tasks, &count) != 0 || count == 0) {
        if (opts->json_output) printf("[]\n");
        else printf("No active or saved tasks.\n");
        return 0;
    }

    uint32_t filter_id = opts->target_id[0] ? (uint32_t)atoi(opts->target_id) : 0;

    if (opts->json_output) {
        yp_json_val *arr = yp_json_new_array();
        for (size_t i = 0; i < count; i++) {
            struct yp_task *t = &tasks[i];
            if (filter_id > 0 && t->id != filter_id) continue;

            yp_json_val *to = yp_json_new_object();
            yp_json_object_add(to, "id", yp_json_new_number(t->id));
            yp_json_object_add(to, "state", yp_json_new_string(yp_state_to_string(t->state)));
            yp_json_object_add(to, "title", yp_json_new_string(t->title));
            yp_json_object_add(to, "url", yp_json_new_string(t->url));
            yp_json_object_add(to, "format", yp_json_new_string(t->selected_format));
            yp_json_object_add(to, "progress", yp_json_new_number(t->progress_percent));
            yp_json_object_add(to, "output_dir", yp_json_new_string(t->output_dir));
            yp_json_object_add(to, "error", yp_json_new_string(t->error_msg));
            yp_json_array_add(arr, to);
        }
        char *jstr = yp_json_stringify(arr);
        printf("%s\n", jstr);
        free(jstr);
        yp_json_free(arr);
    } else {
        printf("%-6s  %-12s  %-8s  %-12s  %-35s\n", "ID", "STATUS", "PROGRESS", "FORMAT", "TITLE");
        printf("------------------------------------------------------------------------------------\n");
        for (size_t i = 0; i < count; i++) {
            struct yp_task *t = &tasks[i];
            if (filter_id > 0 && t->id != filter_id) continue;

            char prog_str[16];
            snprintf(prog_str, sizeof(prog_str), "%.1f%%", t->progress_percent);
            char short_title[36];
            yp_strlcpy(short_title, t->title, sizeof(short_title));
            printf("%-6u  %-12s  %-8s  %-12.12s  %-35s\n",
                   t->id, yp_state_to_string(t->state), prog_str,
                   t->selected_format[0] ? t->selected_format : "default", short_title);
            if (filter_id > 0) {
                printf("  URL:        %s\n", t->url);
                printf("  Output:     %s/%s\n", t->output_dir, t->output_filename[0] ? t->output_filename : "(default)");
                if (t->error_msg[0]) printf("  Error:      %s\n", t->error_msg);
            }
        }
    }

    free(tasks);
    return 0;
}

static int run_cancel_or_remove(const struct yp_cli_opts *opts, bool is_remove) {
    if (opts->target_id[0] == '\0') {
        fprintf(stderr, "Error: Task ID required for %s\n", is_remove ? "remove" : "cancel");
        return 1;
    }
    uint32_t id = (uint32_t)atoi(opts->target_id);

    char state_path[512];
    yp_storage_get_default_path(state_path, sizeof(state_path));

    struct yp_task *tasks = NULL;
    size_t count = 0;
    if (yp_storage_load_tasks(state_path, &tasks, &count) != 0 || count == 0) {
        fprintf(stderr, "No tasks found.\n");
        return 1;
    }

    bool found = false;
    if (is_remove) {
        size_t new_count = 0;
        for (size_t i = 0; i < count; i++) {
            if (tasks[i].id == id) {
                found = true;
            } else {
                tasks[new_count++] = tasks[i];
            }
        }
        if (found) {
            yp_storage_save_tasks(state_path, tasks, new_count);
            printf("Task %u removed.\n", id);
        }
    } else {
        for (size_t i = 0; i < count; i++) {
            if (tasks[i].id == id) {
                yp_task_set_state(&tasks[i], YP_STATE_CANCELLED);
                found = true;
                break;
            }
        }
        if (found) {
            yp_storage_save_tasks(state_path, tasks, count);
            printf("Task %u marked cancelled.\n", id);
        }
    }

    free(tasks);
    if (!found) {
        fprintf(stderr, "Task ID %u not found.\n", id);
        return 1;
    }
    return 0;
}

int yp_cli_run(const struct yp_cli_opts *opts, struct yp_config *cfg) {
    if (!opts || !cfg) return 1;

    if (opts->cookies_file[0]) {
        yp_strlcpy(cfg->cookies_file, opts->cookies_file, sizeof(cfg->cookies_file));
    }
    if (opts->cookies_from_browser[0]) {
        yp_strlcpy(cfg->cookies_from_browser, opts->cookies_from_browser, sizeof(cfg->cookies_from_browser));
    }

    switch (opts->cmd) {
        case YP_CMD_HELP:
            print_help(YP_APP_NAME);
            return 0;
        case YP_CMD_VERSION:
            print_version();
            return 0;
        case YP_CMD_CONFIG:
            yp_config_print(cfg);
            return 0;
        case YP_CMD_INFO:
            return run_info(opts, cfg);
        case YP_CMD_FORMATS:
            return run_formats(opts, cfg);
        case YP_CMD_DOWNLOAD:
            return run_download(opts, cfg);
        case YP_CMD_LIST:
        case YP_CMD_STATUS:
            return run_list_or_status(opts);
        case YP_CMD_CANCEL:
            return run_cancel_or_remove(opts, false);
        case YP_CMD_REMOVE:
            return run_cancel_or_remove(opts, true);
        case YP_CMD_HISTORY:
            return yp_storage_print_history(NULL, opts->json_output);
        case YP_CMD_TUI:
            // TUI will be invoked from main if ncurses is enabled
            return 0;
        default:
            print_help(YP_APP_NAME);
            return 1;
    }
}
