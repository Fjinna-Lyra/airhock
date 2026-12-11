#include "game.h"

#include <math.h>
#include <string.h>

#define AH_TICK_DT (1.0f / 60.0f)
#define AH_PADDLE_SPEED 1050.0f
#define AH_MAX_PUCK_SPEED 1450.0f
#define AH_WALL_RESTITUTION 0.92f
#define AH_PADDLE_RESTITUTION 0.88f
#define AH_SERVE_DELAY 0.9f
#define AH_MATCH_OVER_DELAY 5.0f
#define AH_PUCK_IDLE_RESET 3.0f
#define AH_SUBSTEPS 4

/* Goal mouth is centered on the x axis; y is the top/bottom goal line. */
static float goal_left(void)
{
    return (AH_WORLD_W - AH_GOAL_WIDTH) * 0.5f;
}

static float goal_right(void)
{
    return (AH_WORLD_W + AH_GOAL_WIDTH) * 0.5f;
}

static void reset_positions(ah_game_t *game)
{
    game->paddles[0].x = AH_WORLD_W * 0.5f;
    game->paddles[0].y = AH_WORLD_H - 130.0f;
    game->paddles[0].vx = 0.0f;
    game->paddles[0].vy = 0.0f;

    game->paddles[1].x = AH_WORLD_W * 0.5f;
    game->paddles[1].y = 130.0f;
    game->paddles[1].vx = 0.0f;
    game->paddles[1].vy = 0.0f;

    game->puck.x = AH_WORLD_W * 0.5f;
    game->puck.y = AH_WORLD_H * 0.5f;
    game->puck.vx = 0.0f;
    game->puck.vy = 0.0f;

    game->idle_timer = 0.0f;
}

static void start_match(ah_game_t *game)
{
    game->score[0] = 0;
    game->score[1] = 0;
    game->winner = 0xFF;
    game->status = AH_STATUS_PLAYING;
    game->serve_timer = 1.0f;
    game->over_timer = 0.0f;
    game->serve_dir = (game->tick & 1u) ? 1.0f : -1.0f;
    game->input[0][0] = 0;
    game->input[0][1] = 0;
    game->input[1][0] = 0;
    game->input[1][1] = 0;
    reset_positions(game);
}

void ah_game_init(ah_game_t *game)
{
    memset(game, 0, sizeof(*game));
    game->status = AH_STATUS_WAITING;
    game->winner = 0xFF;
    reset_positions(game);
}

void ah_game_add_player(ah_game_t *game, int player_id)
{
    if (player_id < 0 || player_id > 1) {
        return;
    }
    game->connected[player_id] = true;
    if (game->connected[0] && game->connected[1] &&
        game->status == AH_STATUS_WAITING) {
        start_match(game);
    }
}

void ah_game_remove_player(ah_game_t *game, int player_id)
{
    if (player_id < 0 || player_id > 1) {
        return;
    }
    game->connected[player_id] = false;
    game->status = AH_STATUS_WAITING;
    game->winner = 0xFF;
    game->score[0] = 0;
    game->score[1] = 0;
    game->serve_timer = 0.0f;
    game->over_timer = 0.0f;
    game->input[0][0] = 0;
    game->input[0][1] = 0;
    game->input[1][0] = 0;
    game->input[1][1] = 0;
    reset_positions(game);
}

void ah_game_set_input(ah_game_t *game, int player_id, int8_t axis_x,
                       int8_t axis_y)
{
    if (player_id < 0 || player_id > 1) {
        return;
    }
    if (axis_x < -1) {
        axis_x = -1;
    } else if (axis_x > 1) {
        axis_x = 1;
    }
    if (axis_y < -1) {
        axis_y = -1;
    } else if (axis_y > 1) {
        axis_y = 1;
    }
    game->input[player_id][0] = axis_x;
    game->input[player_id][1] = axis_y;
}

static void update_paddle(ah_game_t *game, int id, float dt)
{
    ah_body_t *p = &game->paddles[id];
    float ax = (float)game->input[id][0];
    float ay = (float)game->input[id][1];
    float len = sqrtf(ax * ax + ay * ay);

    if (len > 0.0f) {
        ax /= len;
        ay /= len;
    }

    float old_x = p->x;
    float old_y = p->y;
    p->x += ax * AH_PADDLE_SPEED * dt;
    p->y += ay * AH_PADDLE_SPEED * dt;

    /* Each player is restricted to their own half of the table. */
    if (p->x < AH_PADDLE_RADIUS) {
        p->x = AH_PADDLE_RADIUS;
    } else if (p->x > AH_WORLD_W - AH_PADDLE_RADIUS) {
        p->x = AH_WORLD_W - AH_PADDLE_RADIUS;
    }

    if (id == 0) {
        /* Bottom player. */
        if (p->y < AH_WORLD_H * 0.5f + AH_PADDLE_RADIUS) {
            p->y = AH_WORLD_H * 0.5f + AH_PADDLE_RADIUS;
        } else if (p->y > AH_WORLD_H - AH_PADDLE_RADIUS) {
            p->y = AH_WORLD_H - AH_PADDLE_RADIUS;
        }
    } else {
        /* Top player. */
        if (p->y < AH_PADDLE_RADIUS) {
            p->y = AH_PADDLE_RADIUS;
        } else if (p->y > AH_WORLD_H * 0.5f - AH_PADDLE_RADIUS) {
            p->y = AH_WORLD_H * 0.5f - AH_PADDLE_RADIUS;
        }
    }

    p->vx = (p->x - old_x) / dt;
    p->vy = (p->y - old_y) / dt;
}

static bool score_goal(ah_game_t *game, int scorer)
{
    game->score[scorer]++;

    if (game->score[scorer] >= AH_WIN_SCORE) {
        game->status = AH_STATUS_GAME_OVER;
        game->winner = (uint8_t)scorer;
        game->over_timer = AH_MATCH_OVER_DELAY;
        game->puck.x = AH_WORLD_W * 0.5f;
        game->puck.y = AH_WORLD_H * 0.5f;
        game->puck.vx = 0.0f;
        game->puck.vy = 0.0f;
        return true;
    }

    reset_positions(game);
    game->serve_timer = AH_SERVE_DELAY;
    /* Serve toward the player who just conceded. */
    game->serve_dir = (scorer == 0) ? -1.0f : 1.0f;
    return true;
}

static void launch_puck(ah_game_t *game)
{
    game->puck.x = AH_WORLD_W * 0.5f;
    game->puck.y = AH_WORLD_H * 0.5f;
    game->puck.vx = (game->tick & 1u) ? 90.0f : -90.0f;
    game->puck.vy = game->serve_dir * 340.0f;
    game->idle_timer = 0.0f;
}

static void collide_puck_paddle(ah_game_t *game, int id)
{
    ah_body_t *p = &game->paddles[id];
    ah_body_t *puck = &game->puck;
    float dx = puck->x - p->x;
    float dy = puck->y - p->y;
    float min_dist = AH_PUCK_RADIUS + AH_PADDLE_RADIUS;
    float dist2 = dx * dx + dy * dy;

    if (dist2 >= min_dist * min_dist) {
        return;
    }

    float dist = sqrtf(dist2);
    float nx;
    float ny;
    if (dist < 0.0001f) {
        /* Degenerate case: push the puck away from the player's side. */
        nx = 0.0f;
        ny = (id == 0) ? -1.0f : 1.0f;
        dist = 0.0f;
    } else {
        nx = dx / dist;
        ny = dy / dist;
    }

    /* Separate the circles so the next step does not detect them again. */
    float overlap = min_dist - dist;
    puck->x += nx * overlap;
    puck->y += ny * overlap;

    /* Reflect the puck relative to the paddle's velocity. The paddle is
     * treated as infinitely heavy, which is standard for arcade hockey. */
    float rel_vx = puck->vx - p->vx;
    float rel_vy = puck->vy - p->vy;
    float vn = rel_vx * nx + rel_vy * ny;
    if (vn < 0.0f) {
        float impulse = (1.0f + AH_PADDLE_RESTITUTION) * vn;
        puck->vx -= impulse * nx;
        puck->vy -= impulse * ny;
    }
}

static bool simulate_substep(ah_game_t *game, float h)
{
    ah_body_t *puck = &game->puck;

    puck->x += puck->vx * h;
    puck->y += puck->vy * h;

    /* Side walls. */
    if (puck->x < AH_PUCK_RADIUS) {
        puck->x = AH_PUCK_RADIUS;
        puck->vx = -puck->vx * AH_WALL_RESTITUTION;
    } else if (puck->x > AH_WORLD_W - AH_PUCK_RADIUS) {
        puck->x = AH_WORLD_W - AH_PUCK_RADIUS;
        puck->vx = -puck->vx * AH_WALL_RESTITUTION;
    }

    bool inside_goal_mouth =
        puck->x > goal_left() && puck->x < goal_right();

    /* Top goal is defended by player 1 and scores for player 0. */
    if (inside_goal_mouth && puck->y <= 0.0f) {
        return score_goal(game, 0);
    }
    if (!inside_goal_mouth && puck->y < AH_PUCK_RADIUS) {
        puck->y = AH_PUCK_RADIUS;
        if (puck->vy < 0.0f) {
            puck->vy = -puck->vy * AH_WALL_RESTITUTION;
        }
    }

    /* Bottom goal is defended by player 0 and scores for player 1. */
    if (inside_goal_mouth && puck->y >= AH_WORLD_H) {
        return score_goal(game, 1);
    }
    if (!inside_goal_mouth && puck->y > AH_WORLD_H - AH_PUCK_RADIUS) {
        puck->y = AH_WORLD_H - AH_PUCK_RADIUS;
        if (puck->vy > 0.0f) {
            puck->vy = -puck->vy * AH_WALL_RESTITUTION;
        }
    }

    collide_puck_paddle(game, 0);
    collide_puck_paddle(game, 1);

    /* A paddle push can move the puck back into a side wall. */
    if (puck->x < AH_PUCK_RADIUS) {
        puck->x = AH_PUCK_RADIUS;
        if (puck->vx < 0.0f) {
            puck->vx = -puck->vx * 0.5f;
        }
    } else if (puck->x > AH_WORLD_W - AH_PUCK_RADIUS) {
        puck->x = AH_WORLD_W - AH_PUCK_RADIUS;
        if (puck->vx > 0.0f) {
            puck->vx = -puck->vx * 0.5f;
        }
    }

    float speed2 = puck->vx * puck->vx + puck->vy * puck->vy;
    if (speed2 > AH_MAX_PUCK_SPEED * AH_MAX_PUCK_SPEED) {
        float scale = AH_MAX_PUCK_SPEED / sqrtf(speed2);
        puck->vx *= scale;
        puck->vy *= scale;
    }

    return false;
}

void ah_game_tick(ah_game_t *game, float dt)
{
    game->tick++;

    if (game->status == AH_STATUS_WAITING) {
        return;
    }

    if (game->status == AH_STATUS_GAME_OVER) {
        game->over_timer -= dt;
        if (game->over_timer <= 0.0f && game->connected[0] &&
            game->connected[1]) {
            start_match(game);
        }
        return;
    }

    update_paddle(game, 0, dt);
    update_paddle(game, 1, dt);

    if (game->serve_timer > 0.0f) {
        game->serve_timer -= dt;
        if (game->serve_timer <= 0.0f) {
            launch_puck(game);
        }
        return;
    }

    bool round_ended = false;
    for (int i = 0; i < AH_SUBSTEPS; i++) {
        if (simulate_substep(game, dt / (float)AH_SUBSTEPS)) {
            round_ended = true;
            break;
        }
    }

    if (!round_ended) {
        float speed2 = game->puck.vx * game->puck.vx +
                       game->puck.vy * game->puck.vy;
        if (speed2 < 40.0f * 40.0f) {
            game->idle_timer += dt;
            if (game->idle_timer >= AH_PUCK_IDLE_RESET) {
                /* Avoid a permanently dead puck. No point is awarded. */
                game->puck.x = AH_WORLD_W * 0.5f;
                game->puck.y = AH_WORLD_H * 0.5f;
                game->puck.vx = 0.0f;
                game->puck.vy = 0.0f;
                game->serve_timer = 0.6f;
                game->serve_dir = (game->tick & 1u) ? -1.0f : 1.0f;
                game->idle_timer = 0.0f;
            }
        } else {
            game->idle_timer = 0.0f;
        }
    }
}

void ah_game_snapshot(const ah_game_t *game, ah_state_t *out)
{
    memset(out, 0, sizeof(*out));
    out->tick = game->tick;
    out->status = (uint8_t)game->status;
    out->connected = (uint8_t)((game->connected[0] ? 1 : 0) +
                               (game->connected[1] ? 1 : 0));
    out->winner = game->winner;
    out->score0 = game->score[0];
    out->score1 = game->score[1];
    out->puck_x = game->puck.x;
    out->puck_y = game->puck.y;
    out->puck_vx = game->puck.vx;
    out->puck_vy = game->puck.vy;
    out->paddle_x[0] = game->paddles[0].x;
    out->paddle_y[0] = game->paddles[0].y;
    out->paddle_x[1] = game->paddles[1].x;
    out->paddle_y[1] = game->paddles[1].y;
}
