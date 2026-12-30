#ifndef YP_TYPES_H
#define YP_TYPES_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include <time.h>

#define YP_VERSION "1.0.0"
#define YP_APP_NAME "yp"
#define YP_DEFAULT_MAX_CONCURRENT 3
#define YP_DEFAULT_RETRY_COUNT 3
#define YP_DEFAULT_RETRY_DELAY 5
#define YP_DEFAULT_REFRESH_RATE 5
#define YP_DEFAULT_CONCURRENT_FRAGMENTS 16
#define YP_DEFAULT_FORMAT "bestvideo[vcodec^=avc]+bestaudio[ext=m4a]/bestvideo[ext=mp4]+bestaudio[ext=m4a]/best[ext=mp4]/bestvideo+bestaudio/best"
#define YP_DEFAULT_AUDIO_FORMAT "bestaudio[ext=m4a]/bestaudio/best"

enum yp_task_state {
    YP_STATE_QUEUED = 0,
    YP_STATE_INSPECTING,
    YP_STATE_READY,
    YP_STATE_DOWNLOADING,
    YP_STATE_PAUSED,
    YP_STATE_RETRYING,
    YP_STATE_FINALIZING,
    YP_STATE_COMPLETED,
    YP_STATE_FAILED,
    YP_STATE_CANCELLED
};

struct yp_format {
    char id[64];
    char ext[32];
    char resolution[64];
    char vcodec[64];
    char acodec[64];
    int64_t filesize;
    int width;
    int height;
    double fps;
    double tbr;
    bool has_video;
    bool has_audio;
};

struct yp_media_info {
    char id[256];
    char title[512];
    char extractor[128];
    char webpage_url[1024];
    char thumbnail[1024];
    double duration;
    bool is_playlist;
    int playlist_count;
    struct yp_format *formats;
    size_t format_count;
};

struct yp_progress {
    double percent;
    int64_t downloaded_bytes;
    int64_t total_bytes;
    char speed[64];
    char eta[64];
    char status[64];
    char title[512];
};

struct yp_task {
    uint32_t id;
    char url[1024];
    char title[512];
    char extractor[128];
    char selected_format[128];
    char output_dir[512];
    char output_filename[512];
    double progress_percent;
    int64_t downloaded_bytes;
    int64_t total_bytes;
    char speed[64];
    char eta[64];
    enum yp_task_state state;
    pid_t backend_pid;
    time_t created_at;
    time_t completed_at;
    char error_msg[512];
    int retry_count;
    int max_retries;
    int retry_delay;
    bool overwrite;
    bool is_playlist;
    bool audio_mp3;
    bool cancel_requested;
    bool pause_requested;
};

struct yp_config {
    char download_dir[512];
    int max_concurrent;
    bool overwrite;
    char ytdlp_path[512];
    char ffmpeg_path[512];
    char cookies_file[512];
    char cookies_from_browser[128];
    char default_format[128];
    int retry_count;
    int retry_delay;
    int concurrent_fragments;
    int refresh_rate;
    bool show_speed;
    bool show_eta;
    char config_file[512];
};

typedef void (*yp_progress_cb)(struct yp_task *task, const struct yp_progress *prog, void *userdata);

const char *yp_state_to_string(enum yp_task_state state);
enum yp_task_state yp_state_from_string(const char *str);
bool yp_is_valid_transition(enum yp_task_state from, enum yp_task_state to);
bool yp_task_set_state(struct yp_task *task, enum yp_task_state new_state);

#endif /* YP_TYPES_H */
