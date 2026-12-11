#include "render.h"

#include <stdio.h>

#include <raylib.h>

#define TABLE_X 36.0f
#define TABLE_Y 70.0f
#define TABLE_W 528.0f
#define TABLE_H 880.0f
#define TABLE_SCALE (TABLE_W / AH_WORLD_W)

static const Color COLOR_BACKGROUND = {8, 12, 20, 255};
static const Color COLOR_OUTER = {4, 8, 14, 255};
static const Color COLOR_TABLE = {18, 42, 66, 255};
static const Color COLOR_EDGE = {73, 132, 176, 255};
static const Color COLOR_LINE = {145, 197, 232, 110};
static const Color COLOR_P1 = {255, 118, 63, 255};
static const Color COLOR_P2 = {66, 178, 255, 255};
static const Color COLOR_PUCK = {239, 247, 255, 255};

static Vector2 world_to_screen(float x, float y)
{
    return (Vector2){TABLE_X + x * TABLE_SCALE,
                     TABLE_Y + y * TABLE_SCALE};
}

static float world_radius(float radius)
{
    return radius * TABLE_SCALE;
}

static void draw_centered_text(const char *text, int y, int size, Color color)
{
    int width = MeasureText(text, size);
    DrawText(text, (AH_WINDOW_W - width) / 2, y, size, color);
}

static void draw_scoreboard(const ah_render_view_t *view)
{
    unsigned score0 = 0;
    unsigned score1 = 0;
    if (view->has_state) {
        score0 = view->state.score0;
        score1 = view->state.score1;
    }

    DrawText("AIR HOCKEY", 28, 22, 28, RAYWHITE);
    DrawText("FIRST TO 7", AH_WINDOW_W - MeasureText("FIRST TO 7", 18) - 28,
             29, 18, Fade(RAYWHITE, 0.55f));

    char left[24];
    char right[24];
    snprintf(left, sizeof(left), "P1  %u", score0);
    snprintf(right, sizeof(right), "%u  P2", score1);

    const int size = 28;
    const int gap = 18;
    int left_w = MeasureText(left, size);
    int right_w = MeasureText(right, size);
    int colon_w = MeasureText(":", size);
    int total = left_w + gap + colon_w + gap + right_w;
    int x = (AH_WINDOW_W - total) / 2;
    int y = 19;

    DrawText(left, x, y, size, COLOR_P1);
    x += left_w + gap;
    DrawText(":", x, y, size, Fade(RAYWHITE, 0.65f));
    x += colon_w + gap;
    DrawText(right, x, y, size, COLOR_P2);
}

static void draw_table(void)
{
    Rectangle outer = {TABLE_X - 8.0f, TABLE_Y - 8.0f, TABLE_W + 16.0f,
                       TABLE_H + 16.0f};
    Rectangle table = {TABLE_X, TABLE_Y, TABLE_W, TABLE_H};

    DrawRectangleRounded(outer, 0.035f, 10, COLOR_OUTER);
    DrawRectangleRounded(table, 0.025f, 10, COLOR_TABLE);
    DrawRectangleRoundedLinesEx(table, 0.025f, 10, 3.0f, COLOR_EDGE);

    /* Center line and face-off circle. */
    float center_y = TABLE_Y + TABLE_H * 0.5f;
    DrawLineEx((Vector2){TABLE_X, center_y},
               (Vector2){TABLE_X + TABLE_W, center_y}, 3.0f, COLOR_LINE);
    Vector2 center = {TABLE_X + TABLE_W * 0.5f, center_y};
    DrawCircleLines((int)center.x, (int)center.y, world_radius(72.0f),
                    COLOR_LINE);
    DrawCircleV(center, 4.0f, Fade(RAYWHITE, 0.45f));

    /* Faint center watermark. */
    const char *watermark = "AIR HOCKEY";
    int watermark_size = 48;
    int watermark_w = MeasureText(watermark, watermark_size);
    DrawText(watermark, (int)(center.x - watermark_w * 0.5f),
             (int)(center.y - watermark_size * 0.5f), watermark_size,
             Fade(RAYWHITE, 0.035f));

    float goal_x = TABLE_X + (AH_WORLD_W - AH_GOAL_WIDTH) * 0.5f * TABLE_SCALE;
    float goal_w = AH_GOAL_WIDTH * TABLE_SCALE;
    float crease_h = 86.0f * TABLE_SCALE;

    /* Top goal belongs to player 2 (blue). Bottom goal to player 1 (orange). */
    Rectangle top_crease = {goal_x, TABLE_Y, goal_w, crease_h};
    Rectangle bottom_crease = {goal_x, TABLE_Y + TABLE_H - crease_h, goal_w,
                               crease_h};
    DrawRectangleRec(top_crease, Fade(COLOR_P2, 0.075f));
    DrawRectangleRec(bottom_crease, Fade(COLOR_P1, 0.075f));
    DrawRectangleLinesEx(top_crease, 2.0f, Fade(COLOR_P2, 0.32f));
    DrawRectangleLinesEx(bottom_crease, 2.0f, Fade(COLOR_P1, 0.32f));

    DrawRectangle((int)goal_x, (int)(TABLE_Y - 7.0f), (int)goal_w, 7, COLOR_P2);
    DrawRectangle((int)goal_x, (int)(TABLE_Y + TABLE_H), (int)goal_w, 7,
                  COLOR_P1);
    DrawCircleV((Vector2){goal_x, TABLE_Y}, 4.0f, COLOR_P2);
    DrawCircleV((Vector2){goal_x + goal_w, TABLE_Y}, 4.0f, COLOR_P2);
    DrawCircleV((Vector2){goal_x, TABLE_Y + TABLE_H}, 4.0f, COLOR_P1);
    DrawCircleV((Vector2){goal_x + goal_w, TABLE_Y + TABLE_H}, 4.0f, COLOR_P1);

    /* A subtle inner line keeps the playfield visually separated from the rim. */
    Rectangle inner = {TABLE_X + 8.0f, TABLE_Y + 8.0f, TABLE_W - 16.0f,
                       TABLE_H - 16.0f};
    DrawRectangleLinesEx(inner, 1.0f, Fade(RAYWHITE, 0.055f));
}

static void draw_paddle(int id, Vector2 position, bool is_you)
{
    Color color = (id == 0) ? COLOR_P1 : COLOR_P2;
    float radius = world_radius(AH_PADDLE_RADIUS);

    DrawCircleV((Vector2){position.x + 3.0f, position.y + 6.0f}, radius,
                Fade(BLACK, 0.32f));
    DrawCircleV(position, radius, color);
    DrawCircleV(position, radius * 0.58f, Fade(WHITE, 0.22f));
    DrawCircleLines((int)position.x, (int)position.y, radius,
                    Fade(WHITE, 0.45f));

    if (is_you) {
        DrawCircleLines((int)position.x, (int)position.y, radius + 3.0f,
                        RAYWHITE);
    }
}

static void draw_players_and_puck(const ah_render_view_t *view)
{
    if (!view->has_state) {
        return;
    }

    Vector2 puck = world_to_screen(view->state.puck_x, view->state.puck_y);
    float puck_r = world_radius(AH_PUCK_RADIUS);

    DrawCircleV((Vector2){puck.x + 3.0f, puck.y + 5.0f}, puck_r,
                Fade(BLACK, 0.35f));
    DrawCircleV(puck, puck_r, COLOR_PUCK);
    DrawCircleV(puck, puck_r * 0.52f, (Color){145, 174, 199, 255});
    DrawCircleLines((int)puck.x, (int)puck.y, puck_r,
                    Fade(RAYWHITE, 0.7f));

    for (int id = 0; id < 2; id++) {
        Vector2 paddle = world_to_screen(view->state.paddle_x[id],
                                         view->state.paddle_y[id]);
        draw_paddle(id, paddle, view->player_id == id);
    }
}

static void draw_banner(const char *title, const char *subtitle,
                        Color title_color)
{
    Rectangle banner = {50.0f, 440.0f, 500.0f, 140.0f};
    DrawRectangleRounded(banner, 0.12f, 12, Fade(COLOR_OUTER, 0.92f));
    DrawRectangleRoundedLinesEx(banner, 0.12f, 12, 2.0f,
                                Fade(RAYWHITE, 0.22f));
    draw_centered_text(title, 470, 32, title_color);
    if (subtitle != NULL) {
        draw_centered_text(subtitle, 520, 20, Fade(RAYWHITE, 0.72f));
    }
}

static void draw_status(const ah_render_view_t *view)
{
    if (view->protocol_error) {
        draw_banner("PROTOCOL MISMATCH",
                    "Client and server use different protocol versions.", RED);
        return;
    }

    if (view->server_full) {
        draw_banner("SERVER FULL",
                    "Waiting for one of the two players to leave...", YELLOW);
        return;
    }

    if (!view->network_ok) {
        if (!view->has_state) {
            draw_banner("CONNECTING TO SERVER", view->server_display,
                        RAYWHITE);
        } else {
            draw_banner("CONNECTION LOST", "Reconnecting to the server...",
                        YELLOW);
        }
        return;
    }

    if (!view->has_state) {
        return;
    }

    if (view->state.status == AH_STATUS_GAME_OVER) {
        char title[64];
        if (view->state.winner <= 1) {
            snprintf(title, sizeof(title), "PLAYER %u WINS THE MATCH!",
                     (unsigned)view->state.winner + 1u);
        } else {
            snprintf(title, sizeof(title), "MATCH OVER");
        }
        draw_banner(title, "A new match starts automatically in a moment.",
                    GOLD);
        return;
    }

    if (view->state.status == AH_STATUS_WAITING || view->state.connected < 2) {
        char subtitle[64];
        snprintf(subtitle, sizeof(subtitle), "%u / 2 players connected",
                 (unsigned)view->state.connected);
        draw_banner("WAITING FOR OPPONENT", subtitle, RAYWHITE);
    }
}

static void draw_footer(const ah_render_view_t *view)
{
    DrawText("Move: WASD or Arrow Keys", 30, 968, 18, Fade(RAYWHITE, 0.6f));

    if (view->player_id == 0) {
        const char *text = "You are P1 (bottom)";
        DrawText(text, AH_WINDOW_W - MeasureText(text, 18) - 30, 968, 18,
                 COLOR_P1);
    } else if (view->player_id == 1) {
        const char *text = "You are P2 (top)";
        DrawText(text, AH_WINDOW_W - MeasureText(text, 18) - 30, 968, 18,
                 COLOR_P2);
    } else {
        const char *text = "Spectating / connecting";
        DrawText(text, AH_WINDOW_W - MeasureText(text, 18) - 30, 968, 18,
                 Fade(RAYWHITE, 0.4f));
    }
}

void ah_render_draw(const ah_render_view_t *view)
{
    ClearBackground(COLOR_BACKGROUND);
    draw_scoreboard(view);
    draw_table();
    draw_players_and_puck(view);
    draw_status(view);
    draw_footer(view);
}
