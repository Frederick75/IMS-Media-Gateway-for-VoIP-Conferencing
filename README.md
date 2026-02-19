# IMS Media Gateway (MRFP) — Production-Oriented C++17 Skeleton

This repository is a **telecom-grade, production-oriented skeleton** of an IMS Media Gateway / MRFP-style media processor.
It demonstrates a clean modular architecture for:
- MRFC-controlled conferencing and 1:1 calls
- RTP ingress/egress
- Jitter buffering
- Audio mixing pipeline (PCM passthrough codec)
- Health monitoring + telemetry
- SRTP hook points (no-op default)

> Note: Protocol bindings and full codec stacks are platform/vendor specific. This repo is designed to be extended.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Run

```bash
./build/bin/ims_mgw --config config/ims_mgw.json
```

## Control-plane quickstart

```bash
./build/bin/mrfc_send --json '{"cmd":"CreateConference","conf_id":"conf-1"}'
./build/bin/mrfc_send --json '{"cmd":"AddParticipant","conf_id":"conf-1","endpoint_id":"ue-a","rtp_ip":"127.0.0.1","rtp_port":50000}'
./build/bin/mrfc_send --json '{"cmd":"AddParticipant","conf_id":"conf-1","endpoint_id":"ue-b","rtp_ip":"127.0.0.1","rtp_port":50002}'
```

## Media-plane quickstart

```bash
./build/bin/rtp_endpoint_sim --dst-ip 127.0.0.1 --dst-port 40000 --src-port 50000 --hz 440 --seconds 30
./build/bin/rtp_endpoint_sim --dst-ip 127.0.0.1 --dst-port 40000 --src-port 50002 --hz 660 --seconds 30
```

## Docs
- `docs/ARCHITECTURE.md`
- `docs/BUILD_AND_DEPLOY.md`
