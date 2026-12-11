# Authoritative Air Hockey Multiplayer

A small two-player air hockey game for Linux. The server is a standalone
authoritative C program with no graphics dependency. The desktop client and the
Android client are raylib front ends that send only movement input and render
the state they receive.

```
air-hockey/
|-- server/
|   |-- src/
|   |   |-- main.c        UDP server, lobby, input handling, snapshots
|   |   `-- game.c        fixed-step authoritative simulation
|   |-- include/
|   |   |-- game.h
|   |   `-- protocol.h
|   `-- Makefile
|-- client/
|   |-- src/
|   |   |-- main.c        window loop, keyboard polling, connection handling
|   |   |-- net.c         UDP socket + protocol parsing
|   |   `-- render.c      all raylib drawing
|   |-- include/
|   |   |-- net.h
|   |   |-- protocol.h
|   |   `-- render.h
|   `-- Makefile
|-- client-android/
|   |-- src/
|   |   |-- main.c        Android loop, touch D-pad, connection handling
|   |   |-- net.c         UDP socket + protocol parsing
|   |   `-- render.c      responsive portrait renderer + on-screen D-pad
|   |-- include/
|   |   |-- net.h
|   |   |-- protocol.h
|   |   `-- render.h
|   |-- third_party/raylib/  raylib 6.2 Android static libraries + headers
|   |-- AndroidManifest.xml
|   `-- Makefile
`-- README.md
```

`server/include/protocol.h`, `client/include/protocol.h`, and
`client-android/include/protocol.h` are intentionally identical. Keep them in
sync if the wire format is changed.

## Requirements

- Linux
- A C11 compiler (`cc`/`gcc`/`clang`) and `make`
- raylib development files for the client only
  - Arch: `sudo pacman -S raylib`
  - Debian/Ubuntu: `sudo apt install libraylib-dev`
  - The client Makefile uses `pkg-config --cflags/--libs raylib`.

The server uses only the C standard library and Linux POSIX sockets.

The Android client does not use Gradle or the Java toolchain. It needs the
Android SDK platform, build tools, and NDK r27; see the Android section below.

## Build

From the project root:

```sh
make -C server
make -C client
```

This produces:

- `server/airhockey-server`
- `client/airhockey-client`
- `client-android/airhockey.apk` (built separately, see below)

To build the Android APK, pass the address of the machine running the server:

```sh
make -C client-android SERVER_IP=192.168.1.50 SERVER_PORT=5000
```

The address is compiled into the APK; the default is `10.179.74.130:5000`.
Rebuild with a different `SERVER_IP` if the host address changes.

The Android client is packaged manually with `aapt2`, NDK clang, `zip`,
`zipalign`, and `apksigner`. There is no Gradle project. raylib 6.2 is linked
statically from `client-android/third_party/raylib/lib`.

To remove build products:

```sh
make -C server clean
make -C client clean
make -C client-android clean
```

## Run

Start the server first. The optional argument is the UDP port (default `5000`):

```sh
./server/airhockey-server 5000
```

Start exactly two clients. Arguments are `[server_ip] [port]`, both optional:

```sh
# terminal 2
./client/airhockey-client 127.0.0.1 5000

# terminal 3
./client/airhockey-client 127.0.0.1 5000
```

For a game between two machines, run the server on one machine and use its
LAN IP address in both clients. Make sure UDP port `5000` is allowed through
the firewall.

The server waits in a lobby until two players are connected. A third client
receives a "server full" response and keeps retrying. When a player leaves,
the remaining player returns to the lobby; a replacement client can join and
start a fresh match.

### Android

Install and launch the APK on a device connected over ADB:

```sh
adb install -r client-android/airhockey.apk
adb shell am start -n com.example.airhockey/android.app.NativeActivity
```

or, using the Makefile:

```sh
make -C client-android install
make -C client-android run
```

The phone and the server must be able to reach each other over UDP. The server
binds all interfaces; make sure the chosen port is allowed through the host
firewall. The app is locked to portrait and declares only the `INTERNET`
permission.

## Controls

| Input | Action |
| --- | --- |
| `W` / `A` / `S` / `D` | Move your paddle |
| Arrow keys | Move your paddle |
| On-screen arrows (Android) | Move your paddle |
| Close window / leave app | Send `QUIT` and leave |

Player 1 (P1) defends the bottom goal. Player 2 (P2) defends the top goal. The
first player to **7 goals** wins. After a short game-over delay, the server
starts a new match automatically while both players remain connected.

There is no mouse control and no client-side physics. Your local view only
shows the latest snapshot sent by the server.

## Networking Choice: UDP

UDP is used instead of TCP for these reasons:

- Game state is continuously replaced. A late snapshot is less useful than
  the next fresh snapshot, so retransmitting old state would add latency.
- Input is also time-sensitive. If one input datagram is lost, sending the
  current movement axes in the next packet is better than waiting for a
  retransmission.
- Dropping stale data avoids TCP head-of-line blocking during packet loss.

Reliability that matters is implemented at the application level:

- Clients keep retrying `HELLO` until they receive a `WELCOME`.
- Clients send inputs at 60 Hz; the server uses those as heartbeats.
- The server drops a player after 5 seconds without a valid packet.
- A client sends `QUIT` when its window closes.

Because UDP preserves datagram boundaries, there are no partial reads or
writes to handle. Every datagram is still validated for exact size, magic,
version, and field ranges before use.

## Protocol Summary

All multi-byte integers are **little-endian**. No raw C struct is transmitted;
fields are serialized and parsed explicitly.

### Common header (4 bytes)

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 2 | magic `0x4841` (bytes `41 48`, "AH") |
| 2 | 1 | protocol version (`1`) |
| 3 | 1 | message type |

### Messages

| Type | Name | Direction | Size | Payload |
| --- | --- | --- | --- | --- |
| 1 | `HELLO` | C -> S | 4 | none |
| 2 | `WELCOME` | S -> C | 8 | `player_id:u8`, `result:u8`, `status:u8`, `connected:u8` |
| 3 | `INPUT` | C -> S | 10 | `seq:u32`, `axis_x:i8`, `axis_y:i8` |
| 4 | `STATE` | S -> C | 29 | see below |
| 5 | `QUIT` | C -> S | 4 | none |

`WELCOME.player_id` is `0` or `1`, or `0xFF` if no slot was assigned.
`WELCOME.result`: `0` = OK, `1` = server full, `2` = protocol version
mismatch. `status`: `0` = waiting, `1` = playing, `2` = game over.

`INPUT` axes are each `-1`, `0`, or `1`. Diagonals are normalized by the
server. `seq` is a monotonically increasing input sequence used to ignore
duplicate or out-of-order datagrams.

`STATE` payload:

| Offset | Size | Field |
| --- | --- | --- |
| 4 | 4 | server simulation tick (`u32`) |
| 8 | 1 | status (`u8`) |
| 9 | 1 | connected player count (`u8`) |
| 10 | 1 | winner (`0`, `1`, or `0xFF`) |
| 11 | 1 | P1 score |
| 12 | 1 | P2 score |
| 13 | 2 | puck x (`u16`, tenths of a world unit) |
| 15 | 2 | puck y (`u16`, tenths) |
| 17 | 2 | puck vx (`i16`, tenths of a unit/second) |
| 19 | 2 | puck vy (`i16`, tenths) |
| 21 | 2 | P1 paddle x (`u16`, tenths) |
| 23 | 2 | P1 paddle y (`u16`, tenths) |
| 25 | 2 | P2 paddle x (`u16`, tenths) |
| 27 | 2 | P2 paddle y (`u16`, tenths) |

The world is `600 x 1000` units. Positions are quantized to 0.1 units, which
keeps the snapshot at 29 bytes while remaining visually smooth. For example,
wire value `5003` means `500.3` world units.

## Authoritative Server Model

The server owns every gameplay decision:

- It runs a fixed 60 Hz simulation loop driven by `CLOCK_MONOTONIC`.
- It validates endpoints, message sizes, and input axes.
- It moves paddles at a capped speed, restricts them to their own half, and
  resolves puck/wall and puck/paddle collisions.
- It detects goals, updates scores, serves the puck, and decides the winner.
- It sends a full state snapshot to both clients every simulation tick.
- Clients never send positions, scores, or collision outcomes; they send only
  movement axes.

Snapshots use a small amount of quantization, so the client always renders the
server's approximate authoritative position rather than running physics of its
own. The client also reconnects and re-handshakes automatically if snapshots
stop arriving for 2 seconds.

## Implementation Notes

- Simulation is single-threaded and uses non-blocking UDP plus `poll()`.
- The simulation is sub-stepped four times per tick to reduce tunneling at
  high puck speeds.
- Paddles are speed-limited, so a malicious or modified client cannot teleport
  a paddle by sending a target position.
- A puck that stops moving is reset to center after 3 seconds to avoid a
  stalemate; no point is awarded.
- Match score and player slots reset when a player disconnects.
