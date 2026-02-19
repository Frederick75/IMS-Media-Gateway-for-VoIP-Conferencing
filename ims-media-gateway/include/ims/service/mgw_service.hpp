#pragma once
#include <string>
#include "ims/common/config.hpp"
#include "ims/common/telemetry.hpp"
#include "ims/common/thread.hpp"
#include "ims/control/mrfc_protocol.hpp"
#include "ims/core/resource_manager.hpp"
#include "ims/core/conference_manager.hpp"
#include "ims/core/call_manager.hpp"
#include "ims/core/mixer_engine.hpp"
#include "ims/core/streaming_engine.hpp"
#include "ims/core/health_manager.hpp"
#include "ims/core/media_router.hpp"
#include "ims/core/rtp_codec.hpp"

namespace ims::service {

class MgwService {
 public:
  explicit MgwService(ims::common::Config cfg);

  void start();
  void stop();

  // For labs: inject MRFC messages directly (instead of real protocol binding)
  void handle_mrfc(const ims::control::MrfcMessage& msg);

 private:
  void mixer_tick();

  ims::common::Config cfg_;
  ims::common::Telemetry tel_;
  ims::common::ThreadPool pool_;

  ims::core::ResourceManager rm_;
  ims::core::MixerEngine mx_;
  ims::core::ConferenceManager conf_;
  ims::core::CallManager call_;
  ims::core::StreamingEngine stream_;
  ims::core::MediaRouter router_;
  ims::core::HealthManager health_;

  ims::common::StopToken stop_;
  std::thread mixer_thread_;
};

} // namespace ims::service
