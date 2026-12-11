#ifndef AH_NET_H
#define AH_NET_H

#include <netinet/in.h>
#include <stdbool.h>
#include <stdint.h>

#include "protocol.h"

typedef struct ah_net {
    int fd;
    struct sockaddr_in server;
    uint32_t input_seq;
} ah_net_t;

typedef struct ah_net_events {
    bool got_welcome;
    ah_welcome_t welcome;
    bool got_state;
    ah_state_t state;
} ah_net_events_t;

bool ah_net_open(ah_net_t *net, const char *host, uint16_t port);
void ah_net_close(ah_net_t *net);
void ah_net_send_hello(ah_net_t *net);
void ah_net_send_input(ah_net_t *net, int8_t axis_x, int8_t axis_y);
void ah_net_send_quit(ah_net_t *net);
void ah_net_poll(ah_net_t *net, ah_net_events_t *events);

#endif /* AH_NET_H */
