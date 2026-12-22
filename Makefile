CC          := gcc
CFLAGS      := -std=c11 -O2 -Wall -Wextra -pedantic -Isrc/frontend/include -Isrc/backend/include -Isrc/shared
SDL_CFLAGS  := $(shell pkg-config --cflags sdl2 SDL2_ttf SDL2_image)
SDL_LDFLAGS := $(shell pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lm

BACKEND_SRCS  := src/backend/src/telemetry.c src/backend/src/can_bus.c src/backend/src/mqtt_client.c
FRONTEND_SRCS := src/frontend/src/main.c src/frontend/src/gfx.c src/frontend/src/cluster_widgets.c \
                 src/frontend/src/splash.c src/frontend/src/dashboard.c
CAN_SRCS      := src/backend/src/can_comm_main.c src/backend/src/can_bus.c src/backend/src/mqtt_client.c

all: fs_dashboard pi_can_comm

fs_dashboard: $(FRONTEND_SRCS) $(BACKEND_SRCS)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(FRONTEND_SRCS) $(BACKEND_SRCS) -o $@ $(SDL_LDFLAGS)

pi_can_comm: $(CAN_SRCS)
	$(CC) $(CFLAGS) $(CAN_SRCS) -o $@ -lm

clean:
	rm -f fs_dashboard pi_can_comm src/frontend/src/*.o src/backend/src/*.o

.PHONY: all clean
