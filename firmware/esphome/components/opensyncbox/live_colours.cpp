#include "live_colours.h"

#ifdef USE_OPENSYNCBOX_LIVE

#include <atomic>

#include "esphome/components/network/util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::opensyncbox {

static const char *const TAG = "opensyncbox.live";

static const uint32_t WARNING_PERIOD_MS = 10000;

void LiveColours::loop() {
  if (!this->open_ && !this->failed_ && network::is_connected()) {
    auto socket = socket::socket_ip(SOCK_DGRAM, 0);
    struct sockaddr_storage address;
    const socklen_t len =
        socket::set_sockaddr_any(reinterpret_cast<struct sockaddr *>(&address), sizeof(address), this->port_);
    if (socket && socket->setblocking(false) == 0 && len != 0 &&
        socket->bind(reinterpret_cast<struct sockaddr *>(&address), len) == 0) {
      this->socket_ = std::move(socket);
      std::atomic_signal_fence(std::memory_order_seq_cst);
      this->open_ = true;
      ESP_LOGI(TAG, "Live colours on port %u", this->port_);
    } else {
      ESP_LOGE(TAG, "Cannot open port %u", this->port_);
      this->failed_ = true;
    }
  }
  const uint32_t refused = this->refused_;
  if (refused != 0 && (this->last_warning_ == 0 || millis() - this->last_warning_ > WARNING_PERIOD_MS)) {
    const auto *part = reinterpret_cast<const uint8_t *>(&refused);
    ESP_LOGW(TAG, "%u.%u.%u.%u is not in allow_from", part[0], part[1], part[2], part[3]);
    this->last_warning_ = millis();
    this->refused_ = 0;
  }
}

void LiveColours::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Live colours on port %u", this->port_);
  this->allowed_.dump_config(TAG);
}

bool LiveColours::receive(uint8_t *packet, size_t *len) {
  if (!this->open_)
    return false;
  struct sockaddr_storage source;
  socklen_t source_len = sizeof(source);
  auto *sender = reinterpret_cast<struct sockaddr *>(&source);
  const ssize_t received = this->socket_->recvfrom(packet, PACKET_LEN, sender, &source_len);
  if (received < 0)
    return false;
  *len = received;
  if (!this->allowed_.allows(sender)) {
    uint32_t address;
    if (socket::sockaddr_to_ipv4(sender, &address))
      this->refused_ = address;
    *len = 0;
  }
  return true;
}

}  // namespace esphome::opensyncbox

#endif
