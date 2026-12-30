#define _POSIX_C_SOURCE 200809L
#include "yp_process.h"
#include "yp_util.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int yp_process_spawn(const char *const argv[], struct yp_subprocess *proc, bool pipe_stdout, bool pipe_stderr) {
    if (!argv || !argv[0] || !proc) return -1;
    proc->pid = -1;
    proc->stdout_fd = -1;
    proc->stderr_fd = -1;

    int out_pipe[2] = { -1, -1 };
    int err_pipe[2] = { -1, -1 };

    if (pipe_stdout && pipe(out_pipe) < 0) return -1;
    if (pipe_stderr && pipe(err_pipe) < 0) {
        if (out_pipe[0] >= 0) { close(out_pipe[0]); close(out_pipe[1]); }
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        if (out_pipe[0] >= 0) { close(out_pipe[0]); close(out_pipe[1]); }
        if (err_pipe[0] >= 0) { close(err_pipe[0]); close(err_pipe[1]); }
        return -1;
    }

    if (pid == 0) {
        // Child process
        // Set new process group so signals to -pid propagate to all children
        setpgid(0, 0);

        // Reset signal masks and handlers
        sigset_t set;
        sigemptyset(&set);
        sigprocmask(SIG_SETMASK, &set, NULL);
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        signal(SIGPIPE, SIG_DFL);

        // Redirect stdin from /dev/null
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            close(devnull);
        }

        if (pipe_stdout) {
            close(out_pipe[0]);
            dup2(out_pipe[1], STDOUT_FILENO);
            close(out_pipe[1]);
        }
        if (pipe_stderr) {
            close(err_pipe[0]);
            dup2(err_pipe[1], STDERR_FILENO);
            close(err_pipe[1]);
        }

        // Close any other inherited descriptors above STDERR
        for (int fd = 3; fd < 256; fd++) {
            close(fd);
        }

        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }

    // Parent process
    if (pipe_stdout) {
        close(out_pipe[1]);
        set_nonblocking(out_pipe[0]);
        proc->stdout_fd = out_pipe[0];
    }
    if (pipe_stderr) {
        close(err_pipe[1]);
        set_nonblocking(err_pipe[0]);
        proc->stderr_fd = err_pipe[0];
    }
    proc->pid = pid;
    return 0;
}

void yp_process_close_fds(struct yp_subprocess *proc) {
    if (!proc) return;
    if (proc->stdout_fd >= 0) {
        close(proc->stdout_fd);
        proc->stdout_fd = -1;
    }
    if (proc->stderr_fd >= 0) {
        close(proc->stderr_fd);
        proc->stderr_fd = -1;
    }
}

int yp_process_wait(pid_t pid, int *exit_code) {
    if (pid <= 0) return -1;
    int status = 0;
    while (1) {
        pid_t ret = waitpid(pid, &status, 0);
        if (ret == -1) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (WIFEXITED(status)) {
            if (exit_code) *exit_code = WEXITSTATUS(status);
            return 0;
        }
        if (WIFSIGNALED(status)) {
            if (exit_code) *exit_code = 128 + WTERMSIG(status);
            return 0;
        }
        return -1;
    }
}

int yp_process_terminate(pid_t pid, int grace_period_ms) {
    if (pid <= 0) return 0;

    // Send SIGTERM to process group
    kill(-pid, SIGTERM);

    int elapsed = 0;
    const int step_ms = 20;
    while (elapsed < grace_period_ms) {
        int status;
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) return 0; // successfully terminated
        if (r == -1 && errno == ECHILD) return 0;

        struct timespec ts = { .tv_sec = 0, .tv_nsec = step_ms * 1000000L };
        nanosleep(&ts, NULL);
        elapsed += step_ms;
    }

    // Force kill process group if not dead
    kill(-pid, SIGKILL);
    int status;
    waitpid(pid, &status, 0);
    return 0;
}

typedef struct {
    char buf[4096];
    size_t len;
} line_parser_t;

static void feed_lines(line_parser_t *lp, const char *data, size_t sz, yp_line_cb cb, void *user) {
    for (size_t i = 0; i < sz; i++) {
        char c = data[i];
        if (c == '\n' || c == '\r') {
            if (lp->len > 0) {
                lp->buf[lp->len] = '\0';
                if (cb) cb(lp->buf, user);
                lp->len = 0;
            }
        } else {
            if (lp->len + 1 < sizeof(lp->buf)) {
                lp->buf[lp->len++] = c;
            } else {
                // Buffer full, flush line
                lp->buf[lp->len] = '\0';
                if (cb) cb(lp->buf, user);
                lp->len = 0;
                lp->buf[lp->len++] = c;
            }
        }
    }
}

int yp_process_stream_lines(struct yp_subprocess *proc, yp_line_cb stdout_cb, void *stdout_user, yp_line_cb stderr_cb, void *stderr_user, int timeout_sec, volatile bool *cancel_flag) {
    if (!proc || proc->pid <= 0) return -1;

    line_parser_t out_lp = { .len = 0 };
    line_parser_t err_lp = { .len = 0 };

    struct pollfd pfd[2];
    int64_t start_ms = yp_time_ms();
    int64_t timeout_ms = (int64_t)timeout_sec * 1000;

    while (1) {
        if (cancel_flag && *cancel_flag) {
            yp_process_terminate(proc->pid, 1000);
            yp_process_close_fds(proc);
            return -2; // Cancelled
        }

        if (timeout_sec > 0 && (yp_time_ms() - start_ms) > timeout_ms) {
            yp_process_terminate(proc->pid, 500);
            yp_process_close_fds(proc);
            return -3; // Timed out
        }

        int nfds = 0;
        int out_idx = -1;
        int err_idx = -1;

        if (proc->stdout_fd >= 0) {
            out_idx = nfds;
            pfd[nfds].fd = proc->stdout_fd;
            pfd[nfds].events = POLLIN;
            pfd[nfds].revents = 0;
            nfds++;
        }
        if (proc->stderr_fd >= 0) {
            err_idx = nfds;
            pfd[nfds].fd = proc->stderr_fd;
            pfd[nfds].events = POLLIN;
            pfd[nfds].revents = 0;
            nfds++;
        }

        if (nfds == 0) {
            // Both pipes closed
            break;
        }

        int ret = poll(pfd, nfds, 100);
        if (ret < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (out_idx >= 0 && (pfd[out_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            char chunk[2048];
            ssize_t n = read(proc->stdout_fd, chunk, sizeof(chunk));
            if (n > 0) {
                feed_lines(&out_lp, chunk, (size_t)n, stdout_cb, stdout_user);
            } else if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(proc->stdout_fd);
                proc->stdout_fd = -1;
            }
        }

        if (err_idx >= 0 && (pfd[err_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            char chunk[2048];
            ssize_t n = read(proc->stderr_fd, chunk, sizeof(chunk));
            if (n > 0) {
                feed_lines(&err_lp, chunk, (size_t)n, stderr_cb, stderr_user);
            } else if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(proc->stderr_fd);
                proc->stderr_fd = -1;
            }
        }
    }

    if (out_lp.len > 0) {
        out_lp.buf[out_lp.len] = '\0';
        if (stdout_cb) stdout_cb(out_lp.buf, stdout_user);
    }
    if (err_lp.len > 0) {
        err_lp.buf[err_lp.len] = '\0';
        if (stderr_cb) stderr_cb(err_lp.buf, stderr_user);
    }

    yp_process_close_fds(proc);
    return 0;
}

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} buf_accum_t;

static void append_accum(buf_accum_t *ba, const char *data, size_t sz) {
    if (!data || sz == 0) return;
    if (ba->len + sz + 1 >= ba->cap) {
        size_t ncap = (ba->cap ? ba->cap * 2 : 4096);
        while (ba->len + sz + 1 >= ncap) ncap *= 2;
        char *nb = realloc(ba->buf, ncap);
        if (!nb) return;
        ba->buf = nb;
        ba->cap = ncap;
    }
    memcpy(ba->buf + ba->len, data, sz);
    ba->len += sz;
    ba->buf[ba->len] = '\0';
}

int yp_process_run_sync(const char *const argv[], char **out_stdout, char **out_stderr, int *exit_code, int timeout_sec) {
    if (!argv || !argv[0]) return -1;

    struct yp_subprocess proc;
    if (yp_process_spawn(argv, &proc, out_stdout != NULL, out_stderr != NULL) < 0) {
        return -1;
    }

    buf_accum_t out_acc = {0};
    buf_accum_t err_acc = {0};

    struct pollfd pfd[2];
    int64_t start_ms = yp_time_ms();
    int64_t timeout_ms = (int64_t)timeout_sec * 1000;

    while (1) {
        if (timeout_sec > 0 && (yp_time_ms() - start_ms) > timeout_ms) {
            yp_process_terminate(proc.pid, 500);
            yp_process_close_fds(&proc);
            free(out_acc.buf);
            free(err_acc.buf);
            return -3;
        }

        int nfds = 0;
        int o_idx = -1;
        int e_idx = -1;
        if (proc.stdout_fd >= 0) {
            o_idx = nfds;
            pfd[nfds].fd = proc.stdout_fd;
            pfd[nfds].events = POLLIN;
            pfd[nfds].revents = 0;
            nfds++;
        }
        if (proc.stderr_fd >= 0) {
            e_idx = nfds;
            pfd[nfds].fd = proc.stderr_fd;
            pfd[nfds].events = POLLIN;
            pfd[nfds].revents = 0;
            nfds++;
        }

        if (nfds == 0) break;

        int ret = poll(pfd, nfds, 100);
        if (ret < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (o_idx >= 0 && (pfd[o_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            char chunk[4096];
            ssize_t n = read(proc.stdout_fd, chunk, sizeof(chunk));
            if (n > 0) {
                append_accum(&out_acc, chunk, (size_t)n);
            } else if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(proc.stdout_fd);
                proc.stdout_fd = -1;
            }
        }

        if (e_idx >= 0 && (pfd[e_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            char chunk[4096];
            ssize_t n = read(proc.stderr_fd, chunk, sizeof(chunk));
            if (n > 0) {
                append_accum(&err_acc, chunk, (size_t)n);
            } else if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(proc.stderr_fd);
                proc.stderr_fd = -1;
            }
        }
    }

    yp_process_close_fds(&proc);
    int wait_res = yp_process_wait(proc.pid, exit_code);

    if (out_stdout) {
        *out_stdout = out_acc.buf ? out_acc.buf : strdup("");
    } else {
        free(out_acc.buf);
    }

    if (out_stderr) {
        *out_stderr = err_acc.buf ? err_acc.buf : strdup("");
    } else {
        free(err_acc.buf);
    }

    return wait_res;
}
