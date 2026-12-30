# YP Architecture Specification

## 1. Overview
YP is a lightweight, Unix-style universal video downloader written in C11. It operates with a CLI-first architecture and an optional interactive ncursesw TUI. Media extraction and downloading are delegated to `yt-dlp` as an external subprocess backend.

```
                    +-----------------------+
                    |    Frontends (Main)   |
                    |  - CLI Parser         |
                    |  - ncursesw TUI       |
                    +-----------+-----------+
                                |
                    +-----------v-----------+
                    |    Application Core   |
                    |  - State Engine       |
                    |  - Task Queue         |
                    |  - Configuration      |
                    |  - Atomic Storage     |
                    +-----------+-----------+
                                |
                    +-----------v-----------+
                    |  pthread Worker Pool  |
                    |  (max_concurrent)     |
                    +-----------+-----------+
                                |
                    +-----------v-----------+
                    |    Backend Adapter    |
                    |  - Process Manager    |
                    |  - fork / execv (argv)|
                    |  - Pipe line stream   |
                    +-----------+-----------+
                                |
                    +-----------v-----------+
                    |   yt-dlp / ffmpeg     |
                    +-----------------------+
```

## 2. Core Components

### A. State Engine (`yp_types.h`, `yp_util.c`)
Defines strict, validated task states:
- `QUEUED`: Enqueued, waiting for worker assignment.
- `INSPECTING`: Metadata querying via backend JSON dump.
- `READY`: Metadata populated, prepared for execution.
- `DOWNLOADING`: Transfer active, real-time progress parsed.
- `PAUSED`: Transfer stopped gracefully, `.part` file preserved.
- `RETRYING`: Transient error, waiting for retry delay.
- `FINALIZING`: Media stream merging or conversion.
- `COMPLETED`: Download finished successfully.
- `FAILED`: Terminal error after all retries exhausted.
- `CANCELLED`: User-aborted task.

Arbitrary state transitions are rejected.

### B. Process Management (`yp_process.h`, `yp_process.c`)
- Uses direct `fork()` and `execvp()`. Never invokes shell strings or `system()`.
- Arguments passed as typed `argv` arrays to prevent command injection.
- Isolates child processes in dedicated process groups via `setpgid(0, 0)` so `kill(-pid, SIGTERM)` cleanly propagates to all descendant processes.
- Non-blocking pipe polling with `poll()` prevents buffer deadlocks on stdout and stderr.
- Assembles lines across `\n` and `\r` boundaries for real-time progress parsing.

### C. Task Queue & Worker Pool (`yp_queue.h`, `yp_worker.h`)
- Thread-safe ring buffer synchronized with `pthread_mutex_t` and `pthread_cond_t`.
- Worker pool bounded by `max_concurrent`.
- Workers never interact with ncurses or terminal directly.
- UI queries task states via thread-safe atomic snapshots (`yp_queue_snapshot`).

### D. JSON & Storage Subsystem (`yp_json.h`, `yp_storage.h`)
- Zero-dependency DOM JSON parser and generator.
- Versioned task persistence (`~/.local/share/yp/tasks.json`).
- Atomic metadata updates: writes to temporary file with PID suffix, calls `fsync()`, and atomically renames.
- Crash recovery: detects tasks in `DOWNLOADING` or `INSPECTING` state upon reboot and marks them `PAUSED`.
- Append-only tab-separated history log (`~/.local/share/yp/history.tsv`).
