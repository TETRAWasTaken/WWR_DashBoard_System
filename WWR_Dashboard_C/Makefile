CC          := gcc
CFLAGS      := -std=c11 -O2 -Wall -Wextra -pedantic -Isrc/frontend -Isrc/backend -Isrc/shared
SDL_CFLAGS  := $(shell pkg-config --cflags sdl2 SDL2_ttf SDL2_image)
SDL_LDFLAGS := $(shell pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lm

DASH_SRCS := src/frontend/main.c src/frontend/gfx.c src/frontend/cluster_widgets.c \
             src/frontend/splash.c src/frontend/dashboard.c \
             src/backend/telemetry.c src/backend/can_bus.c src/backend/mqtt_client.c
CAN_SRCS  := src/backend/can_comm_main.c src/backend/can_bus.c src/backend/mqtt_client.c

all: fs_dashboard pi_can_comm

fs_dashboard: $(DASH_SRCS)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(DASH_SRCS) -o $@ $(SDL_LDFLAGS)

pi_can_comm: $(CAN_SRCS)
	$(CC) $(CFLAGS) $(CAN_SRCS) -o $@ -lm

clean:
	rm -f fs_dashboard pi_can_comm src/frontend/*.o src/backend/*.o

.PHONY: all clean
