#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <iostream>
#include <string>

static void usage() {
  std::cerr << "Usage:\n"
            << "  mrfc_send --ip 127.0.0.1 --port 9900 --json '{...}'\n";
}

int main(int argc, char** argv) {
  std::string ip = "127.0.0.1";
  int port = 9900;
  std::string json;

  for (int i=1;i<argc;++i) {
    std::string a = argv[i];
    if (a=="--ip" && i+1<argc) ip = argv[++i];
    else if (a=="--port" && i+1<argc) port = std::stoi(argv[++i]);
    else if (a=="--json" && i+1<argc) json = argv[++i];
  }

  if (json.empty()) { usage(); return 2; }

  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) { perror("socket"); return 1; }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<uint16_t>(port));
  if (::inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
    std::cerr << "Bad IP\n";
    return 2;
  }

  if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    perror("connect");
    ::close(fd);
    return 1;
  }

  json.push_back('\n');
  ssize_t n = ::send(fd, json.data(), json.size(), 0);
  if (n != static_cast<ssize_t>(json.size())) {
    perror("send");
    ::close(fd);
    return 1;
  }

  ::close(fd);
  return 0;
}
