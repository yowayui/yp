# YP CLI Reference

## Synopsis
```bash
yp [options] URL...
yp download [options] URL...
yp info URL
yp formats URL
yp list
yp status [ID]
yp cancel ID
yp remove ID
yp history
yp config
yp tui
```

## Subcommands
| Command | Description |
|---|---|
| `yp URL...` | Enqueue and download one or more URLs (default action). |
| `yp download URL...` | Explicit download command for multiple URLs. |
| `yp info URL` | Extract video title, duration, extractor, and metadata. |
| `yp formats URL` | Discover and display available video/audio formats. |
| `yp list` | List all tracked and active tasks. |
| `yp status [ID]` | Display status summary or detailed info for a task. |
| `yp cancel ID` | Abort a queued or in-progress download. |
| `yp remove ID` | Remove a task record from storage. |
| `yp history` | Display completed download history. |
| `yp config` | Display current active configuration settings. |
| `yp tui` | Launch the interactive ncursesw terminal dashboard. |

## Options
| Flag | Description |
|---|---|
| `-f, --format FORMAT` | Format selection string (e.g. `best`, `22`, `bestvideo+bestaudio`). |
| `-o, --output NAME` | Output filename or yt-dlp naming template. |
| `-d, --directory DIR` | Destination directory (expands `~`). |
| `-N, --concurrent-fragments N` | Parallel fragment connections (default: 16). |
| `--playlist` | Download entire playlist if URL points to one. |
| `--no-playlist` | Download only the single video (default). |
| `--overwrite` | Overwrite existing files on disk. |
| `--max-concurrent N` | Max parallel downloads (default: 3). |
| `--retry COUNT` | Max retries per task on failure (default: 3). |
| `--timeout SECONDS` | Process timeout in seconds (0 = disabled). |
| `-j, --json` | Output machine-readable JSON to stdout. |
| `-q, --quiet` | Suppress progress output and non-critical messages. |
| `-V, --verbose` | Enable debug logging to stdout/stderr. |
| `-c, --config PATH` | Load custom configuration file. |
| `-v, --version` | Display program version. |
| `-h, --help` | Display help reference. |

## Exit Codes
- `0`: Success.
- `1`: Operational error (backend failure, invalid input, missing file).
- `2`: Command line syntax error.
