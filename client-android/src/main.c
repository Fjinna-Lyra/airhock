#define _POSIX_C_SOURCE 200809L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <raylib.h>

#include "ah_config.h"
#include "net.h"
#include "protocol.h"
#include "render.h"

/* The server address is baked in at build time. Override it with
 * `make SERVER_IP=192.168.1.50 SERVER_PORT=5000`. */
#ifndef AH_DEFAULT_SERVER
#define AH_DEFAULT_SERVER "127.0.0.1"
#endif

#ifndef AH_DEFAULT_PORT
#define AH_DEFAULT_PORT 5000
#endif

#define INPUT_DT (1.0 / 60.0)
#define STATE_TIMEOUT_SECONDS 2.0

static unsigned read_pressed_buttons(const ah_android_layout_t *layout)
{
    unsigned mask = 0;
    int points = GetTouchPointCount();

    for (int i = 0; i < points; i++) {
        Vector2 point = GetTouchPosition(i);
        for (int button = 0; button < AH_PAD_COUNT; button++) {
            if (CheckCollisionPointRec(point, layout->buttons[button])) {
                mask |= 1u << button;
            }
        }
    }

    /* Arrow keys / WASD also work when a physical keyboard is attached. */
    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) {
        mask |= AH_PAD_LEFT_BIT;
    }
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) {
        mask |= AH_PAD_RIGHT_BIT;
    }
    if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) {
        mask |= AH_PAD_UP_BIT;
    }
    if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) {
        mask |= AH_PAD_DOWN_BIT;
    }

    return mask;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    SetTraceLogLevel(LOG_INFO);
    InitWindow(0, 0, "Air Hockey");
    SetTargetFPS(60);

    const char *host = AH_DEFAULT_SERVER;
    uint16_t port = (uint16_t)AH_DEFAULT_PORT;

    ah_net_t net;
    bool socket_ready = ah_net_open(&net, host, port);
    TraceLog(LOG_INFO, "AH: server %s:%u socket=%s", host, (unsigned)port,
             socket_ready ? "ready" : "unavailable");

    char server_display[128];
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
                TraceLog(LOG_INFO, "AH: joined as player %d", player_id + 1);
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

        ah_android_layout_t layout;
        ah_render_layout(&layout);
        unsigned pressed = read_pressed_buttons(&layout);

        int axis_x = ((pressed & AH_PAD_RIGHT_BIT) ? 1 : 0) -
                     ((pressed & AH_PAD_LEFT_BIT) ? 1 : 0);
        int axis_y = ((pressed & AH_PAD_DOWN_BIT) ? 1 : 0) -
                     ((pressed & AH_PAD_UP_BIT) ? 1 : 0);

        /* Send input at a fixed 60 Hz, independently of rendering jitter. */
        input_accumulator += frame_dt;
        if (input_accumulator > 0.25) {
            input_accumulator = 0.25;
        }
        while (input_accumulator >= INPUT_DT) {
            input_accumulator -= INPUT_DT;
            if (player_id >= 0) {
                ah_net_send_input(&net, (int8_t)axis_x, (int8_t)axis_y);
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
        ah_render_draw(&view, &layout, pressed);
        EndDrawing();
    }

    if (player_id >= 0) {
        ah_net_send_quit(&net);
    }
    ah_net_close(&net);
    CloseWindow();
    return 0;
}
