# Production Build & Deployment Guide — IMS Media Gateway (MRFP)

This guide describes **production-grade build, packaging, deployment, and operations** for the IMS Media Gateway service (`ims_mgw`).
It assumes you already understand IMS/MRFC/MRFP concepts and focuses on **reproducible builds**, **service hardening**, and **telecom-grade runbooks**.

---

## 1) Supported Platforms

### Build host
- Linux x86_64 (recommended: Ubuntu 22.04+/RHEL 8+)
- CMake ≥ 3.16
- Compiler: GCC ≥ 10 or Clang ≥ 12 (C++17)
- Optional: `libsrtp2` for SRTP

### Runtime host (target)
- Linux x86_64
- Systemd-based distro recommended
- Low-latency kernel **recommended** for high density (optional)

---

## 2) Repository Layout (Operational View)

- `src/` service + engines
- `include/` public headers
- `config/ims_mgw.json` runtime configuration
- `scripts/ims-mgw.service` sample systemd unit
- `docs/ARCHITECTURE.md` design and module boundaries

---

## 3) Build Types & Outputs

### Release build (recommended)
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Debug build (lab only)
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
```

### Build with SRTP (libsrtp2)
Install libsrtp2 development package first:

- Debian/Ubuntu:
```bash
sudo apt-get update
sudo apt-get install -y libsrtp2-dev
```

- RHEL/Rocky:
```bash
sudo dnf install -y libsrtp2-devel
```

Then build with:
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DIMS_MGW_USE_LIBSRTP2=ON
cmake --build build -j
```

### Primary binaries
- `ims_mgw` — Media Gateway service
- `mrfc_send` — test/control client (JSON command sender)
- `rtp_endpoint_sim` — lab RTP endpoint generator

---

## 4) Reproducible Build (Recommended Practices)

### Pin toolchain
Use containerized builds (CI) or explicit versions:
- GCC/Clang version pinned
- CMake pinned
- `libsrtp2` pinned (if enabled)

### Build determinism
- Prefer `Release` builds with explicit `CMAKE_CXX_STANDARD=17` (already enforced)
- Store build metadata:
  - git commit SHA
  - build timestamp
  - compiler version

Example:
```bash
git rev-parse HEAD > build/BUILD_GIT_SHA.txt
c++ --version     > build/BUILD_COMPILER.txt
date -u +"%Y-%m-%dT%H:%M:%SZ" > build/BUILD_UTC.txt
```

---

## 5) Packaging & Filesystem Layout

### Recommended installation paths
- Binary: `/opt/ims-mgw/bin/ims_mgw`
- Config: `/etc/ims-mgw/ims_mgw.json`
- Runtime state (optional): `/var/lib/ims-mgw/`
- Logs: journald (systemd) or `/var/log/ims-mgw/` if file logging added later

### Install steps
```bash
sudo install -d /opt/ims-mgw/bin
sudo install -d /etc/ims-mgw
sudo install -d /var/lib/ims-mgw

sudo install -m 0755 build/bin/ims_mgw /opt/ims-mgw/bin/ims_mgw
sudo install -m 0644 config/ims_mgw.json /etc/ims-mgw/ims_mgw.json
```

> Tip: keep `/etc/ims-mgw/ims_mgw.json` under configuration management (Ansible/Salt/Chef).

---

## 6) Configuration (Production Defaults)

Edit `/etc/ims-mgw/ims_mgw.json`. Key knobs:

### Networking
- `service.media_listen_ip`, `service.media_listen_port`  
  UDP socket where RTP is received.
- `service.control_listen_ip`, `service.control_listen_port`  
  TCP control listener (mock MRFC protocol).

### Playout / Jitter
- `media.frame_ms` (typically 20ms)
- `media.playout_delay_ms` (**buffer before playout starts**)
- `media.jitter.max_packets` / `media.jitter.max_age_ms`

### Mixer
- `mixer.tick_ms` (typically matches `frame_ms`)
- `mixer.max_participants` (capacity control)

### SRTP (optional)
- `service.srtp_enabled` (true/false)
- `service.srtp_master_key_hex` (AES_CM_128_HMAC_SHA1_80 master key+salt; **30 bytes = 60 hex chars**)

Operational guidance:
- Start with `playout_delay_ms = 60` for controlled networks; increase to 80–120ms for higher jitter links.
- Set `max_participants` and resource limits according to CPU budget.

---

## 7) Systemd Deployment

### Create a dedicated service account
```bash
sudo useradd --system --home /var/lib/ims-mgw --shell /usr/sbin/nologin ims-mgw || true
sudo chown -R ims-mgw:ims-mgw /var/lib/ims-mgw
```

### Install unit file
Use `scripts/ims-mgw.service` as a template.

```bash
sudo install -m 0644 scripts/ims-mgw.service /etc/systemd/system/ims-mgw.service
```

Edit the unit to point at the installed paths:

- `ExecStart=/opt/ims-mgw/bin/ims_mgw --config /etc/ims-mgw/ims_mgw.json`

Then enable and start:
```bash
sudo systemctl daemon-reload
sudo systemctl enable ims-mgw
sudo systemctl start ims-mgw
sudo systemctl status ims-mgw --no-pager
```

### Logs
```bash
journalctl -u ims-mgw -f
```

---

## 8) Security Hardening Checklist

### Network
- Allow UDP RTP port only from trusted SBC/MRF peers.
- Allow TCP control port only from MRFC/controller networks.
- Apply host firewall rules (nftables/iptables/security groups).

### Systemd hardening
In the unit file, keep/enable:
- `NoNewPrivileges=true`
- `ProtectSystem=strict`
- `ProtectHome=true`
- `PrivateTmp=true`
- `RestrictAddressFamilies=AF_INET AF_INET6`
- `CapabilityBoundingSet=` (empty if possible)

### Secrets
- SRTP master keys must be stored securely:
  - prefer secret manager / protected config distribution
  - restrict `/etc/ims-mgw/ims_mgw.json` permissions:
```bash
sudo chmod 0640 /etc/ims-mgw/ims_mgw.json
sudo chown root:ims-mgw /etc/ims-mgw/ims_mgw.json
```

---

## 9) Performance & Real-Time Tuning (Telecom Guidance)

### CPU & IRQ isolation (recommended at scale)
- Pin MGW to specific cores (systemd `CPUAffinity=`) and isolate NIC IRQs.
- Consider `isolcpus`, `nohz_full`, `rcu_nocbs` for deterministic performance.

### Socket buffers
For high RTP fan-in/out:
```bash
sudo sysctl -w net.core.rmem_max=33554432
sudo sysctl -w net.core.wmem_max=33554432
sudo sysctl -w net.core.rmem_default=262144
sudo sysctl -w net.core.wmem_default=262144
```

### File descriptor limits
```bash
sudo mkdir -p /etc/systemd/system/ims-mgw.service.d
cat <<'EOF' | sudo tee /etc/systemd/system/ims-mgw.service.d/limits.conf
[Service]
LimitNOFILE=1048576
EOF
sudo systemctl daemon-reload
sudo systemctl restart ims-mgw
```

### Clock / timing
- Prefer stable time source (chrony) to avoid drift.
- Mixer tick relies on steady timers; avoid overloaded systems.

---

## 10) Operational Health, Telemetry, and Runbooks

### Health signals
- Service logs include startup, control events, and media pipeline status.
- Telemetry JSON snapshot is emitted periodically (see `HealthManager/Telemetry`).

### Common runbooks
**Service won’t start**
- Check config path and JSON validity
- `journalctl -u ims-mgw --no-pager -n 200`

**No audio / one-way**
- Confirm RTP port reachability (firewall, routing)
- Validate endpoint RTP destination matches `media_listen_port`
- Check SSRC binding: first packet establishes SSRC-aware demux

**Conferencing distortions**
- Increase `media.playout_delay_ms`
- Verify sample rate compatibility in lab tools
- Reduce participant count or increase CPU allocation

---

## 11) CI/CD Recommendations

### Pipeline stages
1. **Build** (Release)
2. **Unit tests** (ctest)
3. **Static checks** (optional: clang-tidy, cppcheck)
4. **Package** (tar/zip or distro package)
5. **Deploy** (staging → canary → production)
6. **Smoke tests**
   - Start service
   - Create conference via `mrfc_send`
   - Send RTP via `rtp_endpoint_sim`

### Artifact versioning
Use semantic version + git SHA:
- `ims-mgw-<version>-<sha>.tar.gz`

---

## 12) Production Smoke Test (Minimal)

Terminal A:
```bash
sudo systemctl start ims-mgw
journalctl -u ims-mgw -f
```

Terminal B (control):
```bash
/opt/ims-mgw/bin/mrfc_send --host 127.0.0.1 --port 7777 --json '{"cmd":"CreateConference","conf_id":"conf-1"}'
/opt/ims-mgw/bin/mrfc_send --host 127.0.0.1 --port 7777 --json '{"cmd":"AddParticipant","conf_id":"conf-1","endpoint_id":"ue-a","rtp_ip":"127.0.0.1","rtp_port":50000}'
/opt/ims-mgw/bin/mrfc_send --host 127.0.0.1 --port 7777 --json '{"cmd":"AddParticipant","conf_id":"conf-1","endpoint_id":"ue-b","rtp_ip":"127.0.0.1","rtp_port":50002}'
```

Terminal C/D (media):
```bash
/opt/ims-mgw/bin/rtp_endpoint_sim --dst-ip 127.0.0.1 --dst-port 40000 --src-port 50000 --hz 440 --seconds 20
/opt/ims-mgw/bin/rtp_endpoint_sim --dst-ip 127.0.0.1 --dst-port 40000 --src-port 50002 --hz 660 --seconds 20
```

---

## 13) Notes for Real MRFC Integration

The included TCP mock protocol is intentionally minimal.
For a real IMS deployment, replace the control module with your MRFC interface (e.g., SIP/MSML, H.248, MEGACO, or vendor-specific control),
but **keep**:
- conference state machines
- SSRC-aware stream binding
- jitter buffer + PLC policy
- per-participant mix-minus output model
- SRTP protect/unprotect hooks

---
