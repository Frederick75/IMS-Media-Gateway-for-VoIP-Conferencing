# Build & Deploy (Lab / Carrier-Grade Skeleton)

## Requirements
- Linux (tested on Ubuntu-style environments)
- CMake >= 3.16
- A C++17 compiler (g++/clang++)

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Optional: enable SRTP via libsrtp2

If `libsrtp2` is installed on your build host:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DIMS_MGW_USE_LIBSRTP2=ON
cmake --build build -j
```

Binaries:
- `build/bin/ims_mgw` (Media Gateway service)
- `build/bin/mrfc_send` (send MRFC commands to the control listener)
- `build/bin/rtp_endpoint_sim` (RTP PCM16 lab endpoint)

## Run

```bash
./build/bin/ims_mgw --config config/ims_mgw.json
```

### Control plane (MRFC mock over TCP)
By default the MGW listens for MRFC-like commands on:
- `service.control_listen_ip`
- `service.control_listen_port`

Send commands (one JSON object per line):

```bash
./build/bin/mrfc_send --json '{"cmd":"CreateConference","conf_id":"conf-1"}'
./build/bin/mrfc_send --json '{"cmd":"AddParticipant","conf_id":"conf-1","endpoint_id":"ue-a","rtp_ip":"127.0.0.1","rtp_port":50000}'
./build/bin/mrfc_send --json '{"cmd":"AddParticipant","conf_id":"conf-1","endpoint_id":"ue-b","rtp_ip":"127.0.0.1","rtp_port":50002}'
```

### Media plane (RTP)
MGW listens on:
- `service.rtp_listen_ip`
- `service.rtp_listen_port`

Simulate RTP endpoints (PCM16 payload, 20ms frames):

```bash
./build/bin/rtp_endpoint_sim --dst-ip 127.0.0.1 --dst-port 40000 --src-port 50000 --hz 440 --seconds 30
./build/bin/rtp_endpoint_sim --dst-ip 127.0.0.1 --dst-port 40000 --src-port 50002 --hz 660 --seconds 30
```

## systemd (example)
See `scripts/ims-mgw.service`.

## Notes
- RTP parsing/serialization is implemented (RTP v2, basic headers).
- SSRC-aware RTP demux: bindings are promoted from remote (ip:port) to (ip:port, SSRC) on first packet.
- Conference ingress uses per-participant jitter buffering with configurable playout delay and basic PLC/silence fill.
- Mixer produces per-participant **mix-minus** (exclude self) outputs and computes an **active speaker** per conference.
- Call ingress uses a simple 1:1 RTP bridge (new RTP headers generated on egress).
- SRTP is supported via hook points (`ISrtpContext`) and an optional libsrtp2-backed implementation.
