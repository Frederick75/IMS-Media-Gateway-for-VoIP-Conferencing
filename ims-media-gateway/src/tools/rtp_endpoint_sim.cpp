#include "ims/core/rtp.hpp"
#include "ims/core/rtp_codec.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

static void usage() {
  std::cerr
    << "Usage:\n"
    << "  rtp_endpoint_sim --dst-ip 127.0.0.1 --dst-port 40000 --src-port 50000 --hz 440 --seconds 30\n"
    << "\nNotes:\n"
    << "  Sends PCM16 little-endian frames in RTP payload (passthrough codec).\n";
}

static uint32_t rand_u32() {
  uint32_t x = 0x12345678u;
  x ^= (x << 13);
  x ^= (x >> 17);
  x ^= (x << 5);
  return x;
}

int main(int argc, char** argv) {
  std::string dst_ip = "127.0.0.1";
  int dst_port = 40000;
  int src_port = 50000;
  double hz = 440.0;
  int seconds = 30;

  for (int i=1;i<argc;++i) {
    std::string a = argv[i];
    if (a=="--dst-ip" && i+1<argc) dst_ip = argv[++i];
    else if (a=="--dst-port" && i+1<argc) dst_port = std::stoi(argv[++i]);
    else if (a=="--src-port" && i+1<argc) src_port = std::stoi(argv[++i]);
    else if (a=="--hz" && i+1<argc) hz = std::stod(argv[++i]);
    else if (a=="--seconds" && i+1<argc) seconds = std::stoi(argv[++i]);
  }

  if (seconds <= 0) { usage(); return 2; }

  int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) { perror("socket"); return 1; }

  sockaddr_in src{};
  src.sin_family = AF_INET;
  src.sin_addr.s_addr = htonl(INADDR_ANY);
  src.sin_port = htons(static_cast<uint16_t>(src_port));
  if (::bind(fd, reinterpret_cast<sockaddr*>(&src), sizeof(src)) != 0) {
    perror("bind");
    ::close(fd);
    return 1;
  }

  sockaddr_in dst{};
  dst.sin_family = AF_INET;
  dst.sin_port = htons(static_cast<uint16_t>(dst_port));
  if (::inet_pton(AF_INET, dst_ip.c_str(), &dst.sin_addr) != 1) {
    std::cerr << "Bad dst ip\n";
    return 2;
  }

  const int sample_rate = 8000;
  const int frame_ms = 20;
  const int samples = sample_rate * frame_ms / 1000;

  ims::core::RtpPacket pkt{};
  pkt.hdr.vpxcc = 0x80;
  pkt.hdr.mpt = 0; // PT=0 (PCM-u by convention), but our payload is PCM16; MGW treats as passthrough
  pkt.hdr.seq = 0;
  pkt.hdr.ts = 0;
  pkt.hdr.ssrc = rand_u32();

  double phase = 0.0;
  const double step = 2.0 * M_PI * hz / sample_rate;

  const int frames = (seconds * 1000) / frame_ms;
  for (int f=0; f<frames; ++f) {
    std::vector<int16_t> pcm(samples);
    for (int i=0;i<samples;++i) {
      double v = std::sin(phase);
      phase += step;
      if (phase > 2.0*M_PI) phase -= 2.0*M_PI;
      pcm[i] = static_cast<int16_t>(v * 10000);
    }

    pkt.payload.resize(static_cast<size_t>(samples) * 2);
    for (int i=0;i<samples;++i) {
      uint16_t v = static_cast<uint16_t>(pcm[i]);
      pkt.payload[2*i] = static_cast<uint8_t>(v & 0xFF);
      pkt.payload[2*i+1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    }

    ++pkt.hdr.seq;
    pkt.hdr.ts += static_cast<uint32_t>(samples);

    std::vector<uint8_t> wire;
    ims::core::rtp_serialize(pkt, wire);

    ssize_t n = ::sendto(fd, wire.data(), wire.size(), 0, reinterpret_cast<sockaddr*>(&dst), sizeof(dst));
    if (n != static_cast<ssize_t>(wire.size())) {
      perror("sendto");
      break;
    }

    ::usleep(frame_ms * 1000);
  }

  ::close(fd);
  return 0;
}
