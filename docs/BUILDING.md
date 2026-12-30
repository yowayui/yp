# Building and Installing YP

## System Requirements
- Linux kernel 3.2+
- GCC 4.9+ or Clang 3.8+
- GNU Make 4.0+
- POSIX threads (`libpthread`)
- Standard math library (`libm`)
- `yt-dlp` (runtime backend)

### Optional Dependencies
- `libncursesw` (for interactive TUI dashboard)
- `ffmpeg` (for video and audio stream post-processing)

## Installation of Dependencies

### Debian / Devuan / Ubuntu
```bash
sudo apt update
sudo apt install build-essential libncurses-dev yt-dlp ffmpeg
```

### Arch Linux
```bash
sudo pacman -S base-devel ncurses yt-dlp ffmpeg
```

### Fedora
```bash
sudo dnf install gcc make ncurses-devel yt-dlp ffmpeg
```

## Compilation

### Release Build (Default)
Optimized with `-O2`:
```bash
make release
```

### Debug Build
Compiled with debug symbols (`-g -O0 -DYP_DEBUG`):
```bash
make debug
```

### Sanitizer Build
Compiled with AddressSanitizer and UndefinedBehaviorSanitizer:
```bash
make clean && make test ASAN=1
```

### CLI-Only Build (No ncursesw)
To build on minimal servers without curses:
```bash
make ENABLE_TUI=0
```

## Installation
By default installs to `/usr/local/bin`:
```bash
sudo make install
```
Custom prefix:
```bash
make install PREFIX=/usr DESTDIR=/tmp/pkg
```

## Uninstallation
```bash
sudo make uninstall
```
