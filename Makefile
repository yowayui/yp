CC ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -D_POSIX_C_SOURCE=200809L
CPPFLAGS += -Iinclude -Iinclude/compat
LDFLAGS ?=
LIBS = -lpthread -lm

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
DOCDIR ?= $(PREFIX)/share/doc/yp

# ASan / UBSan toggle
ifeq ($(ASAN),1)
    CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
    LDFLAGS += -fsanitize=address,undefined
    TEST_ENV = LD_PRELOAD=$(shell $(CC) -print-file-name=libasan.so 2>/dev/null)
else
    TEST_ENV =
endif

# TUI support toggle
ENABLE_TUI ?= 1

ifeq ($(ENABLE_TUI),0)
    CFLAGS += -DYP_NO_TUI
else
    CURSES_LIBS := $(shell pkg-config --libs ncursesw 2>/dev/null)
    ifeq ($(CURSES_LIBS),)
        CURSES_LIBS := $(shell echo "int main(){return 0;}" | $(CC) -x c - -o /dev/null -lncursesw 2>/dev/null && echo "-lncursesw" || (echo "int main(){return 0;}" | $(CC) -x c - -o /dev/null -l:libncursesw.so.6 -l:libtinfo.so.6 2>/dev/null && echo "-l:libncursesw.so.6 -l:libtinfo.so.6"))
    endif
    ifeq ($(CURSES_LIBS),)
        CURSES_LIBS := -l:libncursesw.so.6 -l:libtinfo.so.6
    endif
    LIBS += $(CURSES_LIBS)
endif

# Source and Object files
SRC_COMMON = src/yp_util.c \
             src/yp_json.c \
             src/yp_config.c \
             src/yp_process.c \
             src/yp_backend.c \
             src/yp_queue.c \
             src/yp_worker.c \
             src/yp_storage.c \
             src/yp_cli.c \
             src/yp_tui.c

SRC_MAIN = src/main.c
OBJ_COMMON = $(SRC_COMMON:.c=.o)
OBJ_MAIN = $(SRC_MAIN:.c=.o)

TARGET = bin/yp

TEST_SRCS = tests/test_json.c \
            tests/test_config.c \
            tests/test_queue.c \
            tests/test_process.c \
            tests/test_backend.c \
            tests/test_storage.c \
            tests/test_cli.c \
            tests/test_integration.c

TEST_BINS = $(TEST_SRCS:tests/%.c=bin/%)

.PHONY: all release debug test clean install uninstall

all: release

release: CFLAGS += -O2 -DNDEBUG
release: $(TARGET)

debug: CFLAGS += -g -O0 -DYP_DEBUG
debug: $(TARGET)

bin:
	mkdir -p bin

$(TARGET): bin $(OBJ_COMMON) $(OBJ_MAIN)
	$(CC) $(LDFLAGS) -o $@ $(OBJ_COMMON) $(OBJ_MAIN) $(LIBS)

%.o: %.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

# Test runners
bin/%: tests/%.c $(OBJ_COMMON) | bin
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) $< $(OBJ_COMMON) -o $@ $(LIBS)

test: $(TEST_BINS)
	@echo "======================================"
	@echo "       RUNNING AUTOMATED TESTS        "
	@echo "======================================"
	@for t in $(TEST_BINS); do \
		echo "Running $$t..."; \
		$(TEST_ENV) $$t || exit 1; \
	done
	@echo "======================================"
	@echo "       ALL TESTS PASSED CLEANLY       "
	@echo "======================================"

clean:
	rm -rf src/*.o tests/*.o bin /tmp/yp_test_*

install: $(TARGET)
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)/yp
	install -d $(DESTDIR)$(DOCDIR)
	install -m 644 README.md LICENSE docs/*.md $(DESTDIR)$(DOCDIR)/

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/yp
	rm -rf $(DESTDIR)$(DOCDIR)
