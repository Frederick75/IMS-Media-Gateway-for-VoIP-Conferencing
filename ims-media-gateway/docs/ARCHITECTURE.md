# Architecture

## High-level

```
            +----------------------+
            |   MRFC (Control)     |
            |  (mock TCP binding)  |
            +----------+-----------+
                       |
                       | MRFC commands
                       v
+---------------------------------------------------+
|                IMS Media Gateway                  |
|                                                   |
|  +-------------------+     +-------------------+  |
|  | ConferenceManager |     |   CallManager     |  |
|  +---------+---------+     +---------+---------+  |
|            |                         |            |
|            | participants/calls      |            |
|            v                         v            |
|      +-----------+           +---------------+    |
|      | MixerEngine|          | 1:1 Bridge    |    |
|      +-----+------+           +------+--------+    |
|            ^                         ^            |
|            | PCM frames              | RTP payload |
|  +---------+-------------------------+---------+  |
|  |                MediaRouter                  |  |
|  |  - 5-tuple-ish routing (remote ip:port)     |  |
|  |  - per-stream JitterBuffer                  |  |
|  +-------------------+-------------------------+  |
|                      ^                            |
|                      | parsed RTP                 |
|              +-------+--------+                   |
|              | StreamingEngine|                   |
|              |  - UDP RX/TX   |                   |
|              |  - RTP parse   |                   |
|              |  - SRTP hooks  |                   |
|              +----------------+                   |
|                                                   |
|  +-------------------+                            |
|  |  HealthManager    | -> Telemetry snapshot      |
|  +-------------------+                            |
+---------------------------------------------------+
```

## RTP demux and jitter buffering

- The RX loop parses RTP packets and identifies the remote endpoint as `(src_ip, src_port)`.
- `MediaRouter` maps `(src_ip, src_port)` to a conference participant or a call leg.
- For conferences, payload frames are pushed into a small RTP `JitterBuffer` keyed by RTP sequence.
- On each mixer tick, jitter buffers release in-order frames which are fed into `MixerEngine`.

## Mixing scheduler

- `MgwService::mixer_tick()` runs every `media.frame_ms`.
- It releases jittered frames into `MixerEngine`.
- For each conference, it pops one mixed frame and transmits it to each participant.

## SRTP hook points

- `StreamingEngine` calls `ISrtpContext::unprotect()` on received packets.
- `StreamingEngine` calls `ISrtpContext::protect()` on outbound packets.
- This repo provides `NullSrtpContext` by default. Bind libsrtp2 in production.
