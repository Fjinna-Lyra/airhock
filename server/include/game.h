#ifndef AH_GAME_H
#define AH_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "protocol.h"

typedef struct ah_body {
    float x;
    float y;
    float vx;
    float vy;
} ah_body_t;

/*
 * Authoritative simulation state. Everything in this struct is owned by the
 * server; clients only supply movement axes and receive snapshots.
 */
typedef struct ah_game {
    ah_body_t puck;
    ah_body_t paddles[2];

    uint8_t score[2];
    bool connected[2];
    ah_game_status status;
    uint8_t winner;

    int8_t input[2][2];

    uint32_t tick;
    float serve_timer;
    float serve_dir; /* -1 launches toward the top, +1 toward the bottom */
    float over_timer;
    float idle_timer;
} ah_game_t;

void ah_game_init(ah_game_t *game);
void ah_game_add_player(ah_game_t *game, int player_id);
void ah_game_remove_player(ah_game_t *game, int player_id);
void ah_game_set_input(ah_game_t *game, int player_id, int8_t axis_x,
                       int8_t axis_y);
void ah_game_tick(ah_game_t *game, float dt);
void ah_game_snapshot(const ah_game_t *game, ah_state_t *out);

#endif /* AH_GAME_H */
