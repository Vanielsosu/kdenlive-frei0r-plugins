CC ?= gcc
# -D_GNU_SOURCE: installed MLT headers use locale_t (needs POSIX/GNU visibility under -std=c99)
CFLAGS = -O2 -Wall -Wextra -std=c99 -fPIC -D_GNU_SOURCE -I/usr/include/mlt-7

all: build/libmlttypenoise.so

build:
	mkdir -p build

build/libmlttypenoise.so: src/typenoise.c src/wavpack.c src/wavpack.h | build
	$(CC) $(CFLAGS) -shared -o $@ src/typenoise.c src/wavpack.c -lmlt-7 -lsndfile -lm

clean:
	rm -rf build

.PHONY: all clean
