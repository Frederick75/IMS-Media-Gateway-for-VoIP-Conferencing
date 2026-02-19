#pragma once
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace ims::control {

// Minimal MRFC command model (replace with H.248/Megaco/3GPP protocol bindings)
struct CreateConference { std::string conf_id; };
struct AddParticipant  { std::string conf_id; std::string endpoint_id; std::string rtp_ip; uint16_t rtp_port; };
struct RemoveParticipant { std::string conf_id; std::string endpoint_id; };
struct TerminateConference { std::string conf_id; };

struct CreateCall { std::string call_id; std::string a_ip; uint16_t a_port; std::string b_ip; uint16_t b_port; };
struct TerminateCall { std::string call_id; };

using MrfcCommand = std::variant<CreateConference, AddParticipant, RemoveParticipant, TerminateConference,
                                 CreateCall, TerminateCall>;

struct MrfcMessage {
  MrfcCommand cmd;
};

class IMrfcProtocol {
 public:
  virtual ~IMrfcProtocol() = default;
  virtual bool receive(MrfcMessage& out) = 0; // blocking/polling
};

} // namespace ims::control
