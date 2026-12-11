/*
 * Air Hockey - shared wire protocol (server copy).
 *
 * This file is intentionally duplicated in client/include/protocol.h.
 * Keep both copies byte-for-byte identical when changing the protocol.
 *
 * All multi-byte integers are little-endian. No C struct is ever sent
 * directly: each message is serialized field-by-field.
 *
 * Common header (4 bytes):
 *   u16 magic   = AH_PROTO_MAGIC
 *   u8  version = AH_PROTO_VERSION
 *   u8  type
 */
#ifndef AH_PROTOCOL_H
#define AH_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define AH_PROTO_MAGIC 0x4841u /* bytes 'A', 'H' on the wire */
#define AH_PROTO_VERSION 1u

/* Shared table/game constants so both sides agree on coordinates. */
#define AH_WORLD_W 600.0f
#define AH_WORLD_H 1000.0f
#define AH_PADDLE_RADIUS 32.0f
#define AH_PUCK_RADIUS 18.0f
#define AH_GOAL_WIDTH 220.0f
#define AH_WIN_SCORE 7

/* Position and velocity are sent in tenths of a world unit. */
#define AH_POS_SCALE 10.0f
#define AH_VEL_SCALE 10.0f

#define AH_MAX_PACKET_SIZE 64

enum ah_message_type {
    AH_MSG_HELLO = 1,   /* client -> server, 4 bytes  */
    AH_MSG_WELCOME = 2, /* server -> client, 8 bytes  */
    AH_MSG_INPUT = 3,   /* client -> server, 10 bytes */
    AH_MSG_STATE = 4,   /* server -> client, 29 bytes */
    AH_MSG_QUIT = 5     /* client -> server, 4 bytes  */
};

enum ah_welcome_result {
    AH_WELCOME_OK = 0,
    AH_WELCOME_FULL = 1,
    AH_WELCOME_VERSION = 2
};

typedef enum ah_game_status {
    AH_STATUS_WAITING = 0,
    AH_STATUS_PLAYING = 1,
    AH_STATUS_GAME_OVER = 2
} ah_game_status;

typedef struct ah_welcome {
    uint8_t player_id; /* 0 or 1, or 0xFF when no slot was assigned */
    uint8_t result;    /* enum ah_welcome_result */
    uint8_t status;    /* current game status */
    uint8_t connected; /* connected player count, 0..2 */
} ah_welcome_t;

typedef struct ah_input {
    uint32_t seq;
    int8_t axis_x; /* -1, 0 or 1 */
    int8_t axis_y; /* -1, 0 or 1 */
} ah_input_t;

typedef struct ah_state {
    uint32_t tick;
    uint8_t status;
    uint8_t connected;
    uint8_t winner; /* 0, 1, or 0xFF if nobody has won */
    uint8_t score0;
    uint8_t score1;
    float puck_x;
    float puck_y;
    float puck_vx;
    float puck_vy;
    float paddle_x[2];
    float paddle_y[2];
} ah_state_t;

#define AH_HELLO_SIZE 4u
#define AH_WELCOME_SIZE 8u
#define AH_INPUT_SIZE 10u
#define AH_STATE_SIZE 29u
#define AH_QUIT_SIZE 4u

/* ------------------------------------------------------------------ */
/* Little-endian serialization helpers                                 */
/* ------------------------------------------------------------------ */

static inline void ah_put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static inline uint16_t ah_get_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline void ah_put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static inline uint32_t ah_get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Explicit two's-complement conversion avoids relying on raw structs. */
static inline void ah_put_i16(uint8_t *p, int16_t v)
{
    ah_put_u16(p, (uint16_t)v);
}

static inline int16_t ah_get_i16(const uint8_t *p)
{
    uint16_t u = ah_get_u16(p);
    return (u & 0x8000u) ? (int16_t)((int32_t)u - 0x10000) : (int16_t)u;
}

static inline int8_t ah_get_i8(const uint8_t *p)
{
    uint8_t u = *p;
    return (u & 0x80u) ? (int8_t)((int16_t)u - 256) : (int8_t)u;
}

static inline uint16_t ah_quantize_pos(float v)
{
    float scaled = v * AH_POS_SCALE;
    if (scaled <= 0.0f) {
        return 0;
    }
    if (scaled >= 65535.0f) {
        return 65535u;
    }
    return (uint16_t)(scaled + 0.5f);
}

static inline int16_t ah_quantize_vel(float v)
{
    float scaled = v * AH_VEL_SCALE;
    if (scaled <= -32768.0f) {
        return (int16_t)-32768;
    }
    if (scaled >= 32767.0f) {
        return (int16_t)32767;
    }
    return (int16_t)(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
}

/* ------------------------------------------------------------------ */
/* Header + pack/parse functions                                       */
/* ------------------------------------------------------------------ */

static inline size_t ah_pack_header(uint8_t *buf, uint8_t type)
{
    ah_put_u16(buf, AH_PROTO_MAGIC);
    buf[2] = AH_PROTO_VERSION;
    buf[3] = type;
    return 4;
}

static inline bool ah_parse_header(const uint8_t *buf, size_t len,
                                   uint8_t *type)
{
    if (len < 4 || ah_get_u16(buf) != AH_PROTO_MAGIC ||
        buf[2] != AH_PROTO_VERSION) {
        return false;
    }
    *type = buf[3];
    return true;
}

static inline size_t ah_pack_hello(uint8_t *buf)
{
    return ah_pack_header(buf, AH_MSG_HELLO);
}

static inline size_t ah_pack_quit(uint8_t *buf)
{
    return ah_pack_header(buf, AH_MSG_QUIT);
}

static inline size_t ah_pack_input(uint8_t *buf, uint32_t seq, int8_t axis_x,
                                   int8_t axis_y)
{
    size_t n = ah_pack_header(buf, AH_MSG_INPUT);
    ah_put_u32(buf + n, seq);
    n += 4;
    buf[n++] = (uint8_t)axis_x;
    buf[n++] = (uint8_t)axis_y;
    return n;
}

static inline bool ah_parse_input(const uint8_t *buf, size_t len,
                                  ah_input_t *out)
{
    if (len != AH_INPUT_SIZE) {
        return false;
    }
    out->seq = ah_get_u32(buf + 4);
    out->axis_x = ah_get_i8(buf + 8);
    out->axis_y = ah_get_i8(buf + 9);
    if (out->axis_x < -1 || out->axis_x > 1 || out->axis_y < -1 ||
        out->axis_y > 1) {
        return false;
    }
    return true;
}

static inline size_t ah_pack_welcome(uint8_t *buf, uint8_t player_id,
                                     uint8_t result, uint8_t status,
                                     uint8_t connected)
{
    size_t n = ah_pack_header(buf, AH_MSG_WELCOME);
    buf[n++] = player_id;
    buf[n++] = result;
    buf[n++] = status;
    buf[n++] = connected;
    return n;
}

static inline bool ah_parse_welcome(const uint8_t *buf, size_t len,
                                    ah_welcome_t *out)
{
    if (len != AH_WELCOME_SIZE) {
        return false;
    }
    out->player_id = buf[4];
    out->result = buf[5];
    out->status = buf[6];
    out->connected = buf[7];
    if (out->result > AH_WELCOME_VERSION || out->status > AH_STATUS_GAME_OVER ||
        out->connected > 2) {
        return false;
    }
    if (out->player_id != 0xFF && out->player_id > 1) {
        return false;
    }
    return true;
}

static inline size_t ah_pack_state(uint8_t *buf, const ah_state_t *s)
{
    size_t n = ah_pack_header(buf, AH_MSG_STATE);
    ah_put_u32(buf + n, s->tick);
    n += 4;
    buf[n++] = s->status;
    buf[n++] = s->connected;
    buf[n++] = s->winner;
    buf[n++] = s->score0;
    buf[n++] = s->score1;
    ah_put_u16(buf + n, ah_quantize_pos(s->puck_x));
    n += 2;
    ah_put_u16(buf + n, ah_quantize_pos(s->puck_y));
    n += 2;
    ah_put_i16(buf + n, ah_quantize_vel(s->puck_vx));
    n += 2;
    ah_put_i16(buf + n, ah_quantize_vel(s->puck_vy));
    n += 2;
    ah_put_u16(buf + n, ah_quantize_pos(s->paddle_x[0]));
    n += 2;
    ah_put_u16(buf + n, ah_quantize_pos(s->paddle_y[0]));
    n += 2;
    ah_put_u16(buf + n, ah_quantize_pos(s->paddle_x[1]));
    n += 2;
    ah_put_u16(buf + n, ah_quantize_pos(s->paddle_y[1]));
    n += 2;
    return n;
}

static inline bool ah_parse_state(const uint8_t *buf, size_t len,
                                  ah_state_t *out)
{
    if (len != AH_STATE_SIZE || buf[8] > AH_STATUS_GAME_OVER ||
        buf[9] > 2 || (buf[10] != 0xFF && buf[10] > 1) ||
        buf[11] > AH_WIN_SCORE || buf[12] > AH_WIN_SCORE) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    out->tick = ah_get_u32(buf + 4);
    out->status = buf[8];
    out->connected = buf[9];
    out->winner = buf[10];
    out->score0 = buf[11];
    out->score1 = buf[12];
    out->puck_x = (float)ah_get_u16(buf + 13) / AH_POS_SCALE;
    out->puck_y = (float)ah_get_u16(buf + 15) / AH_POS_SCALE;
    out->puck_vx = (float)ah_get_i16(buf + 17) / AH_VEL_SCALE;
    out->puck_vy = (float)ah_get_i16(buf + 19) / AH_VEL_SCALE;
    out->paddle_x[0] = (float)ah_get_u16(buf + 21) / AH_POS_SCALE;
    out->paddle_y[0] = (float)ah_get_u16(buf + 23) / AH_POS_SCALE;
    out->paddle_x[1] = (float)ah_get_u16(buf + 25) / AH_POS_SCALE;
    out->paddle_y[1] = (float)ah_get_u16(buf + 27) / AH_POS_SCALE;
    return true;
}

#endif /* AH_PROTOCOL_H */
