# Capstone 03 — httpd-pro

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g -Iinclude
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude

# Auto-detect OpenSSL dev headers. Override with WITH_TLS=1 to force.
HAVE_OPENSSL := $(shell test -f /usr/include/openssl/ssl.h && echo 1)
ifneq ($(WITH_TLS),)
    HAVE_OPENSSL := 1
endif
ifeq ($(HAVE_OPENSSL),1)
    CFLAGS   += -DHAVE_OPENSSL
    DBGFLAGS += -DHAVE_OPENSSL
    LDLIBS    = -lpthread -lssl -lcrypto
else
    LDLIBS    = -lpthread
endif

SRCS = src/main.c src/workqueue.c src/worker.c src/http.c src/kv.c

.PHONY: all debug clean valgrind

all: httpd-pro

httpd-pro: $(SRCS) include/htsrv.h
	$(CC) $(CFLAGS) $(SRCS) -o $@ $(LDLIBS)

debug: httpd-pro.dbg

httpd-pro.dbg: $(SRCS) include/htsrv.h
	$(CC) $(DBGFLAGS) $(SRCS) -o $@ $(LDLIBS)

valgrind: httpd-pro
	@echo "valgrind requires running server in test.sh"

clean:
	rm -f httpd-pro httpd-pro.dbg core core.* vgcore.*
