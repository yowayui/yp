#ifndef YP_PROCESS_H
#define YP_PROCESS_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

struct yp_subprocess {
    pid_t pid;
    int stdout_fd;
    int stderr_fd;
};

typedef int (*yp_line_cb)(const char *line, void *userdata);

int yp_process_spawn(const char *const argv[], struct yp_subprocess *proc, bool pipe_stdout, bool pipe_stderr);
int yp_process_run_sync(const char *const argv[], char **out_stdout, char **out_stderr, int *exit_code, int timeout_sec);
int yp_process_stream_lines(struct yp_subprocess *proc, yp_line_cb stdout_cb, void *stdout_user, yp_line_cb stderr_cb, void *stderr_user, int timeout_sec, volatile bool *cancel_flag);
int yp_process_terminate(pid_t pid, int grace_period_ms);
int yp_process_wait(pid_t pid, int *exit_code);
void yp_process_close_fds(struct yp_subprocess *proc);

#endif /* YP_PROCESS_H */
