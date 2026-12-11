#define _POSIX_C_SOURCE 200809L

#include "net.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void send_packet(const ah_net_t *net, const uint8_t *packet, size_t len)
{
    if (net->fd < 0) {
        return;
    }
    ssize_t sent;
    do {
        sent = send(net->fd, packet, len, 0);
    } while (sent < 0 && errno == EINTR);

    /* UDP is best-effort. A missing server or full socket buffer is not
     * fatal; the handshake/input loop simply retries later. */
}

bool ah_net_open(ah_net_t *net, const char *host, uint16_t port)
{
    memset(net, 0, sizeof(*net));
    net->fd = -1;

    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%u", (unsigned)port);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    struct addrinfo *result = NULL;
    int rc = getaddrinfo(host, port_text, &hints, &result);
    if (rc != 0) {
        fprintf(stderr, "Cannot resolve %s: %s\n", host, gai_strerror(rc));
        return false;
    }

    int fd = -1;
    for (struct addrinfo *it = result; it != NULL; it = it->ai_next) {
        fd = socket(it->ai_family, it->ai_socktype, it->ai_protocol);
        if (fd < 0) {
            continue;
        }

        int flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            close(fd);
            fd = -1;
            continue;
        }

        /* Connecting a UDP socket filters incoming packets to this server
         * and lets normal send()/recv() calls be used. */
        if (connect(fd, it->ai_addr, it->ai_addrlen) == 0) {
            net->server = *(const struct sockaddr_in *)it->ai_addr;
            break;
        }
        close(fd);
        fd = -1;
    }

    freeaddrinfo(result);
    if (fd < 0) {
        fprintf(stderr, "Cannot connect UDP socket to %s:%u\n", host,
                (unsigned)port);
        return false;
    }

    net->fd = fd;
    net->input_seq = 0;
    return true;
}

void ah_net_close(ah_net_t *net)
{
    if (net->fd >= 0) {
        close(net->fd);
        net->fd = -1;
    }
}

void ah_net_send_hello(ah_net_t *net)
{
    uint8_t packet[AH_MAX_PACKET_SIZE];
    size_t len = ah_pack_hello(packet);
    send_packet(net, packet, len);
}

void ah_net_send_input(ah_net_t *net, int8_t axis_x, int8_t axis_y)
{
    uint8_t packet[AH_MAX_PACKET_SIZE];
    net->input_seq++;
    size_t len = ah_pack_input(packet, net->input_seq, axis_x, axis_y);
    send_packet(net, packet, len);
}

void ah_net_send_quit(ah_net_t *net)
{
    uint8_t packet[AH_MAX_PACKET_SIZE];
    size_t len = ah_pack_quit(packet);
    send_packet(net, packet, len);
}

void ah_net_poll(ah_net_t *net, ah_net_events_t *events)
{
    memset(events, 0, sizeof(*events));
    if (net->fd < 0) {
        return;
    }

    for (;;) {
        uint8_t packet[AH_MAX_PACKET_SIZE];
        ssize_t received = recv(net->fd, packet, sizeof(packet), 0);
        if (received < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            /* For a connected UDP socket Linux may report an ICMP port
             * unreachable error here. Treat it as a dropped packet. */
            break;
        }

        size_t len = (size_t)received;
        uint8_t type = 0;
        if (!ah_parse_header(packet, len, &type)) {
            continue;
        }

        if (type == AH_MSG_WELCOME) {
            ah_welcome_t welcome;
            if (ah_parse_welcome(packet, len, &welcome)) {
                events->welcome = welcome;
                events->got_welcome = true;
            }
        } else if (type == AH_MSG_STATE) {
            ah_state_t state;
            if (ah_parse_state(packet, len, &state)) {
                events->state = state;
                events->got_state = true;
            }
        }
    }
}
