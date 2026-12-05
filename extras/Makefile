CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c99 -fPIC
LDLIBS = -lm
SRCS = $(wildcard src/*.c)
PLUGINS = $(patsubst src/%.c,build/%.so,$(SRCS))
all: $(PLUGINS)
build/%.so: src/%.c src/frei0r_common.h | build
	$(CC) $(CFLAGS) -shared -o $@ $< $(LDLIBS)
build:
	mkdir -p build
test: all
	bash tests/run_all.sh
clean:
	rm -rf build tests/out tests/assets
install: all
	bash scripts/install.sh
uninstall:
	bash scripts/uninstall.sh
verify: all
	bash scripts/verify.sh
.PHONY: all clean test install uninstall verify