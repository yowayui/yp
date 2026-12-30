# YP Configuration Guide

## Configuration File Location
YP reads its configuration from:
```
~/.config/yp/config
```
Or from the path specified by the `-c` / `--config` option. If the file does not exist, sensible defaults are initialized and written automatically on first launch.

## File Format
The configuration file uses standard INI syntax:

```ini
# YP Configuration File

[general]
download_dir = ~/Videos
max_concurrent = 3
overwrite = false

[backend]
ytdlp_path = yt-dlp
ffmpeg_path = ffmpeg

[download]
format = bestvideo[vcodec^=avc]+bestaudio[ext=m4a]/bestvideo[ext=mp4]+bestaudio[ext=m4a]/best[ext=mp4]/bestvideo+bestaudio/best
retry_count = 3
retry_delay = 5
concurrent_fragments = 16

[ui]
refresh_rate = 5
show_speed = true
show_eta = true
```

## Directives

### `[general]`
- `download_dir` *(string)*: Destination path for downloaded files. Supports `~` home directory expansion.
- `max_concurrent` *(integer)*: Maximum number of worker threads executing downloads simultaneously. Range: 1 to 32.
- `overwrite` *(boolean)*: If `true`, existing target files will be overwritten. Default: `false`.

### `[backend]`
- `ytdlp_path` *(string)*: Path to the `yt-dlp` executable. Can be an absolute path or binary name resolved from `PATH`.
- `ffmpeg_path` *(string)*: Path to `ffmpeg` for post-processing and media remuxing.

### `[download]`
- `format` *(string)*: Default format selector passed to `yt-dlp -f`.
- `concurrent_fragments` *(integer)*: Number of parallel fragments to download simultaneously (`yt-dlp -N`). Default: 16.
- `retry_count` *(integer)*: Number of automatic retries before marking a task `FAILED`. Default: 3.
- `retry_delay` *(integer)*: Seconds to wait between retry attempts. Default: 5.

### `[ui]`
- `refresh_rate` *(integer)*: Refresh frequency (in ticks per second) for progress visualization. Default: 5.
- `show_speed` *(boolean)*: Toggle display of transfer speed in dashboard. Default: `true`.
- `show_eta` *(boolean)*: Toggle display of estimated time remaining. Default: `true`.
