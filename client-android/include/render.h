#ifndef AH_RENDER_H
#define AH_RENDER_H

#include <stdbool.h>
#include <stdint.h>

#include <raylib.h>

#include "protocol.h"

typedef struct ah_render_view {
    bool has_state;
    ah_state_t state;
    int player_id; /* -1 until the server assigns a slot */
    bool server_full;
    bool network_ok;
    bool protocol_error;
    const char *server_display;
} ah_render_view_t;

/* Order matches the bits used for pressed_buttons. */
typedef enum ah_pad_button {
    AH_PAD_LEFT = 0,
    AH_PAD_RIGHT,
    AH_PAD_UP,
    AH_PAD_DOWN,
    AH_PAD_COUNT
} ah_pad_button_t;

#define AH_PAD_LEFT_BIT (1u << AH_PAD_LEFT)
#define AH_PAD_RIGHT_BIT (1u << AH_PAD_RIGHT)
#define AH_PAD_UP_BIT (1u << AH_PAD_UP)
#define AH_PAD_DOWN_BIT (1u << AH_PAD_DOWN)

/*
 * Responsive portrait layout derived from the real display size. The table
 * keeps the 600x1000 world aspect ratio and the four arrow buttons sit below
 * it inside a cross-shaped on-screen D-pad.
 */
typedef struct ah_android_layout {
    Rectangle table;
    Rectangle buttons[AH_PAD_COUNT];
    float scale; /* pixels per world unit */
    float pad;
    float title_y;
    float score_y;
    int title_size;
    int score_size;
    int small_size;
} ah_android_layout_t;

void ah_render_layout(ah_android_layout_t *layout);
void ah_render_draw(const ah_render_view_t *view,
                    const ah_android_layout_t *layout,
                    unsigned pressed_buttons);

#endif /* AH_RENDER_H */
