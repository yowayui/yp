# YP — Universal Video Downloader

A lightweight, Unix-style universal video downloader with CLI and TUI interfaces, written in C11.

YP combines a native POSIX core with `yt-dlp` as an external video extraction and downloading engine. It features concurrent task scheduling, real-time progress visualization, atomic persistence, interrupted download recovery, format discovery, and an interactive ncurses dashboard.

---

## Features

- **Strict C11 Core**: Application logic, queue scheduling, and process supervision owned entirely by native C code.
- **Robust Subprocess Manager**: Executes backend processes directly via `fork`/`execvp` and typed `argv` arrays. No `system()` calls or shell interpolation.
- **Process Group Isolation**: Spawns children with `setpgid(0, 0)` so task cancellation kills all descendant processes cleanly.
- **Concurrent Worker Pool**: Bounded pthread worker pool with mutex and condition variable synchronization.
- **Machine-Readable Progress Tracking**: Uses structured `--progress-template` output from `yt-dlp` for accurate percent, size, rate, and ETA calculation.
- **Task State Machine**: Validates transitions between 10 states: `QUEUED`, `INSPECTING`, `READY`, `DOWNLOADING`, `PAUSED`, `RETRYING`, `FINALIZING`, `COMPLETED`, `FAILED`, `CANCELLED`.
- **Atomic Persistence & Recovery**: Stores task records and history in versioned JSON format with crash recovery (marks interrupted downloads `PAUSED`).
- **Interactive TUI Dashboard**: Full ncursesw interface with keyboard navigation, progress bars, and modal dialogs.
- **Rich CLI Interface**: Subcommands, flags, human-readable tables, and raw JSON output for shell scripting.

---

## Architecture & Dependencies

### Runtime Dependencies
- Linux (Debian, Devuan, Ubuntu, Arch Linux, Fedora, Alpine)
- `yt-dlp` (2023.03.04+)
- `ffmpeg` (optional, for post-processing and media remuxing)

### Build Dependencies
- GCC 4.9+ or Clang 3.8+
- GNU Make 4.0+
- POSIX Threads (`libpthread`)
- Standard Math Library (`libm`)
- `libncursesw` (optional; CLI can build without it via `ENABLE_TUI=0`)

---

## Installation & Building

### 1. Install Dependencies

**Debian / Devuan / Ubuntu:**
```bash
sudo apt update
sudo apt install build-essential libncurses-dev yt-dlp ffmpeg
```

**Arch Linux:**
```bash
sudo pacman -S base-devel ncurses yt-dlp ffmpeg
```

**Fedora:**
```bash
sudo dnf install gcc make ncurses-devel yt-dlp ffmpeg
```

### 2. Compile

```bash
# Optimized release build
make release

# Debug build
make debug

# Run test suite
make test

# Run test suite with AddressSanitizer & UndefinedBehaviorSanitizer
make clean && make test ASAN=1

# CLI-only build (no ncurses needed)
make ENABLE_TUI=0
```

### 3. Install to System
```bash
sudo make install
```
Installs executable to `/usr/local/bin/yp` and documentation to `/usr/local/share/doc/yp`.

---

## Usage Examples

### Download Media
```bash
# Quick download using default format
yp https://www.youtube.com/watch?v=dQw4w9WgXcQ

# Explicit download command with custom directory and filename
yp download -d ~/Videos -o "favorite.mp4" https://example.com/video.mp4

# Batch download multiple URLs concurrently
yp download --max-concurrent 4 URL1 URL2 URL3

# Force format selection
yp -f 22 https://example.com/video.mp4
yp -f "bestvideo+bestaudio/best" https://example.com/video.mp4
```

### Inspect Metadata & Formats
```bash
# Print formatted video information
yp info https://example.com/video.mp4

# Output video metadata as JSON
yp info -j https://example.com/video.mp4

# Discover all available audio and video streams
yp formats https://example.com/video.mp4
```

### Task Management
```bash
# List all active and persisted tasks
yp list

# Show detailed status of task ID 1
yp status 1

# Cancel an in-progress or queued task
yp cancel 1

# Remove a task from history
yp remove 1

# Display download history
yp history
```

### Configuration
```bash
# Print current configuration
yp config
```
Configuration file is located at `~/.config/yp/config`.

---

## Interactive TUI Dashboard

Launch the TUI interface with:
```bash
yp tui
```

### Keyboard Controls
| Key | Action |
|---|---|
| `A` | **Add URL**: Prompt modal to enqueue a new video download. |
| `I` | **Inspect**: Inspect metadata of selected task. |
| `F` | **Select Format**: Discover and choose video format stream. |
| `P` | **Pause**: Pause download and preserve partial `.part` chunks. |
| `R` | **Resume**: Resume paused download. |
| `C` | **Cancel**: Abort and terminate backend process group. |
| `D` | **Remove**: Delete task from list. |
| `Enter` | **Details**: View full task metadata modal. |
| `J` / `K` | **Navigate**: Move selection cursor up / down. |
| `Q` | **Quit**: Stop worker pool, persist state, and exit. |

---

## Known Limitations

1. **Backend Dependency**: YP relies on an externally installed `yt-dlp` executable. If missing, YP reports an error and will not attempt fallback scrapers.
2. **Streaming Protocol Resumption**: Resumption depends on HTTP range requests supported by the target server and `yt-dlp`. Live streams cannot be paused and resumed in-place.
3. **DRM & Access Restrictions**: YP does not circumvent DRM, access controls, or login paywalls.

---

## Responsible Usage & Legal Notice

YP is designed solely for archiving publicly available media where you have authorization to do so. Respect the terms of service of source platforms and applicable copyright laws.

---

## Contributing

1. Adhere to strict C11.
2. Avoid unnecessary dependencies.
3. Ensure all tests pass under AddressSanitizer (`make test ASAN=1`).
4. Follow Unix design principles: write small, focused modules.
