#ifndef AH_RENDER_H
#define AH_RENDER_H

#include <stdbool.h>
#include <stdint.h>

#include "protocol.h"

#define AH_WINDOW_W 600
#define AH_WINDOW_H 1000

typedef struct ah_render_view {
    bool has_state;
    ah_state_t state;
    int player_id; /* -1 until the server assigns a slot */
    bool server_full;
    bool network_ok;
    bool protocol_error;
    const char *server_display;
} ah_render_view_t;

void ah_render_draw(const ah_render_view_t *view);

#endif /* AH_RENDER_H */
