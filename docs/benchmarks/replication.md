# Replication bandwidth (December 2026)

How many bytes the server sends one client, with complete snapshots (the whole replicated world every time) and with
deltas (what changed since the last snapshot the client applied whole, NET-20, #199). The numbers decide whether
quantization (NET-42) and a lower default `snapshotRate` are worth it (NET-21, #200).

## How to reproduce

```sh
xmake f -y --Tests=y && xmake build -y replication-tests
xmake test -v 'replication-tests/*' | grep '\[bandwidth\]'
```

The tests are `ReplicationBandwidth.*` in `tests/replication/ConvergenceTests.cpp`. They run the server's and the
client's replication with no socket: the snapshots and the confirmations go through a link that loses 2 % of the
messages and holds each back 0 to 6 ticks (about 100 ms at most), with a fixed random seed, so the numbers are the same
on every run. Each run is 600 snapshots, 10 seconds at 60 snapshots a second (the default `snapshotRate`). What is
counted is the snapshot messages' bytes; the transport's headers (13 bytes a datagram) and the IP and UDP headers are
not.

## Results

Apple M2, macOS 26.5.2, Apple clang, release build (the bytes do not depend on the machine).

| Game | Complete snapshots | Deltas | Saved |
|---|---|---|---|
| A still level: 100 entities that never move, 8 that move every tick | 112 748 B/s | 8 468 B/s | 92 % (÷ 13) |
| A busy game: entities spawn, despawn, gain and lose components, 30 % of them move each tick | 36 472 B/s | 28 385 B/s | 22 % |

Each entity has a `Position` (two `f32`) and sometimes a `Follow` (an entity).

## Reading the numbers

- **Deltas pay for what changes, not for what exists.** A level, its walls and its pickups cost nothing once sent;
  the players cost what they move. That is the common case, and there deltas divide the bandwidth by more than ten.
- **A delta from base `B` sends everything that changed in any snapshot since `B`**, because the client may already
  hold a newer one. With 100 ms of delay a client confirms about 6 snapshots late, so a value that changes every tick is
  sent every tick, and one that changes once is sent about 6 times. That is why the busy game saves less.
- **A delta too big for one message is split into parts**, and past six it gives the complete world: a burst (a level
  loading, a thousand entities spawning at once) costs up to six messages a tick until the client has it.

## What next

- At 8.5 KB/s a client for a still level with 8 players, quantization (NET-42) is not needed for the V1.
- A lower `snapshotRate` (30 instead of 60) halves both columns; with interpolation (NET-22) it should become the
  default. To measure again then.
