#include "render.h"

#include <math.h>
#include <stdio.h>

#include <raylib.h>

static const Color COLOR_BACKGROUND = {8, 12, 20, 255};
static const Color COLOR_OUTER = {4, 8, 14, 255};
static const Color COLOR_TABLE = {18, 42, 66, 255};
static const Color COLOR_EDGE = {73, 132, 176, 255};
static const Color COLOR_LINE = {145, 197, 232, 110};
static const Color COLOR_P1 = {255, 118, 63, 255};
static const Color COLOR_P2 = {66, 178, 255, 255};
static const Color COLOR_PUCK = {239, 247, 255, 255};
static const Color COLOR_BUTTON = {16, 30, 46, 255};
static const Color COLOR_BUTTON_DOWN = {34, 92, 140, 255};

void ah_render_layout(ah_android_layout_t *layout)
{
    float w = (float)GetScreenWidth();
    float h = (float)GetScreenHeight();
    if (w < 1.0f) {
        w = 1.0f;
    }
    if (h < 1.0f) {
        h = 1.0f;
    }

    float ui = w / 600.0f;
    float pad = w * 0.03f;
    int title_size = (int)lroundf(30.0f * ui);
    int score_size = (int)lroundf(42.0f * ui);
    int small_size = (int)lroundf(18.0f * ui);
    if (title_size < 18) {
        title_size = 18;
    }
    if (score_size < 22) {
        score_size = 22;
    }
    if (small_size < 12) {
        small_size = 12;
    }

    float title_y = pad * 0.35f;
    float score_y = title_y + (float)title_size * 1.15f;
    float header = score_y + (float)score_size + pad * 0.45f;

    float btn = fminf(w * 0.18f, h * 0.068f);
    if (btn < 44.0f) {
        btn = 44.0f;
    }
    float gap = btn * 0.14f;
    float cross = btn * 3.0f + gap * 2.0f;
    float footer_h = (float)small_size * 1.8f;
    float bottom = pad + cross + footer_h + pad;

    float avail_h = h - header - bottom;
    if (avail_h < h * 0.30f) {
        avail_h = h * 0.30f;
    }
    float avail_w = w - pad * 2.0f;

    float table_w = avail_h * (AH_WORLD_W / AH_WORLD_H);
    if (table_w > avail_w) {
        table_w = avail_w;
    }
    if (table_w < 1.0f) {
        table_w = avail_w;
    }
    float table_h = table_w * (AH_WORLD_H / AH_WORLD_W);

    float table_x = (w - table_w) * 0.5f;
    float table_y = header + (avail_h - table_h) * 0.5f;

    layout->table = (Rectangle){table_x, table_y, table_w, table_h};
    layout->scale = table_w / AH_WORLD_W;
    layout->pad = pad;
    layout->title_y = title_y;
    layout->score_y = score_y;
    layout->title_size = title_size;
    layout->score_size = score_size;
    layout->small_size = small_size;

    float cross_x = (w - cross) * 0.5f;
    float cross_y = h - bottom + pad;
    float step = btn + gap;
    layout->buttons[AH_PAD_UP] =
        (Rectangle){cross_x + step, cross_y, btn, btn};
    layout->buttons[AH_PAD_LEFT] =
        (Rectangle){cross_x, cross_y + step, btn, btn};
    layout->buttons[AH_PAD_RIGHT] =
        (Rectangle){cross_x + step * 2.0f, cross_y + step, btn, btn};
    layout->buttons[AH_PAD_DOWN] =
        (Rectangle){cross_x + step, cross_y + step * 2.0f, btn, btn};
}

static Vector2 world_to_screen(const ah_android_layout_t *layout, float x,
                               float y)
{
    return (Vector2){layout->table.x + x * layout->scale,
                     layout->table.y + y * layout->scale};
}

static float world_len(const ah_android_layout_t *layout, float value)
{
    return value * layout->scale;
}

static void draw_text_at_center(const char *text, float cx, float y, int size,
                                Color color)
{
    int width = MeasureText(text, size);
    DrawText(text, (int)(cx - (float)width * 0.5f), (int)y, size, color);
}

static void draw_scoreboard(const ah_android_layout_t *layout,
                            const ah_render_view_t *view)
{
    unsigned score0 = 0;
    unsigned score1 = 0;
    if (view->has_state) {
        score0 = view->state.score0;
        score1 = view->state.score1;
    }

    float cx = (float)GetScreenWidth() * 0.5f;
    draw_text_at_center("AIR HOCKEY", cx, layout->title_y, layout->title_size,
                        RAYWHITE);

    const char *rule = "FIRST TO 7";
    int rule_w = MeasureText(rule, layout->small_size);
    DrawText(rule, GetScreenWidth() - rule_w - (int)layout->pad,
             (int)(layout->title_y +
                   (float)(layout->title_size - layout->small_size) * 0.5f),
             layout->small_size, Fade(RAYWHITE, 0.55f));

    char left[32];
    char right[32];
    snprintf(left, sizeof(left), "P1  %u", score0);
    snprintf(right, sizeof(right), "%u  P2", score1);

    const char *separator = ":";
    int left_w = MeasureText(left, layout->score_size);
    int sep_w = MeasureText(separator, layout->score_size);
    int right_w = MeasureText(right, layout->score_size);
    int gap = (int)((float)layout->score_size * 0.35f);
    int total = left_w + gap + sep_w + gap + right_w;
    int x = (int)(cx - (float)total * 0.5f);
    int y = (int)layout->score_y;

    DrawText(left, x, y, layout->score_size, COLOR_P1);
    x += left_w + gap;
    DrawText(separator, x, y, layout->score_size, Fade(RAYWHITE, 0.65f));
    x += sep_w + gap;
    DrawText(right, x, y, layout->score_size, COLOR_P2);
}

static void draw_table(const ah_android_layout_t *layout)
{
    Rectangle table = layout->table;
    float rim = world_len(layout, 8.0f);
    float edge = fmaxf(2.0f, world_len(layout, 1.8f));
    Rectangle outer = {table.x - rim, table.y - rim, table.width + rim * 2.0f,
                       table.height + rim * 2.0f};

    DrawRectangleRounded(outer, 0.035f, 10, COLOR_OUTER);
    DrawRectangleRounded(table, 0.025f, 10, COLOR_TABLE);
    DrawRectangleRoundedLinesEx(table, 0.025f, 10, edge, COLOR_EDGE);

    /* Center line and face-off circle. */
    float center_y = table.y + table.height * 0.5f;
    DrawLineEx((Vector2){table.x, center_y},
               (Vector2){table.x + table.width, center_y}, edge, COLOR_LINE);
    Vector2 center = {table.x + table.width * 0.5f, center_y};
    DrawCircleLines((int)center.x, (int)center.y, world_len(layout, 72.0f),
                    COLOR_LINE);
    DrawCircleV(center, fmaxf(3.0f, world_len(layout, 3.0f)),
                Fade(RAYWHITE, 0.45f));

    /* Faint center watermark. */
    const char *watermark = "AIR HOCKEY";
    int watermark_size = (int)world_len(layout, 48.0f);
    if (watermark_size >= 12) {
        int watermark_w = MeasureText(watermark, watermark_size);
        DrawText(watermark, (int)(center.x - (float)watermark_w * 0.5f),
                 (int)(center.y - (float)watermark_size * 0.5f),
                 watermark_size, Fade(RAYWHITE, 0.035f));
    }

    float goal_x =
        table.x + (AH_WORLD_W - AH_GOAL_WIDTH) * 0.5f * layout->scale;
    float goal_w = AH_GOAL_WIDTH * layout->scale;
    float crease_h = world_len(layout, 86.0f);
    float crease_line = fmaxf(1.0f, world_len(layout, 1.2f));

    /* Top goal belongs to player 2 (blue). Bottom goal to player 1 (orange). */
    Rectangle top_crease = {goal_x, table.y, goal_w, crease_h};
    Rectangle bottom_crease = {goal_x, table.y + table.height - crease_h,
                               goal_w, crease_h};
    DrawRectangleRec(top_crease, Fade(COLOR_P2, 0.075f));
    DrawRectangleRec(bottom_crease, Fade(COLOR_P1, 0.075f));
    DrawRectangleLinesEx(top_crease, crease_line, Fade(COLOR_P2, 0.32f));
    DrawRectangleLinesEx(bottom_crease, crease_line, Fade(COLOR_P1, 0.32f));

    float goal_bar = fmaxf(4.0f, world_len(layout, 4.0f));
    DrawRectangle((int)goal_x, (int)(table.y - goal_bar), (int)goal_w,
                  (int)goal_bar, COLOR_P2);
    DrawRectangle((int)goal_x, (int)(table.y + table.height), (int)goal_w,
                  (int)goal_bar, COLOR_P1);
    float goal_dot = fmaxf(3.0f, world_len(layout, 3.0f));
    DrawCircleV((Vector2){goal_x, table.y}, goal_dot, COLOR_P2);
    DrawCircleV((Vector2){goal_x + goal_w, table.y}, goal_dot, COLOR_P2);
    DrawCircleV((Vector2){goal_x, table.y + table.height}, goal_dot, COLOR_P1);
    DrawCircleV((Vector2){goal_x + goal_w, table.y + table.height}, goal_dot,
                COLOR_P1);

    Rectangle inner = {table.x + rim, table.y + rim, table.width - rim * 2.0f,
                       table.height - rim * 2.0f};
    DrawRectangleLinesEx(inner, 1.0f, Fade(RAYWHITE, 0.055f));
}

static void draw_paddle(const ah_android_layout_t *layout, int id,
                        Vector2 position, bool is_you)
{
    Color color = (id == 0) ? COLOR_P1 : COLOR_P2;
    float radius = world_len(layout, AH_PADDLE_RADIUS);

    DrawCircleV((Vector2){position.x + 3.0f, position.y + 6.0f}, radius,
                Fade(BLACK, 0.32f));
    DrawCircleV(position, radius, color);
    DrawCircleV(position, radius * 0.58f, Fade(WHITE, 0.22f));
    DrawCircleLines((int)position.x, (int)position.y, radius,
                    Fade(WHITE, 0.45f));

    if (is_you) {
        DrawCircleLines((int)position.x, (int)position.y,
                        radius + fmaxf(2.0f, world_len(layout, 2.0f)), RAYWHITE);
    }
}

static void draw_players_and_puck(const ah_android_layout_t *layout,
                                  const ah_render_view_t *view)
{
    if (!view->has_state) {
        return;
    }

    Vector2 puck =
        world_to_screen(layout, view->state.puck_x, view->state.puck_y);
    float puck_r = world_len(layout, AH_PUCK_RADIUS);

    DrawCircleV((Vector2){puck.x + 3.0f, puck.y + 5.0f}, puck_r,
                Fade(BLACK, 0.35f));
    DrawCircleV(puck, puck_r, COLOR_PUCK);
    DrawCircleV(puck, puck_r * 0.52f, (Color){145, 174, 199, 255});
    DrawCircleLines((int)puck.x, (int)puck.y, puck_r, Fade(RAYWHITE, 0.7f));

    for (int id = 0; id < 2; id++) {
        Vector2 paddle = world_to_screen(layout, view->state.paddle_x[id],
                                         view->state.paddle_y[id]);
        draw_paddle(layout, id, paddle, view->player_id == id);
    }
}

static void draw_banner(const ah_android_layout_t *layout, const char *title,
                        const char *subtitle, Color title_color)
{
    Rectangle table = layout->table;
    int title_size = (int)((float)layout->title_size * 0.72f);
    int subtitle_size = layout->small_size;
    if (title_size < 16) {
        title_size = 16;
    }

    float banner_h = (float)title_size * 1.5f +
                     (subtitle != NULL ? (float)subtitle_size * 1.7f : 0.0f);
    float banner_w = table.width * 0.92f;
    Rectangle banner = {table.x + (table.width - banner_w) * 0.5f,
                        table.y + (table.height - banner_h) * 0.5f, banner_w,
                        banner_h};

    DrawRectangleRounded(banner, 0.12f, 12, Fade(COLOR_OUTER, 0.94f));
    DrawRectangleRoundedLinesEx(banner, 0.12f, 12,
                                fmaxf(1.5f, world_len(layout, 1.0f)),
                                Fade(RAYWHITE, 0.22f));
    draw_text_at_center(title, banner.x + banner.width * 0.5f,
                        banner.y + banner_h * 0.16f, title_size, title_color);
    if (subtitle != NULL) {
        draw_text_at_center(subtitle, banner.x + banner.width * 0.5f,
                            banner.y + banner_h * 0.16f +
                                (float)title_size * 1.25f,
                            subtitle_size, Fade(RAYWHITE, 0.72f));
    }
}

static void draw_status(const ah_android_layout_t *layout,
                        const ah_render_view_t *view)
{
    if (view->protocol_error) {
        draw_banner(layout, "PROTOCOL MISMATCH",
                    "Client and server use different protocol versions.", RED);
        return;
    }

    if (view->server_full) {
        draw_banner(layout, "SERVER FULL",
                    "Waiting for one of the two players to leave...", YELLOW);
        return;
    }

    if (!view->network_ok) {
        if (!view->has_state) {
            draw_banner(layout, "CONNECTING TO SERVER", view->server_display,
                        RAYWHITE);
        } else {
            draw_banner(layout, "CONNECTION LOST",
                        "Reconnecting to the server...", YELLOW);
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
        draw_banner(layout, title, "A new match starts automatically.",
                    GOLD);
        return;
    }

    if (view->state.status == AH_STATUS_WAITING || view->state.connected < 2) {
        char subtitle[64];
        snprintf(subtitle, sizeof(subtitle), "%u / 2 players connected",
                 (unsigned)view->state.connected);
        draw_banner(layout, "WAITING FOR OPPONENT", subtitle, RAYWHITE);
    }
}

static void draw_arrow(const Rectangle *button, int direction, bool down)
{
    Color color = down ? RAYWHITE : Fade(RAYWHITE, 0.82f);
    float cx = button->x + button->width * 0.5f;
    float cy = button->y + button->height * 0.5f;
    float a = button->width * 0.26f;

    Vector2 p1;
    Vector2 p2;
    Vector2 p3;
    if (direction == AH_PAD_UP) {
        p1 = (Vector2){cx, cy - a};
        p2 = (Vector2){cx - a * 0.85f, cy + a * 0.6f};
        p3 = (Vector2){cx + a * 0.85f, cy + a * 0.6f};
    } else if (direction == AH_PAD_DOWN) {
        p1 = (Vector2){cx, cy + a};
        p2 = (Vector2){cx + a * 0.85f, cy - a * 0.6f};
        p3 = (Vector2){cx - a * 0.85f, cy - a * 0.6f};
    } else if (direction == AH_PAD_LEFT) {
        p1 = (Vector2){cx - a, cy};
        p2 = (Vector2){cx + a * 0.6f, cy + a * 0.85f};
        p3 = (Vector2){cx + a * 0.6f, cy - a * 0.85f};
    } else {
        p1 = (Vector2){cx + a, cy};
        p2 = (Vector2){cx - a * 0.6f, cy - a * 0.85f};
        p3 = (Vector2){cx - a * 0.6f, cy + a * 0.85f};
    }

    DrawTriangle(p1, p2, p3, color);
}

static void draw_pad(const ah_android_layout_t *layout, unsigned pressed)
{
    for (int i = 0; i < AH_PAD_COUNT; i++) {
        const Rectangle *button = &layout->buttons[i];
        bool down = (pressed & (1u << i)) != 0;
        Color fill = down ? COLOR_BUTTON_DOWN : Fade(COLOR_BUTTON, 0.92f);
        Color line = down ? RAYWHITE : Fade(COLOR_EDGE, 0.85f);

        DrawRectangleRounded(*button, 0.22f, 10, fill);
        DrawRectangleRoundedLinesEx(*button, 0.22f, 10,
                                    fmaxf(1.5f, layout->pad * 0.08f), line);
        draw_arrow(button, i, down);
    }
}

static void draw_footer(const ah_android_layout_t *layout,
                        const ah_render_view_t *view)
{
    const Rectangle *down = &layout->buttons[AH_PAD_DOWN];
    float y = down->y + down->height + layout->pad * 0.15f;
    const char *text;
    Color color;

    if (view->player_id == 0) {
        text = "P1  -  hold the arrows to move";
        color = COLOR_P1;
    } else if (view->player_id == 1) {
        text = "P2  -  hold the arrows to move";
        color = COLOR_P2;
    } else {
        text = "Hold the arrows to move";
        color = Fade(RAYWHITE, 0.45f);
    }

    draw_text_at_center(text, (float)GetScreenWidth() * 0.5f, y,
                        layout->small_size, color);
}

void ah_render_draw(const ah_render_view_t *view,
                    const ah_android_layout_t *layout,
                    unsigned pressed_buttons)
{
    ClearBackground(COLOR_BACKGROUND);
    draw_scoreboard(layout, view);
    draw_table(layout);
    draw_players_and_puck(layout, view);
    draw_status(layout, view);
    draw_pad(layout, pressed_buttons);
    draw_footer(layout, view);
}
