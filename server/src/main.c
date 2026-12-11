#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "game.h"
#include "protocol.h"

#define DEFAULT_PORT 5000
#define TICK_DT (1.0 / 60.0)
#define PLAYER_TIMEOUT_SECONDS 5.0
#define MAX_CATCHUP_TICKS 5

typedef struct client_slot {
    bool active;
    struct sockaddr_in addr;
    double last_seen;
    uint32_t last_input_seq;
    bool has_input_seq;
} client_slot_t;

typedef struct server {
    int fd;
    ah_game_t game;
    client_slot_t clients[2];
} server_t;

static volatile sig_atomic_t g_running = 1;

static void handle_signal(int signum)
{
    (void)signum;
    g_running = 0;
}

static double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static void print_usage(const char *program)
{
    fprintf(stderr, "Usage: %s [port]\n", program);
    fprintf(stderr, "  port  UDP port to listen on (default %d)\n",
            DEFAULT_PORT);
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

static bool endpoint_equal(const struct sockaddr_in *a,
                           const struct sockaddr_in *b)
{
    return a->sin_family == b->sin_family &&
           a->sin_addr.s_addr == b->sin_addr.s_addr &&
           a->sin_port == b->sin_port;
}

static int find_client(const server_t *server,
                       const struct sockaddr_in *addr)
{
    for (int i = 0; i < 2; i++) {
        if (server->clients[i].active &&
            endpoint_equal(&server->clients[i].addr, addr)) {
            return i;
        }
    }
    return -1;
}

static uint8_t connected_count(const server_t *server)
{
    return (uint8_t)((server->game.connected[0] ? 1 : 0) +
                     (server->game.connected[1] ? 1 : 0));
}

static void send_welcome(const server_t *server,
                         const struct sockaddr_in *addr, uint8_t player_id,
                         uint8_t result)
{
    uint8_t packet[AH_MAX_PACKET_SIZE];
    size_t len = ah_pack_welcome(packet, player_id, result,
                                 (uint8_t)server->game.status,
                                 connected_count(server));
    (void)sendto(server->fd, packet, len, 0,
                 (const struct sockaddr *)addr, sizeof(*addr));
}

static void print_remote(const char *prefix, const struct sockaddr_in *addr)
{
    char ip[INET_ADDRSTRLEN] = "?";
    inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip));
    printf("%s from %s:%u\n", prefix, ip, (unsigned)ntohs(addr->sin_port));
}

static void drop_player(server_t *server, int player_id, const char *reason)
{
    if (!server->clients[player_id].active) {
        return;
    }
    printf("[server] player %d disconnected (%s)\n", player_id + 1, reason);
    server->clients[player_id].active = false;
    ah_game_remove_player(&server->game, player_id);
    fflush(stdout);
}

static void handle_hello(server_t *server, const struct sockaddr_in *from,
                         double now)
{
    int slot = find_client(server, from);
    if (slot >= 0) {
        /* Re-sent handshake, e.g. after a lost WELCOME. Resetting the input
         * sequence also lets a restarted client that reuses the same UDP
         * source port start sending inputs immediately. */
        server->clients[slot].last_seen = now;
        server->clients[slot].has_input_seq = false;
        send_welcome(server, from, (uint8_t)slot, AH_WELCOME_OK);
        return;
    }

    slot = -1;
    for (int i = 0; i < 2; i++) {
        if (!server->clients[i].active) {
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        /* The match already has two players. The client can retry later. */
        send_welcome(server, from, 0xFF, AH_WELCOME_FULL);
        return;
    }

    client_slot_t *client = &server->clients[slot];
    memset(client, 0, sizeof(*client));
    client->active = true;
    client->addr = *from;
    client->last_seen = now;
    client->has_input_seq = false;

    bool both_before = server->game.connected[0] && server->game.connected[1];
    ah_game_add_player(&server->game, slot);
    bool both_after = server->game.connected[0] && server->game.connected[1];

    print_remote("[server] player joined:", from);
    printf("[server] assigned player %d\n", slot + 1);
    if (!both_before && both_after) {
        printf("[server] match started (first to %d)\n", AH_WIN_SCORE);
    } else if (!both_after) {
        printf("[server] waiting for one more player...\n");
    }
    fflush(stdout);

    send_welcome(server, from, (uint8_t)slot, AH_WELCOME_OK);
}

static void handle_input(server_t *server, const struct sockaddr_in *from,
                         const uint8_t *packet, size_t len, double now)
{
    int slot = find_client(server, from);
    if (slot < 0) {
        return;
    }

    ah_input_t input;
    if (!ah_parse_input(packet, len, &input)) {
        return;
    }

    client_slot_t *client = &server->clients[slot];
    client->last_seen = now;

    /* Ignore duplicate/old datagrams but still count them as a heartbeat. */
    if (!client->has_input_seq ||
        (int32_t)(input.seq - client->last_input_seq) > 0) {
        client->has_input_seq = true;
        client->last_input_seq = input.seq;
        ah_game_set_input(&server->game, slot, input.axis_x, input.axis_y);
    }
}

static void handle_packet(server_t *server, const uint8_t *packet, size_t len,
                          const struct sockaddr_in *from, double now)
{
    uint8_t type = 0;
    if (!ah_parse_header(packet, len, &type)) {
        return;
    }

    switch (type) {
    case AH_MSG_HELLO:
        if (len == AH_HELLO_SIZE) {
            handle_hello(server, from, now);
        }
        break;
    case AH_MSG_INPUT:
        handle_input(server, from, packet, len, now);
        break;
    case AH_MSG_QUIT: {
        if (len != AH_QUIT_SIZE) {
            break;
        }
        int slot = find_client(server, from);
        if (slot >= 0) {
            drop_player(server, slot, "client quit");
        }
        break;
    }
    default:
        /* Unknown message types are ignored. */
        break;
    }
}

static void send_snapshots(server_t *server)
{
    ah_state_t snapshot;
    ah_game_snapshot(&server->game, &snapshot);

    uint8_t packet[AH_MAX_PACKET_SIZE];
    size_t len = ah_pack_state(packet, &snapshot);

    for (int i = 0; i < 2; i++) {
        if (!server->clients[i].active) {
            continue;
        }
        (void)sendto(server->fd, packet, len, 0,
                     (const struct sockaddr *)&server->clients[i].addr,
                     sizeof(server->clients[i].addr));
    }
}

static void check_timeouts(server_t *server, double now)
{
    for (int i = 0; i < 2; i++) {
        if (server->clients[i].active &&
            now - server->clients[i].last_seen > PLAYER_TIMEOUT_SECONDS) {
            drop_player(server, i, "timeout");
        }
    }
}

static void log_simulation_changes(const ah_game_t *game, uint8_t old_s0,
                                   uint8_t old_s1, ah_game_status old_status)
{
    bool new_match = old_status == AH_STATUS_GAME_OVER &&
                     game->status == AH_STATUS_PLAYING;
    if (!new_match &&
        (game->score[0] != old_s0 || game->score[1] != old_s1)) {
        printf("[server] score: P1 %u - %u P2\n", (unsigned)game->score[0],
               (unsigned)game->score[1]);
    }
    if (game->status == AH_STATUS_GAME_OVER &&
        old_status != AH_STATUS_GAME_OVER) {
        printf("[server] player %d wins the match\n", (int)game->winner + 1);
    } else if (game->status == AH_STATUS_PLAYING &&
               old_status == AH_STATUS_GAME_OVER) {
        printf("[server] new match started\n");
    }
    fflush(stdout);
}

int main(int argc, char **argv)
{
    uint16_t port = DEFAULT_PORT;

    if (argc > 2) {
        print_usage(argv[0]);
        return 1;
    }
    if (argc == 2) {
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if (!parse_port(argv[1], &port)) {
            fprintf(stderr, "Invalid port: %s\n", argv[1]);
            print_usage(argv[0]);
            return 1;
        }
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    server_t server;
    memset(&server, 0, sizeof(server));
    ah_game_init(&server.game);

    server.fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (server.fd < 0) {
        perror("socket");
        return 1;
    }

    int one = 1;
    if (setsockopt(server.fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) <
        0) {
        perror("setsockopt");
        close(server.fd);
        return 1;
    }

    struct sockaddr_in bind_addr;
    memset(&bind_addr, 0, sizeof(bind_addr));
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_addr.sin_port = htons(port);
    if (bind(server.fd, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0) {
        perror("bind");
        close(server.fd);
        return 1;
    }

    int flags = fcntl(server.fd, F_GETFL, 0);
    if (flags < 0 || fcntl(server.fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl");
        close(server.fd);
        return 1;
    }

    printf("[server] authoritative air hockey server\n");
    printf("[server] listening on UDP port %u\n", (unsigned)port);
    printf("[server] waiting for 2 players...\n");
    fflush(stdout);

    struct pollfd pfd;
    pfd.fd = server.fd;
    pfd.events = POLLIN;
    pfd.revents = 0;

    double next_tick = now_seconds();

    while (g_running) {
        double now = now_seconds();
        int timeout_ms = 0;
        if (next_tick > now) {
            double wait_ms = (next_tick - now) * 1000.0;
            if (wait_ms > 50.0) {
                wait_ms = 50.0;
            }
            timeout_ms = (int)ceil(wait_ms);
        }

        int ready = poll(&pfd, 1, timeout_ms);
        if (ready < 0 && errno != EINTR) {
            perror("poll");
            break;
        }
        if (!g_running) {
            break;
        }

        now = now_seconds();

        /* Drain all queued datagrams. Non-blocking recvfrom returns EAGAIN. */
        for (;;) {
            uint8_t packet[AH_MAX_PACKET_SIZE];
            struct sockaddr_in from;
            socklen_t from_len = sizeof(from);
            ssize_t received =
                recvfrom(server.fd, packet, sizeof(packet), 0,
                         (struct sockaddr *)&from, &from_len);
            if (received < 0) {
                if (errno == EINTR) {
                    continue;
                }
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    break;
                }
                perror("recvfrom");
                break;
            }
            handle_packet(&server, packet, (size_t)received, &from, now);
        }

        check_timeouts(&server, now);

        now = now_seconds();
        int ticks = 0;
        while (now + 1e-9 >= next_tick && ticks < MAX_CATCHUP_TICKS) {
            uint8_t old_s0 = server.game.score[0];
            uint8_t old_s1 = server.game.score[1];
            ah_game_status old_status = server.game.status;

            ah_game_tick(&server.game, (float)TICK_DT);
            log_simulation_changes(&server.game, old_s0, old_s1, old_status);
            send_snapshots(&server);

            next_tick += TICK_DT;
            ticks++;
        }

        /* If we fell far behind, skip missed ticks instead of spiraling. */
        if (ticks == MAX_CATCHUP_TICKS && now >= next_tick) {
            next_tick = now;
        }
    }

    printf("\n[server] shutting down\n");
    close(server.fd);
    return 0;
}
