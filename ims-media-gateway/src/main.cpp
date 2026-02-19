#include "ims/common/config.hpp"
#include "ims/common/log.hpp"
#include "ims/service/mgw_service.hpp"
#include "ims/control/tcp_mrfc_protocol.hpp"
#include "ims/common/clock.hpp"
#include <csignal>
#include <iostream>
#include <atomic>

static ims::service::MgwService* g_svc = nullptr;
static std::atomic<bool> g_stop{false};

static void on_sig(int) {
  g_stop.store(true);
  if (g_svc) g_svc->stop();
}

static ims::common::LogLevel parse_level(const std::string& s) {
  if (s=="trace") return ims::common::LogLevel::trace;
  if (s=="debug") return ims::common::LogLevel::debug;
  if (s=="info") return ims::common::LogLevel::info;
  if (s=="warn") return ims::common::LogLevel::warn;
  if (s=="error") return ims::common::LogLevel::error;
  return ims::common::LogLevel::info;
}

int main(int argc, char** argv) {
  std::string cfg_path = "config/ims_mgw.json";
  for (int i=1;i<argc;++i) {
    std::string a = argv[i];
    if (a=="--config" && i+1<argc) cfg_path = argv[++i];
  }

  auto cfg = ims::common::Config::load_json_file(cfg_path);
  if (!cfg) {
    std::cerr << "Config error: " << cfg.status.message << "\n";
    return 2;
  }

  ims::common::LogConfig lc;
  lc.level = parse_level(cfg.value.at("log").get_string("level", "info"));
  lc.json = cfg.value.at("log").get_bool("json", false);
  ims::common::log_init(lc);

  ims::service::MgwService svc(cfg.value);
  g_svc = &svc;

  std::signal(SIGINT, on_sig);
  std::signal(SIGTERM, on_sig);

  svc.start();

  ims::control::TcpMrfcProtocol proto({
    cfg.value.at("service").get_string("control_listen_ip", "127.0.0.1"),
    static_cast<uint16_t>(cfg.value.at("service").get_i64("control_listen_port", 9900))
  });
  proto.start();

  // Poll MRFC commands and feed into MGW
  while (!g_stop.load()) {
    ims::control::MrfcMessage msg;
    while (proto.receive(msg)) {
      svc.handle_mrfc(msg);
    }
    ims::common::sleep_for_ms(10);
  }

  proto.stop();
  return 0;
}
