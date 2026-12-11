#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <raylib.h>

#include "net.h"
#include "protocol.h"
#include "render.h"

#define DEFAULT_PORT 5000
#define INPUT_DT (1.0 / 60.0)
#define STATE_TIMEOUT_SECONDS 2.0

static void print_usage(const char *program)
{
    fprintf(stderr, "Usage: %s [server_ip] [port]\n", program);
    fprintf(stderr, "  server_ip  default 127.0.0.1\n");
    fprintf(stderr, "  port       default %d\n", DEFAULT_PORT);
}

static bool parse_port(const char *text, uint16_t *out)
{
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < 1 ||
        value > 65535) {
        return false;
    }
    *out = (uint16_t)value;
    return true;
}

static void read_movement_axes(int8_t *axis_x, int8_t *axis_y)
{
    int x = 0;
    int y = 0;

    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) {
        x -= 1;
    }
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) {
        x += 1;
    }
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) {
        y -= 1;
    }
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) {
        y += 1;
    }

    *axis_x = (int8_t)x;
    *axis_y = (int8_t)y;
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    uint16_t port = DEFAULT_PORT;

    if (argc > 3) {
        print_usage(argv[0]);
        return 1;
    }
    if (argc >= 2) {
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        host = argv[1];
    }
    if (argc == 3 && !parse_port(argv[2], &port)) {
        fprintf(stderr, "Invalid port: %s\n", argv[2]);
        print_usage(argv[0]);
        return 1;
    }

    ah_net_t net;
    if (!ah_net_open(&net, host, port)) {
        return 1;
    }

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(AH_WINDOW_W, AH_WINDOW_H, "Air Hockey Multiplayer");
    SetTargetFPS(60);

    char server_display[256];
    snprintf(server_display, sizeof(server_display), "%s:%u", host,
             (unsigned)port);

    ah_state_t state;
    memset(&state, 0, sizeof(state));

    bool has_state = false;
    bool server_full = false;
    bool protocol_error = false;
    int player_id = -1;

    double last_state_time = 0.0;
    double last_welcome_time = 0.0;
    double last_hello_time = GetTime();
    double previous_time = last_hello_time;
    double input_accumulator = 0.0;

    ah_net_send_hello(&net);

    while (!WindowShouldClose()) {
        double now = GetTime();
        double frame_dt = now - previous_time;
        previous_time = now;
        if (frame_dt < 0.0) {
            frame_dt = 0.0;
        } else if (frame_dt > 0.25) {
            frame_dt = 0.25;
        }

        ah_net_events_t events;
        ah_net_poll(&net, &events);

        if (events.got_welcome) {
            last_welcome_time = now;
            if (events.welcome.result == AH_WELCOME_OK) {
                player_id = events.welcome.player_id;
                server_full = false;
                protocol_error = false;
            } else if (events.welcome.result == AH_WELCOME_FULL) {
                player_id = -1;
                server_full = true;
                protocol_error = false;
            } else {
                player_id = -1;
                server_full = false;
                protocol_error = true;
            }
        }

        if (events.got_state) {
            state = events.state;
            has_state = true;
            last_state_time = now;
        }

        bool network_ok =
            has_state && (now - last_state_time <= STATE_TIMEOUT_SECONDS);

        /* Stop showing "server full" if the server stopped answering. */
        if (server_full && now - last_welcome_time > 3.0) {
            server_full = false;
        }

        /* Re-handshake while disconnected or before the first snapshot. */
        if (!network_ok && now - last_hello_time >= 1.0) {
            ah_net_send_hello(&net);
            last_hello_time = now;
        }

        /* Poll the keyboard and send input at a fixed 60 Hz, independently
         * of small rendering-frame timing variations. */
        input_accumulator += frame_dt;
        if (input_accumulator > 0.25) {
            input_accumulator = 0.25;
        }
        while (input_accumulator >= INPUT_DT) {
            input_accumulator -= INPUT_DT;
            if (player_id >= 0) {
                int8_t axis_x;
                int8_t axis_y;
                read_movement_axes(&axis_x, &axis_y);
                ah_net_send_input(&net, axis_x, axis_y);
            }
        }

        ah_render_view_t view = {
            .has_state = has_state,
            .state = state,
            .player_id = player_id,
            .server_full = server_full,
            .network_ok = network_ok,
            .protocol_error = protocol_error,
            .server_display = server_display,
        };

        BeginDrawing();
        ah_render_draw(&view);
        EndDrawing();
    }

    if (player_id >= 0) {
        ah_net_send_quit(&net);
    }
    ah_net_close(&net);
    CloseWindow();
    return 0;
}
