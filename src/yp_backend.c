#define _POSIX_C_SOURCE 200809L
#include "yp_backend.h"
#include "yp_json.h"
#include "yp_process.h"
#include "yp_util.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

int yp_backend_detect(const char *custom_path, char *resolved_path, size_t size, char *version, size_t ver_size) {
    if (!resolved_path || size == 0) return -1;

    const char *target = (custom_path && *custom_path) ? custom_path : "yt-dlp";
    if (yp_find_executable(target, resolved_path, size) != 0) {
        return -1;
    }

    if (version && ver_size > 0) {
        const char *const argv[] = { resolved_path, "--version", NULL };
        char *out = NULL;
        char *err = NULL;
        int exit_code = 0;
        int res = yp_process_run_sync(argv, &out, &err, &exit_code, 5);
        if (res == 0 && exit_code == 0 && out) {
            yp_strlcpy(version, yp_trim(out), ver_size);
        } else {
            yp_strlcpy(version, "unknown", ver_size);
        }
        free(out);
        free(err);
    }

    return 0;
}

void yp_media_info_free(struct yp_media_info *info) {
    if (!info) return;
    free(info->formats);
    info->formats = NULL;
    info->format_count = 0;
}

// Fallback YouTube player clients for when the default clients hit a bot check,
// a reload loop, or return no downloadable formats (e.g. SABR-only experiments).
#define YP_YOUTUBE_FALLBACK_CLIENTS "youtube:player_client=web_embedded,mweb"

static bool is_youtube_target(const char *url) {
    if (!url) return false;
    return strstr(url, "youtube.com") != NULL ||
           strstr(url, "youtu.be") != NULL ||
           strstr(url, "youtube-nocookie.com") != NULL ||
           strstr(url, "ytsearch") != NULL;
}

static bool is_bot_check_error(const char *msg) {
    if (!msg || !*msg) return false;
    if (strstr(msg, "Sign in to confirm") && strstr(msg, "not a bot")) return true;
    if (strstr(msg, "page needs to be reloaded")) return true;
    if (strstr(msg, "Requested format is not available")) return true;
    return false;
}

static int inspect_attempt(const char *backend_path, const char *url, bool playlist,
                           const struct yp_config *cfg, bool fallback,
                           char **stdout_buf, char **stderr_buf, int *exit_code) {
    const char *argv[24];
    int argc = 0;

    argv[argc++] = backend_path;
    argv[argc++] = "-j";
    argv[argc++] = "--simulate";
    argv[argc++] = playlist ? "--yes-playlist" : "--no-playlist";
    if (cfg && cfg->cookies_file[0]) {
        argv[argc++] = "--cookies";
        argv[argc++] = cfg->cookies_file;
    }
    if (cfg && cfg->cookies_from_browser[0]) {
        argv[argc++] = "--cookies-from-browser";
        argv[argc++] = cfg->cookies_from_browser;
    }
    if (fallback) {
        argv[argc++] = "--extractor-args";
        argv[argc++] = YP_YOUTUBE_FALLBACK_CLIENTS;
    }
    argv[argc++] = "--";
    argv[argc++] = url;
    argv[argc++] = NULL;

    *stdout_buf = NULL;
    *stderr_buf = NULL;
    *exit_code = 0;
    return yp_process_run_sync(argv, stdout_buf, stderr_buf, exit_code, 30);
}

int yp_backend_inspect(const char *backend_path, const char *url, bool playlist, struct yp_media_info *info, char *err_buf, size_t err_size) {
    return yp_backend_inspect_ex(backend_path, url, playlist, NULL, info, err_buf, err_size);
}

int yp_backend_inspect_ex(const char *backend_path, const char *url, bool playlist, const struct yp_config *cfg, struct yp_media_info *info, char *err_buf, size_t err_size) {
    if (!backend_path || !url || !info) return -1;
    memset(info, 0, sizeof(*info));

    char resolved_url[1024];
    const char *target_url = url;
    if (yp_backend_resolve_spotify(url, resolved_url, sizeof(resolved_url), NULL, 0) == 0) {
        target_url = resolved_url;
    }

    char *stdout_buf = NULL;
    char *stderr_buf = NULL;
    int exit_code = 0;

    int res = inspect_attempt(backend_path, target_url, playlist, cfg, false,
                              &stdout_buf, &stderr_buf, &exit_code);
    if ((res < 0 || exit_code != 0 || !stdout_buf || *stdout_buf == '\0') &&
        is_youtube_target(target_url) && is_bot_check_error(stderr_buf)) {
        free(stdout_buf);
        free(stderr_buf);
        res = inspect_attempt(backend_path, target_url, playlist, cfg, true,
                              &stdout_buf, &stderr_buf, &exit_code);
    }

    if (res < 0 || exit_code != 0 || !stdout_buf || *stdout_buf == '\0') {
        if (err_buf && err_size > 0) {
            if (stderr_buf && *stderr_buf) {
                yp_strlcpy(err_buf, yp_trim(stderr_buf), err_size);
            } else {
                snprintf(err_buf, err_size, "yt-dlp exited with code %d", exit_code);
            }
        }
        free(stdout_buf);
        free(stderr_buf);
        return -1;
    }

    // stdout may have multiple lines if playlist; parse first JSON object
    char json_err[256];
    char *first_newline = strchr(stdout_buf, '\n');
    if (first_newline) *first_newline = '\0';

    yp_json_val *root = yp_json_parse(stdout_buf, json_err, sizeof(json_err));
    if (!root || root->type != YP_JSON_OBJECT) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, err_size, "Failed to parse backend JSON: %s", json_err);
        }
        free(stdout_buf);
        free(stderr_buf);
        if (root) yp_json_free(root);
        return -1;
    }

    yp_strlcpy(info->id, yp_json_get_string(root, "id", "unknown"), sizeof(info->id));
    yp_strlcpy(info->title, yp_json_get_string(root, "title", "Untitled"), sizeof(info->title));
    yp_strlcpy(info->extractor, yp_json_get_string(root, "extractor_key",
               yp_json_get_string(root, "extractor", "generic")), sizeof(info->extractor));
    yp_strlcpy(info->webpage_url, yp_json_get_string(root, "webpage_url", url), sizeof(info->webpage_url));
    yp_strlcpy(info->thumbnail, yp_json_get_string(root, "thumbnail", ""), sizeof(info->thumbnail));
    info->duration = yp_json_get_number(root, "duration", 0.0);

    const char *type_str = yp_json_get_string(root, "_type", "video");
    info->is_playlist = (strcmp(type_str, "playlist") == 0) || playlist;

    // Parse formats
    yp_json_val *formats_val = yp_json_get(root, "formats");
    if (formats_val && formats_val->type == YP_JSON_ARRAY) {
        size_t count = yp_json_array_len(formats_val);
        info->formats = calloc(count, sizeof(struct yp_format));
        if (info->formats) {
            info->format_count = count;
            for (size_t i = 0; i < count; i++) {
                yp_json_val *fv = yp_json_array_get(formats_val, i);
                if (!fv || fv->type != YP_JSON_OBJECT) continue;

                struct yp_format *fmt = &info->formats[i];
                yp_strlcpy(fmt->id, yp_json_get_string(fv, "format_id", ""), sizeof(fmt->id));
                yp_strlcpy(fmt->ext, yp_json_get_string(fv, "ext", ""), sizeof(fmt->ext));
                yp_strlcpy(fmt->resolution, yp_json_get_string(fv, "resolution", ""), sizeof(fmt->resolution));
                yp_strlcpy(fmt->vcodec, yp_json_get_string(fv, "vcodec", "none"), sizeof(fmt->vcodec));
                yp_strlcpy(fmt->acodec, yp_json_get_string(fv, "acodec", "none"), sizeof(fmt->acodec));
                fmt->width = (int)yp_json_get_number(fv, "width", 0);
                fmt->height = (int)yp_json_get_number(fv, "height", 0);
                fmt->fps = yp_json_get_number(fv, "fps", 0.0);
                fmt->tbr = yp_json_get_number(fv, "tbr", 0.0);

                int64_t fsz = yp_json_get_int(fv, "filesize", -1);
                if (fsz < 0) fsz = yp_json_get_int(fv, "filesize_approx", -1);
                fmt->filesize = fsz;

                if (fmt->resolution[0] == '\0' && fmt->width > 0 && fmt->height > 0) {
                    snprintf(fmt->resolution, sizeof(fmt->resolution), "%dx%d", fmt->width, fmt->height);
                } else if (fmt->resolution[0] == '\0') {
                    yp_strlcpy(fmt->resolution, "audio only", sizeof(fmt->resolution));
                }

                fmt->has_video = (strcmp(fmt->vcodec, "none") != 0 && *fmt->vcodec != '\0');
                fmt->has_audio = (strcmp(fmt->acodec, "none") != 0 && *fmt->acodec != '\0');
            }
        }
    }

    yp_json_free(root);
    free(stdout_buf);
    free(stderr_buf);
    return 0;
}

static int64_t parse_size_str(const char *str) {
    if (!str || !*str || strcmp(str, "NA") == 0 || strcmp(str, "Unknown") == 0) return -1;
    char *endptr = NULL;
    double val = strtod(str, &endptr);
    if (endptr == str) return -1;
    while (*endptr && isspace((unsigned char)*endptr)) endptr++;

    double mult = 1.0;
    if (strcasecmp(endptr, "KiB") == 0 || strcasecmp(endptr, "KB") == 0) mult = 1024.0;
    else if (strcasecmp(endptr, "MiB") == 0 || strcasecmp(endptr, "MB") == 0) mult = 1024.0 * 1024.0;
    else if (strcasecmp(endptr, "GiB") == 0 || strcasecmp(endptr, "GB") == 0) mult = 1024.0 * 1024.0 * 1024.0;
    else if (strcasecmp(endptr, "TiB") == 0 || strcasecmp(endptr, "TB") == 0) mult = 1024.0 * 1024.0 * 1024.0 * 1024.0;

    return (int64_t)(val * mult);
}

int yp_backend_parse_progress_line(const char *line, struct yp_progress *prog) {
    if (!line || !prog) return -1;

    const char *prefix = "YP_PROGRESS:";
    const char *pos = strstr(line, prefix);
    if (!pos) return -1;
    pos += strlen(prefix);

    // Expected format: percent|downloaded|total|speed|eta|status
    // e.g.:  12.5%| 255.00KiB| 2.00MiB| 46.58MiB/s|00:00|downloading
    char copy[512];
    yp_strlcpy(copy, pos, sizeof(copy));

    char *tokens[7];
    char *saveptr = NULL;
    int idx = 0;
    char *tok = strtok_r(copy, "|", &saveptr);
    while (tok && idx < 7) {
        tokens[idx++] = yp_trim(tok);
        tok = strtok_r(NULL, "|", &saveptr);
    }

    if (idx < 5) return -1;

    // Percent
    char *pct_str = tokens[0];
    char *pct_sign = strchr(pct_str, '%');
    if (pct_sign) *pct_sign = '\0';
    prog->percent = strtod(pct_str, NULL);

    // Downloaded bytes
    prog->downloaded_bytes = parse_size_str(tokens[1]);

    // Total bytes
    prog->total_bytes = parse_size_str(tokens[2]);

    // Speed
    yp_strlcpy(prog->speed, tokens[3], sizeof(prog->speed));

    // ETA
    yp_strlcpy(prog->eta, tokens[4], sizeof(prog->eta));

    // Status
    if (idx >= 6) {
        yp_strlcpy(prog->status, tokens[5], sizeof(prog->status));
    } else {
        yp_strlcpy(prog->status, "downloading", sizeof(prog->status));
    }

    // Title (optional)
    if (idx >= 7 && tokens[6][0] != '\0') {
        yp_strlcpy(prog->title, tokens[6], sizeof(prog->title));
    }

    return 0;
}

struct dl_context {
    struct yp_task *task;
    yp_progress_cb cb;
    void *cb_data;
    char last_err[512];
};

static int on_dl_stdout(const char *line, void *userdata) {
    struct dl_context *ctx = (struct dl_context *)userdata;
    struct yp_progress prog;
    memset(&prog, 0, sizeof(prog));

    if (yp_backend_parse_progress_line(line, &prog) == 0) {
        ctx->task->progress_percent = prog.percent;
        if (prog.downloaded_bytes >= 0) ctx->task->downloaded_bytes = prog.downloaded_bytes;
        if (prog.total_bytes >= 0) ctx->task->total_bytes = prog.total_bytes;
        yp_strlcpy(ctx->task->speed, prog.speed, sizeof(ctx->task->speed));
        yp_strlcpy(ctx->task->eta, prog.eta, sizeof(ctx->task->eta));
        if (prog.title[0] != '\0' && (strcmp(ctx->task->title, "Fetching metadata...") == 0 || ctx->task->title[0] == '\0')) {
            yp_strlcpy(ctx->task->title, prog.title, sizeof(ctx->task->title));
        }

        if (ctx->cb) {
            ctx->cb(ctx->task, &prog, ctx->cb_data);
        }
    }
    return 0;
}

static int on_dl_stderr(const char *line, void *userdata) {
    struct dl_context *ctx = (struct dl_context *)userdata;
    if (strstr(line, "ERROR:")) {
        yp_strlcpy(ctx->last_err, line, sizeof(ctx->last_err));
        yp_strlcpy(ctx->task->error_msg, line, sizeof(ctx->task->error_msg));
    }
    return 0;
}

int yp_backend_resolve_spotify(const char *url, char *resolved_url, size_t url_size, char *title, size_t title_size) {
    if (!url || !*url) return -1;

    // ponytail: Single track URLs supported via embed metadata. Add album/playlist scraping when requested.
    const char *p = strstr(url, "/track/");
    if (p) {
        p += 7;
    } else {
        p = strstr(url, "spotify:track:");
        if (p) {
            p += 14;
        } else {
            return -1;
        }
    }

    char track_id[64] = {0};
    size_t i = 0;
    while (p[i] && (isalnum((unsigned char)p[i])) && i < sizeof(track_id) - 1) {
        track_id[i] = p[i];
        i++;
    }
    track_id[i] = '\0';
    if (i == 0) return -1;

    char embed_url[256];
    snprintf(embed_url, sizeof(embed_url), "https://open.spotify.com/embed/track/%s", track_id);

    char curl_path[512];
    if (yp_find_executable("curl", curl_path, sizeof(curl_path)) != 0) {
        return -1;
    }

    const char *argv[] = {
        curl_path,
        "-sL",
        "--max-time", "10",
        "-A", "Mozilla/5.0 (Windows NT 10.0; Win64; x64)",
        embed_url,
        NULL
    };

    char *out = NULL;
    char *err = NULL;
    int exit_code = 0;
    int res = yp_process_run_sync(argv, &out, &err, &exit_code, 10);
    if (res != 0 || exit_code != 0 || !out || *out == '\0') {
        free(out);
        free(err);
        return -1;
    }

    char song_title[512] = {0};
    const char *t_start = strstr(out, "<title");
    if (t_start) {
        const char *gt = strchr(t_start, '>');
        if (gt) {
            gt++;
            const char *t_end = strstr(gt, "</title>");
            if (t_end && t_end > gt) {
                size_t len = (size_t)(t_end - gt);
                if (len >= sizeof(song_title)) len = sizeof(song_title) - 1;
                memcpy(song_title, gt, len);
                song_title[len] = '\0';

                char *suf = strstr(song_title, " | Spotify");
                if (suf) *suf = '\0';
                suf = strstr(song_title, " - Spotify");
                if (suf) *suf = '\0';

                char *r = song_title, *w = song_title;
                while (*r) {
                    if (*r == '&') {
                        if (strncmp(r, "&amp;", 5) == 0) { *w++ = '&'; r += 5; }
                        else if (strncmp(r, "&#39;", 5) == 0) { *w++ = '\''; r += 5; }
                        else if (strncmp(r, "&#x27;", 6) == 0) { *w++ = '\''; r += 6; }
                        else if (strncmp(r, "&quot;", 6) == 0) { *w++ = '"'; r += 6; }
                        else if (strncmp(r, "&lt;", 4) == 0) { *w++ = '<'; r += 4; }
                        else if (strncmp(r, "&gt;", 4) == 0) { *w++ = '>'; r += 4; }
                        else { *w++ = *r++; }
                    } else {
                        *w++ = *r++;
                    }
                }
                *w = '\0';
                yp_trim(song_title);
            }
        }
    }

    free(out);
    free(err);

    if (song_title[0] == '\0') return -1;

    if (title && title_size > 0) {
        yp_strlcpy(title, song_title, title_size);
    }
    if (resolved_url && url_size > 0) {
        snprintf(resolved_url, url_size, "ytsearch1:%s", song_title);
    }
    return 0;
}

int yp_backend_download(const char *backend_path, const struct yp_config *cfg, struct yp_task *task, yp_progress_cb cb, void *cb_data) {
    if (!backend_path || !task) return -1;

    char resolved_url[1024];
    bool is_spotify = (strcmp(task->extractor, "spotify") == 0);
    if (yp_backend_resolve_spotify(task->url, resolved_url, sizeof(resolved_url), NULL, 0) == 0) {
        yp_strlcpy(task->url, resolved_url, sizeof(task->url));
        is_spotify = true;
    }

    bool convert_mp3 = is_spotify || task->audio_mp3;
    if (convert_mp3) {
        if (task->selected_format[0] == '\0' || strcmp(task->selected_format, YP_DEFAULT_FORMAT) == 0) {
            yp_strlcpy(task->selected_format, YP_DEFAULT_AUDIO_FORMAT, sizeof(task->selected_format));
        }
        char default_vids[512];
        yp_expand_path("~/Videos", default_vids, sizeof(default_vids));
        if (task->output_dir[0] == '\0' || strcmp(task->output_dir, default_vids) == 0) {
            yp_expand_path("~/Music", task->output_dir, sizeof(task->output_dir));
        }
    }

    char out_template[512];
    if (task->output_filename[0] != '\0') {
        yp_strlcpy(out_template, task->output_filename, sizeof(out_template));
    } else {
        yp_strlcpy(out_template, "%(title)s [%(id)s].%(ext)s", sizeof(out_template));
    }

    const char *format_arg = task->selected_format[0] ? task->selected_format :
                             (cfg && cfg->default_format[0] ? cfg->default_format : YP_DEFAULT_FORMAT);

    const char *out_dir = task->output_dir[0] ? task->output_dir :
                          (cfg && cfg->download_dir[0] ? cfg->download_dir : ".");

    yp_mkdir_p(out_dir);

    char frag_buf[16];
    int frags = (cfg && cfg->concurrent_fragments > 0) ? cfg->concurrent_fragments : YP_DEFAULT_CONCURRENT_FRAGMENTS;
    snprintf(frag_buf, sizeof(frag_buf), "%d", frags);

    // Resolve optional ffmpeg path once
    const char *ffmpeg_location = NULL;
    char resolved_ffmpeg[512] = "";
    if (cfg && cfg->ffmpeg_path[0]) {
        if (strchr(cfg->ffmpeg_path, '/')) {
            if (access(cfg->ffmpeg_path, X_OK) == 0) {
                ffmpeg_location = cfg->ffmpeg_path;
            }
        } else if (strcmp(cfg->ffmpeg_path, "ffmpeg") != 0) {
            if (yp_backend_detect(cfg->ffmpeg_path, resolved_ffmpeg, sizeof(resolved_ffmpeg), NULL, 0) == 0) {
                ffmpeg_location = resolved_ffmpeg;
            }
        }
    }

    bool used_fallback = false;
    while (1) {
        // Build argv
        const char *argv[64];
        int argc = 0;

        argv[argc++] = backend_path;
        argv[argc++] = "--newline";
        argv[argc++] = "--continue"; // Support resume
        argv[argc++] = "-N";
        argv[argc++] = frag_buf;
        argv[argc++] = "--http-chunk-size";
        argv[argc++] = "10M";
        argv[argc++] = "--fragment-retries";
        argv[argc++] = "10";
        argv[argc++] = "--progress-template";
        argv[argc++] = "download:YP_PROGRESS:%(progress._percent_str)s|%(progress._downloaded_bytes_str)s|%(progress._total_bytes_str)s|%(progress._speed_str)s|%(progress._eta_str)s|%(progress.status)s|%(info.title)s";

        if (cfg && cfg->cookies_file[0]) {
            argv[argc++] = "--cookies";
            argv[argc++] = cfg->cookies_file;
        }
        if (cfg && cfg->cookies_from_browser[0]) {
            argv[argc++] = "--cookies-from-browser";
            argv[argc++] = cfg->cookies_from_browser;
        }
        if (used_fallback) {
            argv[argc++] = "--extractor-args";
            argv[argc++] = YP_YOUTUBE_FALLBACK_CLIENTS;
        }

        argv[argc++] = "-f";
        argv[argc++] = format_arg;

        if (convert_mp3) {
            argv[argc++] = "-x";
            argv[argc++] = "--audio-format";
            argv[argc++] = "mp3";
        }

        argv[argc++] = "-P";
        argv[argc++] = out_dir;

        argv[argc++] = "-o";
        argv[argc++] = out_template;

        if (task->overwrite) {
            argv[argc++] = "--force-overwrites";
        } else {
            argv[argc++] = "--no-overwrites";
        }

        if (task->is_playlist) {
            argv[argc++] = "--yes-playlist";
        } else {
            argv[argc++] = "--no-playlist";
        }

        if (ffmpeg_location) {
            argv[argc++] = "--ffmpeg-location";
            argv[argc++] = ffmpeg_location;
        }

        argv[argc++] = "--";
        argv[argc++] = task->url;
        argv[argc++] = NULL;

        task->error_msg[0] = '\0';

        struct yp_subprocess proc;
        if (yp_process_spawn(argv, &proc, true, true) < 0) {
            yp_strlcpy(task->error_msg, "Failed to spawn yt-dlp backend process", sizeof(task->error_msg));
            yp_task_set_state(task, YP_STATE_FAILED);
            return -1;
        }

        task->backend_pid = proc.pid;
        yp_task_set_state(task, YP_STATE_DOWNLOADING);

        struct dl_context ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.task = task;
        ctx.cb = cb;
        ctx.cb_data = cb_data;

        int stream_res = yp_process_stream_lines(&proc, on_dl_stdout, &ctx, on_dl_stderr, &ctx, 0, &task->cancel_requested);

        int exit_code = 0;
        yp_process_wait(proc.pid, &exit_code);
        task->backend_pid = 0;

        if (task->cancel_requested) {
            yp_task_set_state(task, YP_STATE_CANCELLED);
            return -2;
        }

        if (task->pause_requested) {
            yp_task_set_state(task, YP_STATE_PAUSED);
            return 0;
        }

        if (stream_res == 0 && exit_code == 0) {
            task->progress_percent = 100.0;
            yp_task_set_state(task, YP_STATE_FINALIZING);
            yp_task_set_state(task, YP_STATE_COMPLETED);
            return 0;
        }

        if (!used_fallback && is_youtube_target(task->url) &&
            (is_bot_check_error(ctx.last_err) || is_bot_check_error(task->error_msg))) {
            used_fallback = true;
            task->error_msg[0] = '\0';
            task->progress_percent = 0.0;
            task->downloaded_bytes = 0;
            task->total_bytes = 0;
            task->speed[0] = '\0';
            task->eta[0] = '\0';
            yp_log(YP_LOG_INFO, "Task %u: YouTube client check failed, retrying with embedded player clients...", task->id);
            continue;
        }

        if (ctx.last_err[0] != '\0') {
            yp_strlcpy(task->error_msg, ctx.last_err, sizeof(task->error_msg));
        } else {
            snprintf(task->error_msg, sizeof(task->error_msg), "yt-dlp process returned exit code %d", exit_code);
        }

        yp_task_set_state(task, YP_STATE_FAILED);
        return -1;
    }
}
