# yp

![yp](assets/banner.png)

Lightweight C11 universal video & audio downloader with CLI and ncurses TUI.
Native POSIX core, `yt-dlp` backend, minimal dependencies.

## Features

- Concurrent worker pool, parallel fragments, resume, retries, and persistent queue
- Audio download as MP3 (`-a` / `--mp3`); Spotify track links resolve to MP3 in `~/Music`
- YouTube bot-check fallback (`web_embedded`/`mweb` clients) and cookie support
- Format discovery, JSON output, history, and interactive TUI
- Strict C11, no shell interpolation, process-group isolation

## Build

```bash
make release        # optimized binary at bin/yp
make test           # run test suite
make test ASAN=1    # tests with ASan/UBSan
make ENABLE_TUI=0   # CLI-only build (no ncurses)
sudo make install
```

Build deps: GCC/Clang, GNU Make, pthread, libm, optional `libncursesw`.
Runtime deps: `yt-dlp`, `ffmpeg` (MP3/merge), `curl` (Spotify metadata).

## Usage

```bash
yp URL                               # download video (~/Videos)
yp -a URL                            # download audio as MP3 (~/Music)
yp https://open.spotify.com/track/... # Spotify track -> MP3 (~/Music)
yp -f 22 -d ~/Videos URL             # custom format and directory
yp -N 16 --max-concurrent 4 URL1 URL2
yp --cookies-from-browser chrome URL # YouTube sign-in (or --cookies FILE)
yp info URL | yp formats URL | yp list | yp history
yp tui
```

Config: `~/.config/yp/config`. More details in [docs/](docs/).

## TUI Keys

`A` add · `I` inspect · `F` format · `P` pause · `R` resume · `C` cancel · `D` remove · `Enter` details · `J/K` navigate · `Q` quit

## Legal

For archiving media you are authorized to download. Respect platform terms and copyright law. See [LICENSE](LICENSE).
