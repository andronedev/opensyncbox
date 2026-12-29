#pragma once

#include "esphome/core/defines.h"

#ifdef USE_OPENSYNCBOX_LIVE

#include <memory>

#include "esphome/components/socket/ipv4_allow.h"
#include "esphome/components/socket/socket.h"
#include "opensyncbox_core.h"

namespace esphome::opensyncbox {

/// Colours sent over the network by the allowed computers, in DDP packets. The Rust core reads them.
/// DDP has no password, and the address of a sender can be forged: this keeps mistakes out, not an attacker.
class LiveColours {
 public:
  // One byte more than the longest packet, so that one cut short cannot pass for a good one.
  static constexpr size_t PACKET_LEN = OSB_DDP_MAX + 1;

  explicit LiveColours(uint16_t port) : port_(port) {}
  void set_allowed(const socket::Ipv4AllowEntry *entries, size_t count) { this->allowed_.set(entries, count); }

  /// Opens the port and tells about refused senders. Called from the main loop.
  void loop();
  void dump_config() const;
  /// Takes one waiting packet, without ever waiting for one. A refused sender gives an empty packet. Strip task only.
  bool receive(uint8_t *packet, size_t *len);

 protected:
  uint16_t port_;
  socket::Ipv4Allow allowed_;
  std::unique_ptr<socket::UDPSocket> socket_;
  volatile bool open_{false};
  bool failed_{false};
  volatile uint32_t refused_{0};
  uint32_t last_warning_{0};
};

}  // namespace esphome::opensyncbox

#endif
