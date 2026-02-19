#include "ims/common/config.hpp"
#include "ims/service/mgw_service.hpp"
#include "ims/common/log.hpp"
#include <cassert>
#include <iostream>

int main() {
  ims::common::log_init({ims::common::LogLevel::error, false});
  auto cfg = ims::common::Config::load_json_file("config/ims_mgw.json");
  assert(cfg.ok);
  ims::service::MgwService svc(cfg.value);
  svc.start();

  svc.handle_mrfc(ims::control::MrfcMessage{ims::control::CreateConference{"conf-t"}});
  svc.handle_mrfc(ims::control::MrfcMessage{ims::control::AddParticipant{"conf-t","p1","127.0.0.1",60000}});
  svc.handle_mrfc(ims::control::MrfcMessage{ims::control::RemoveParticipant{"conf-t","p1"}});
  svc.handle_mrfc(ims::control::MrfcMessage{ims::control::TerminateConference{"conf-t"}});

  svc.stop();
  std::cout << "ok\n";
  return 0;
}
