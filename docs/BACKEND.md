# YP Backend Integration Architecture

## 1. Role of yt-dlp
YP delegates website extraction, cryptographic decryption of public stream manifests, and chunked HTTP fetching to `yt-dlp`. YP strictly controls the execution lifecycle, concurrency, process supervision, progress capture, and user interface.

## 2. Process Invocation Model
Backend processes are never invoked through `/bin/sh` or `system()`. All executions use direct `fork()` and `execvp()` with statically constructed `argv` arrays.

### A. Metadata Extraction
```bash
yt-dlp -j --simulate [--yes-playlist|--no-playlist] -- <URL>
```
Output is read directly from stdout and parsed with YP's DOM JSON parser into a `struct yp_media_info` containing titles, durations, extractor names, and available video/audio format streams.

### B. Download Stream Execution
```bash
yt-dlp --newline --continue \
       --progress-template "download:YP_PROGRESS:%(progress._percent_str)s|%(progress._downloaded_bytes_str)s|%(progress._total_bytes_str)s|%(progress._speed_str)s|%(progress._eta_str)s|%(progress.status)s" \
       -f <FORMAT> \
       -P <DIRECTORY> \
       -o <FILENAME_TEMPLATE> \
       [--force-overwrites|--no-overwrites] \
       [--yes-playlist|--no-playlist] \
       --ffmpeg-location <FFMPEG_PATH> \
       -- <URL>
```

## 3. Real-time Progress Parsing
Progress updates are received over non-blocking pipes and scanned for the machine-readable prefix:
```
YP_PROGRESS:<percent>|<downloaded_bytes>|<total_bytes>|<speed>|<eta>|<status>
```
Example line:
```
YP_PROGRESS: 45.2%| 10.50MiB| 23.20MiB| 5.12MiB/s|00:02|downloading
```
YP parses percentages, sizes, download rates, and ETAs without relying on terminal escape sequences or ANSI cursor movements.

## 4. Signal Handling and Cancellation
Each child process is placed in a new process group (`setpgid(0, 0)`). Upon task cancellation or shutdown:
1. `kill(-pid, SIGTERM)` is issued to the entire process group.
2. The supervisor waits up to 1000ms for child termination.
3. If descendants remain alive, `kill(-pid, SIGKILL)` is sent.
4. Zombies are reaped immediately with `waitpid()`.

## 5. Resumption
Resumption uses `yt-dlp`'s `--continue` flag. When a download is paused or aborted, partial `.part` chunks remain on disk in the target directory. Resuming the task delegates resumption directly to the backend without redownloading previously transferred bytes.
