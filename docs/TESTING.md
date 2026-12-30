# YP Testing Architecture and Results

## Test Framework
YP uses a lightweight, self-contained, assert-based test harness (`tests/test_util.h`) with zero third-party dependencies, adhering strictly to the Unix philosophy.

## Test Suites

1. `tests/test_json.c`:
   - Validates JSON primitive parsing (strings, numbers, floats, booleans, nulls).
   - Validates array and nested object retrieval.
   - Validates stringification and Unicode escape handling.

2. `tests/test_config.c`:
   - Validates default configuration values.
   - Validates INI file parser and serializer.
   - Validates path expansion (`~` to `$HOME`).

3. `tests/test_queue.c`:
   - Validates state transitions across the 10 task states.
   - Rejects invalid transitions (e.g. COMPLETED -> QUEUED).
   - Validates queue operations: enqueue, pop, pause, resume, cancel, remove.

4. `tests/test_process.c`:
   - Validates synchronous child execution with pipe capture.
   - Validates real-time line streaming across `\n` and `\r`.
   - Validates zombie process reaping and exit status decoding.

5. `tests/test_backend.c`:
   - Validates `yt-dlp` executable detection in PATH and version retrieval.
   - Validates machine-readable progress line parser (`YP_PROGRESS:...`).
   - Validates human-readable byte unit conversions.

6. `tests/test_storage.c`:
   - Validates atomic metadata storage with `.tmp` and `rename()`.
   - Validates interrupted task detection and recovery (`DOWNLOADING` -> `PAUSED`).

7. `tests/test_cli.c`:
   - Validates command line arguments, flags, and subcommand parsing.
   - Validates multiple URL batching.

8. `tests/test_integration.c`:
   - Validates backend error handling on non-existent binaries.
   - Validates invalid URL inspection rejection.
   - Validates multi-task queue scheduling, cancellation, and worker pool termination.

## Running Tests

Standard test run:
```bash
make test
```

AddressSanitizer and UndefinedBehaviorSanitizer run:
```bash
make clean && make test ASAN=1
```
All suites run with zero leaks, buffer overflows, or undefined behavior.
