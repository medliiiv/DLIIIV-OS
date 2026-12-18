CC ?= zig cc -target aarch64-linux-gnu.2.31
CFLAGS := -O2 -Wall -Wextra -Werror -Isrc

OS_SRCS := src/sdl_dyn.c src/rgb_hw.c src/sys_hw.c src/library.c src/media_player.c src/ui_views.c src/main.c
RGB_SRCS := src/rgb_hw.c src/dliiiv_rgb_main.c
POWERD_SRCS := src/rgb_hw.c src/dliiiv_powerd_main.c

.PHONY: all clean test

all: build/dliiiv-os build/dliiiv-rgb build/dliiiv-splash build/dliiiv-powerd

build:
	mkdir -p build

build/dliiiv-os: $(OS_SRCS) src/dliiiv.h src/systems_table.h | build
	$(CC) $(CFLAGS) -o $@ $(OS_SRCS) -ldl -lm -lpthread

build/dliiiv-rgb: $(RGB_SRCS) src/dliiiv.h | build
	$(CC) $(CFLAGS) -o $@ $(RGB_SRCS) -lm

build/dliiiv-splash: src/dliiiv_splash_main.c | build
	$(CC) $(CFLAGS) -o $@ $< -lm

build/dliiiv-powerd: $(POWERD_SRCS) src/dliiiv.h | build
	$(CC) $(CFLAGS) -o $@ $(POWERD_SRCS) -lm

test:
	mkdir -p build
	zig cc -O2 -Wall -Wextra -Werror -Wno-unused-function -Isrc -o build/host_test src/rgb_hw.c src/sys_hw.c src/media_player.c src/host_test.c -lm -lpthread
	./build/host_test

clean:
	rm -rf build
