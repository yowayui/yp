#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE_EXTENDED 1
#include "yp_tui.h"
#include "yp_backend.h"
#include "yp_process.h"
#include "yp_queue.h"
#include "yp_storage.h"
#include "yp_util.h"
#include "yp_worker.h"
#include <curses.h>
#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define COLOR_PAIR_HEADER 1
#define COLOR_PAIR_SEL    2
#define COLOR_PAIR_OK     3
#define COLOR_PAIR_ACT    4
#define COLOR_PAIR_ERR    5
#define COLOR_PAIR_BAR    6

static volatile sig_atomic_t g_tui_resize = 0;

static void handle_winch(int sig) {
    (void)sig;
    g_tui_resize = 1;
}

static void draw_progress_bar(WINDOW *win, int y, int x, int width, double pct) {
    if (width <= 0) return;
    int filled = (int)((pct / 100.0) * width);
    if (filled > width) filled = width;
    if (filled < 0) filled = 0;

    mvwaddch(win, y, x, '[');
    wattron(win, COLOR_PAIR(COLOR_PAIR_BAR));
    for (int i = 0; i < filled; i++) {
        waddch(win, '=');
    }
    wattroff(win, COLOR_PAIR(COLOR_PAIR_BAR));
    for (int i = filled; i < width; i++) {
        waddch(win, ' ');
    }
    waddch(win, ']');
}

static void show_message_modal(const char *title, const char *msg) {
    int max_y, max_x;
    getmaxyx(stdscr, max_y, max_x);

    int win_h = 10;
    int win_w = 60;
    if (win_w > max_x - 4) win_w = max_x - 4;
    int win_y = (max_y - win_h) / 2;
    int win_x = (max_x - win_w) / 2;

    WINDOW *modal = newwin(win_h, win_w, win_y, win_x);
    box(modal, 0, 0);
    wattron(modal, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
    mvwprintw(modal, 0, 2, " %s ", title);
    wattroff(modal, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);

    mvwprintw(modal, 2, 2, "%.54s", msg);
    mvwprintw(modal, win_h - 2, (win_w - 20) / 2, "[Press any key]");
    wrefresh(modal);

    timeout(-1);
    getch();
    timeout(100);

    delwin(modal);
}

static bool input_dialog(const char *prompt, char *output, size_t max_len) {
    int max_y, max_x;
    getmaxyx(stdscr, max_y, max_x);

    int win_h = 7;
    int win_w = 70;
    if (win_w > max_x - 4) win_w = max_x - 4;
    int win_y = (max_y - win_h) / 2;
    int win_x = (max_x - win_w) / 2;

    WINDOW *win = newwin(win_h, win_w, win_y, win_x);
    keypad(win, TRUE);
    box(win, 0, 0);
    wattron(win, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
    mvwprintw(win, 0, 2, " %s ", prompt);
    wattroff(win, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);

    mvwprintw(win, win_h - 2, 2, "[Enter] Submit   [ESC] Cancel");
    curs_set(1);

    size_t len = 0;
    output[0] = '\0';
    bool confirmed = false;

    while (1) {
        // Draw input box
        mvwprintw(win, 2, 2, "> ");
        wclrtoeol(win);
        mvwaddch(win, 2, win_w - 1, ACS_VLINE);
        int display_w = win_w - 6;
        if ((int)len > display_w) {
            mvwprintw(win, 2, 4, "%.*s", display_w, output + (len - display_w));
        } else {
            mvwprintw(win, 2, 4, "%s", output);
        }
        wrefresh(win);

        int ch = wgetch(win);
        if (ch == 27) { // ESC
            confirmed = false;
            break;
        }
        if (ch == '\n' || ch == KEY_ENTER) {
            confirmed = (len > 0);
            break;
        }
        if (ch == KEY_BACKSPACE || ch == 127 || ch == '\b') {
            if (len > 0) {
                len--;
                output[len] = '\0';
            }
        } else if (isprint(ch) && len + 1 < max_len) {
            output[len++] = (char)ch;
            output[len] = '\0';
        }
    }

    curs_set(0);
    delwin(win);
    return confirmed;
}

static void show_details_modal(const struct yp_task *task) {
    if (!task) return;
    int max_y, max_x;
    getmaxyx(stdscr, max_y, max_x);

    int win_h = 16;
    int win_w = 76;
    if (win_w > max_x - 2) win_w = max_x - 2;
    int win_y = (max_y - win_h) / 2;
    int win_x = (max_x - win_w) / 2;

    WINDOW *modal = newwin(win_h, win_w, win_y, win_x);
    box(modal, 0, 0);
    wattron(modal, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
    mvwprintw(modal, 0, 2, " Task #%u Details ", task->id);
    wattroff(modal, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);

    char down_buf[32], tot_buf[32];
    yp_format_bytes(task->downloaded_bytes, down_buf, sizeof(down_buf));
    yp_format_bytes(task->total_bytes, tot_buf, sizeof(tot_buf));

    mvwprintw(modal, 2, 2,  "Title:       %.58s", task->title);
    mvwprintw(modal, 3, 2,  "Status:      %s", yp_state_to_string(task->state));
    mvwprintw(modal, 4, 2,  "URL:         %.58s", task->url);
    mvwprintw(modal, 5, 2,  "Extractor:   %s", task->extractor);
    mvwprintw(modal, 6, 2,  "Format:      %s", task->selected_format[0] ? task->selected_format : "(default)");
    mvwprintw(modal, 7, 2,  "Output Dir:  %.58s", task->output_dir);
    mvwprintw(modal, 8, 2,  "Output File: %.58s", task->output_filename[0] ? task->output_filename : "(auto)");
    mvwprintw(modal, 9, 2,  "Downloaded:  %s / %s (%.1f%%)", down_buf, tot_buf, task->progress_percent);
    mvwprintw(modal, 10, 2, "Speed / ETA: %s / %s", task->speed[0] ? task->speed : "--", task->eta[0] ? task->eta : "--");
    mvwprintw(modal, 11, 2, "Backend PID: %d", (int)task->backend_pid);
    if (task->error_msg[0]) {
        mvwprintw(modal, 12, 2, "Error:       %.58s", task->error_msg);
    }

    mvwprintw(modal, win_h - 2, (win_w - 24) / 2, "[Press any key to close]");
    wrefresh(modal);

    timeout(-1);
    getch();
    timeout(100);

    delwin(modal);
}

static void show_formats_modal(const char *backend_path, struct yp_task *task) {
    if (!task) return;
    int max_y, max_x;
    getmaxyx(stdscr, max_y, max_x);

    int win_h = max_y - 4;
    int win_w = max_x - 6;
    if (win_h < 12) win_h = 12;
    if (win_w < 60) win_w = 60;
    int win_y = (max_y - win_h) / 2;
    int win_x = (max_x - win_w) / 2;

    WINDOW *win = newwin(win_h, win_w, win_y, win_x);
    keypad(win, TRUE);
    box(win, 0, 0);
    wattron(win, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
    mvwprintw(win, 0, 2, " Format Discovery ");
    wattroff(win, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);

    mvwprintw(win, 2, 2, "Inspecting available formats for: %.50s...", task->url);
    wrefresh(win);

    struct yp_media_info info;
    char err[512] = {0};
    if (yp_backend_inspect(backend_path, task->url, task->is_playlist, &info, err, sizeof(err)) != 0) {
        mvwprintw(win, 4, 2, "Error discovering formats: %.50s", err);
        mvwprintw(win, win_h - 2, 2, "[Press any key]");
        wrefresh(win);
        timeout(-1);
        getch();
        timeout(100);
        delwin(win);
        return;
    }

    int sel = 0;
    int offset = 0;
    int list_h = win_h - 6;

    while (1) {
        werase(win);
        box(win, 0, 0);
        wattron(win, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
        mvwprintw(win, 0, 2, " Select Format for '%.40s' ", info.title);
        wattroff(win, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);

        mvwprintw(win, 1, 2, "%-8s %-5s %-12s %-10s %-8s %-8s %s",
                  "ID", "EXT", "RESOLUTION", "SIZE", "VCODEC", "ACODEC", "TYPE");
        mvwhline(win, 2, 1, ACS_HLINE, win_w - 2);

        for (int i = 0; i < list_h && (i + offset) < (int)info.format_count; i++) {
            int idx = i + offset;
            struct yp_format *fmt = &info.formats[idx];
            char sz[32];
            yp_format_bytes(fmt->filesize, sz, sizeof(sz));

            if (idx == sel) {
                wattron(win, COLOR_PAIR(COLOR_PAIR_SEL) | A_BOLD);
            }
            mvwprintw(win, 3 + i, 2, "%-8s %-5s %-12s %-10s %-8.8s %-8.8s %s",
                      fmt->id, fmt->ext, fmt->resolution, sz, fmt->vcodec, fmt->acodec,
                      (fmt->has_video && fmt->has_audio) ? "v+a" : (fmt->has_video ? "video" : "audio"));
            if (idx == sel) {
                wattroff(win, COLOR_PAIR(COLOR_PAIR_SEL) | A_BOLD);
            }
        }

        mvwprintw(win, win_h - 2, 2, "[J/K] Navigate   [Enter] Select Format   [ESC] Cancel");
        wrefresh(win);

        int ch = wgetch(win);
        if (ch == 27 || ch == 'q' || ch == 'Q') {
            break;
        }
        if (ch == KEY_UP || ch == 'k' || ch == 'K') {
            if (sel > 0) {
                sel--;
                if (sel < offset) offset = sel;
            }
        } else if (ch == KEY_DOWN || ch == 'j' || ch == 'J') {
            if (sel + 1 < (int)info.format_count) {
                sel++;
                if (sel >= offset + list_h) offset = sel - list_h + 1;
            }
        } else if (ch == '\n' || ch == KEY_ENTER) {
            if (info.format_count > 0 && sel < (int)info.format_count) {
                yp_strlcpy(task->selected_format, info.formats[sel].id, sizeof(task->selected_format));
                show_message_modal("Format Selected", info.formats[sel].id);
            }
            break;
        }
    }

    yp_media_info_free(&info);
    delwin(win);
}

int yp_tui_run(struct yp_config *cfg) {
    if (!cfg) return -1;

    // Detect backend
    char backend_path[512];
    if (yp_backend_detect(cfg->ytdlp_path, backend_path, sizeof(backend_path), NULL, 0) != 0) {
        fprintf(stderr, "Error: yt-dlp backend executable not found at '%s'\n", cfg->ytdlp_path);
        return 1;
    }

    // Initialize ncurses
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    timeout(100); // 100ms non-blocking getch

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_winch;
    sigaction(SIGWINCH, &sa, NULL);

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(COLOR_PAIR_HEADER, COLOR_CYAN, -1);
        init_pair(COLOR_PAIR_SEL,    COLOR_BLACK, COLOR_CYAN);
        init_pair(COLOR_PAIR_OK,     COLOR_GREEN, -1);
        init_pair(COLOR_PAIR_ACT,    COLOR_YELLOW, -1);
        init_pair(COLOR_PAIR_ERR,    COLOR_RED, -1);
        init_pair(COLOR_PAIR_BAR,    COLOR_GREEN, -1);
    }

    struct yp_queue queue;
    yp_queue_init(&queue);

    // Load saved tasks from persistence
    char state_path[512];
    yp_storage_get_default_path(state_path, sizeof(state_path));
    struct yp_task *saved_tasks = NULL;
    size_t saved_count = 0;
    if (yp_storage_load_tasks(state_path, &saved_tasks, &saved_count) == 0 && saved_count > 0) {
        for (size_t i = 0; i < saved_count; i++) {
            yp_queue_insert_task(&queue, &saved_tasks[i]);
        }
        free(saved_tasks);
    }

    // Start worker pool
    struct yp_pool pool;
    yp_pool_start(&pool, &queue, cfg, (size_t)cfg->max_concurrent, NULL, NULL);

    int sel_idx = 0;
    int scroll_offset = 0;
    bool running = true;

    while (running) {
        if (g_tui_resize) {
            g_tui_resize = 0;
            endwin();
            refresh();
        }

        int max_y, max_x;
        getmaxyx(stdscr, max_y, max_x);

        // Snapshot tasks for thread-safe UI rendering
        struct yp_task *tasks = NULL;
        size_t task_count = yp_queue_snapshot(&queue, &tasks);

        if (sel_idx >= (int)task_count && task_count > 0) sel_idx = (int)task_count - 1;
        if (sel_idx < 0) sel_idx = 0;

        werase(stdscr);

        // 1. Header Bar
        wattron(stdscr, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
        mvprintw(0, 0, " YP - UNIVERSAL VIDEO DOWNLOADER v%s", YP_VERSION);
        wattroff(stdscr, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
        mvprintw(0, max_x - 30, "Tasks: %zu | Max Active: %d", task_count, cfg->max_concurrent);

        // Column Headers
        wattron(stdscr, A_UNDERLINE);
        mvprintw(2, 1, "%-4s %-12s %-16s %-10s %-8s %-6s %s",
                 "ID", "STATUS", "PROGRESS", "SPEED", "ETA", "FMT", "TITLE");
        wattroff(stdscr, A_UNDERLINE);

        int list_height = max_y - 6;
        if (list_height < 1) list_height = 1;

        if (sel_idx < scroll_offset) scroll_offset = sel_idx;
        if (sel_idx >= scroll_offset + list_height) scroll_offset = sel_idx - list_height + 1;

        // 2. Task Rows
        for (int i = 0; i < list_height && (i + scroll_offset) < (int)task_count; i++) {
            int idx = i + scroll_offset;
            struct yp_task *t = &tasks[idx];
            int row = 3 + i;

            bool is_selected = (idx == sel_idx);
            if (is_selected) {
                wattron(stdscr, COLOR_PAIR(COLOR_PAIR_SEL) | A_BOLD);
                mvprintw(row, 0, ">");
            } else {
                mvprintw(row, 0, " ");
            }

            int color_status = COLOR_PAIR_OK;
            if (t->state == YP_STATE_DOWNLOADING || t->state == YP_STATE_INSPECTING || t->state == YP_STATE_RETRYING) {
                color_status = COLOR_PAIR_ACT;
            } else if (t->state == YP_STATE_FAILED || t->state == YP_STATE_CANCELLED) {
                color_status = COLOR_PAIR_ERR;
            }

            mvprintw(row, 1, "%-4u", t->id);

            wattron(stdscr, COLOR_PAIR(color_status));
            mvprintw(row, 6, "%-12s", yp_state_to_string(t->state));
            wattroff(stdscr, COLOR_PAIR(color_status));

            // Progress bar
            char pct_str[16];
            snprintf(pct_str, sizeof(pct_str), "%5.1f%%", t->progress_percent);
            mvprintw(row, 19, "%-7s", pct_str);
            draw_progress_bar(stdscr, row, 27, 8, t->progress_percent);

            mvprintw(row, 38, "%-10.10s", t->speed[0] ? t->speed : "--");
            mvprintw(row, 49, "%-8.8s", t->eta[0] ? t->eta : "--");
            mvprintw(row, 58, "%-6.6s", t->selected_format[0] ? t->selected_format : "auto");

            int title_width = max_x - 66;
            if (title_width > 0) {
                mvprintw(row, 65, "%-.*s", title_width, t->title);
            }

            if (is_selected) {
                wattroff(stdscr, COLOR_PAIR(COLOR_PAIR_SEL) | A_BOLD);
            }
        }

        // 3. Footer / Help Bar
        mvhline(max_y - 2, 0, ACS_HLINE, max_x);
        wattron(stdscr, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);
        mvprintw(max_y - 1, 1,
                 "[A]dd  [I]nspect  [F]ormat  [P]ause  [R]esume  [C]ancel  [D]el  [Enter]Detail  [Q]uit");
        wattroff(stdscr, COLOR_PAIR(COLOR_PAIR_HEADER) | A_BOLD);

        wrefresh(stdscr);

        // Input handling
        int ch = getch();
        if (ch == 'q' || ch == 'Q') {
            running = false;
        } else if (ch == KEY_DOWN || ch == 'j' || ch == 'J') {
            if (sel_idx + 1 < (int)task_count) sel_idx++;
        } else if (ch == KEY_UP || ch == 'k' || ch == 'K') {
            if (sel_idx > 0) sel_idx--;
        } else if (ch == 'a' || ch == 'A') {
            char input_url[1024];
            if (input_dialog("Add Media URL", input_url, sizeof(input_url))) {
                yp_queue_add_task(&queue, input_url, cfg->default_format, cfg->download_dir, "", false, cfg->overwrite, cfg->retry_count, cfg->retry_delay, false);
            }
        } else if (ch == 'p' || ch == 'P') {
            if (task_count > 0 && sel_idx < (int)task_count) {
                yp_queue_pause(&queue, tasks[sel_idx].id);
            }
        } else if (ch == 'r' || ch == 'R') {
            if (task_count > 0 && sel_idx < (int)task_count) {
                yp_queue_resume(&queue, tasks[sel_idx].id);
            }
        } else if (ch == 'c' || ch == 'C') {
            if (task_count > 0 && sel_idx < (int)task_count) {
                yp_queue_cancel(&queue, tasks[sel_idx].id);
            }
        } else if (ch == 'd' || ch == 'D') {
            if (task_count > 0 && sel_idx < (int)task_count) {
                yp_queue_remove(&queue, tasks[sel_idx].id);
            }
        } else if (ch == '\n' || ch == KEY_ENTER) {
            if (task_count > 0 && sel_idx < (int)task_count) {
                show_details_modal(&tasks[sel_idx]);
            }
        } else if (ch == 'i' || ch == 'I') {
            if (task_count > 0 && sel_idx < (int)task_count) {
                struct yp_media_info info;
                char err[512] = {0};
                if (yp_backend_inspect(backend_path, tasks[sel_idx].url, tasks[sel_idx].is_playlist, &info, err, sizeof(err)) == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Title: %.35s | Duration: %.0fs | Extractor: %s",
                             info.title, info.duration, info.extractor);
                    show_message_modal("Video Inspection", msg);
                    yp_media_info_free(&info);
                } else {
                    show_message_modal("Inspection Error", err[0] ? err : "Failed to inspect URL");
                }
            }
        } else if (ch == 'f' || ch == 'F') {
            if (task_count > 0 && sel_idx < (int)task_count) {
                yp_queue_lock(&queue);
                struct yp_task *live_task = yp_queue_find_unlocked(&queue, tasks[sel_idx].id);
                yp_queue_unlock(&queue);
                if (live_task) {
                    show_formats_modal(backend_path, live_task);
                }
            }
        }

        free(tasks);
    }

    // Stop pool and save state
    yp_pool_stop(&pool);

    struct yp_task *final_tasks = NULL;
    size_t final_cnt = yp_queue_snapshot(&queue, &final_tasks);
    yp_storage_save_tasks(state_path, final_tasks, final_cnt);
    free(final_tasks);

    yp_queue_destroy(&queue);

    endwin();
    return 0;
}
