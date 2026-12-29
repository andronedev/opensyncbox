#include "esp32_console.h"

#ifdef USE_OPENSYNCBOX_CONSOLE

#include <algorithm>
#include <cerrno>
#include <cstring>

#include "esphome/components/network/util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "opensyncbox_core.h"

namespace esphome::opensyncbox {

static const char *const TAG = "opensyncbox.console";

static const uint32_t RESET_TIMEOUT_MS = 3000;
static const size_t PASSWORD_MAX = 80;

// Status block from the ESP32.
static const size_t STATUS_LEN = 512;
static const size_t STATUS_DATA = 26;
static const uint8_t STATUS_RESET_DONE = 0x10;
static const uint8_t STATUS_RESET_WANTED = 0x20;
// Reply to the ESP32. The first bytes of a transfer can get lost, hence the idle ones.
static const size_t REPLY_IDLE = 8;
static const size_t REPLY_HEADER = 9;
static const uint8_t REPLY_ATTACHED = 0x01;
static const uint8_t REPLY_RESET = 0x02;

void Esp32Console::Ring::write(const uint8_t *bytes, uint32_t len) {
  for (uint32_t i = 0; i < len; i++)
    this->data[(this->written + i) % SIZE] = bytes[i];
  this->written = this->written + len;
}

uint32_t Esp32Console::Ring::peek(uint8_t *bytes, uint32_t max) const {
  const uint32_t len = std::min(this->used(), max);
  for (uint32_t i = 0; i < len; i++)
    bytes[i] = this->data[(this->taken + i) % SIZE];
  return len;
}

Esp32Console::Esp32Console(uint16_t port, const char *password) : port_(port), password_(password) {}

void Esp32Console::receive(const uint8_t *block) {
  if (!this->active_ || memcmp(block, "SBX1", 4) != 0 ||
      osb_crc16(block, STATUS_LEN - 2) != (block[STATUS_LEN - 2] << 8 | block[STATUS_LEN - 1]))
    return;
  if (this->resetting_) {
    if (block[4] & STATUS_RESET_DONE)
      this->resetting_ = false;
    return;
  }
  if (block[4] & STATUS_RESET_WANTED) {  // the ESP32 has just started
    this->reset_since_ = millis();
    this->resetting_ = true;
    return;
  }
  if (block[22] == this->sent_id_)
    this->chunk_len_ = 0;
  const uint32_t len = block[24] | block[25] << 8;
  if (len != 0 && len <= STATUS_LEN - STATUS_DATA - 2 && block[21] != this->received_id_ &&
      this->to_client_.space() >= len) {
    this->to_client_.write(block + STATUS_DATA, len);
    this->received_id_ = block[21];
  }
}

uint8_t *Esp32Console::reply() {
  if (!this->active_)
    return nullptr;
  uint8_t flags = REPLY_ATTACHED;
  uint16_t len = 0;
  if (this->resetting_) {
    flags |= REPLY_RESET;
    if (!this->cleared_) {
      this->to_esp32_.clear();
      this->chunk_len_ = 0;
      this->sent_id_ = this->received_id_ = 0;
      this->cleared_ = true;
    }
  } else {
    this->cleared_ = false;
    if (this->chunk_len_ == 0) {
      this->chunk_len_ = this->to_esp32_.peek(this->chunk_, CHUNK);
      this->to_esp32_.drop(this->chunk_len_);
      if (this->chunk_len_ != 0)
        this->sent_id_ = this->sent_id_ == 255 ? 1 : this->sent_id_ + 1;
    }
    len = this->chunk_len_;
  }
  uint8_t *p = this->reply_ + REPLY_IDLE;
  const uint8_t header[REPLY_HEADER] = {'S', 'B', 'D', '1', flags, this->sent_id_, this->received_id_, (uint8_t) len,
                                        (uint8_t) (len >> 8)};
  memcpy(p, header, REPLY_HEADER);
  memcpy(p + REPLY_HEADER, this->chunk_, len);
  const uint16_t crc = osb_crc16(p, REPLY_HEADER + len);
  p[REPLY_HEADER + len] = crc >> 8;
  p[REPLY_HEADER + len + 1] = crc;
  return this->reply_;
}

void Esp32Console::loop() {
  if (!this->server_) {
    if (!this->failed_ && network::is_connected())
      this->listen_();
    return;
  }
  if (!this->client_) {
    this->accept_();
    return;
  }
  if (this->resetting_) {
    if (millis() - this->reset_since_ > RESET_TIMEOUT_MS) {
      static const char MESSAGE[] = "ERR the ESP32 does not answer\n";
      this->client_->write(MESSAGE, sizeof(MESSAGE) - 1);
      this->close_("the ESP32 does not answer");
    }
    return;
  }
  if (this->read_client_())
    this->write_client_();
}

void Esp32Console::listen_() {
  this->server_ = socket::socket_ip(SOCK_STREAM, 0);
  if (this->server_) {
    int on = 1;
    struct sockaddr_storage address;
    this->server_->setsockopt(SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    this->server_->setblocking(false);
    const socklen_t len =
        socket::set_sockaddr_any(reinterpret_cast<struct sockaddr *>(&address), sizeof(address), this->port_);
    if (len != 0 && this->server_->bind(reinterpret_cast<struct sockaddr *>(&address), len) == 0 &&
        this->server_->listen(1) == 0) {
      ESP_LOGI(TAG, "ESP32 console on port %u", this->port_);
      return;
    }
  }
  ESP_LOGE(TAG, "Cannot open port %u", this->port_);
  this->server_.reset();
  this->failed_ = true;
}

void Esp32Console::accept_() {
  struct sockaddr_storage source;
  socklen_t len = sizeof(source);
  this->client_ = this->server_->accept(reinterpret_cast<struct sockaddr *>(&source), &len);
  if (!this->client_)
    return;
  int on = 1;
  this->client_->setsockopt(IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
  this->client_->setblocking(false);
  this->trusted_ = false;
  this->attempt_.clear();
  this->to_client_.clear();
  this->reset_since_ = millis();
  this->resetting_ = true;
  this->active_ = true;
  ESP_LOGI(TAG, "Client connected");
}

void Esp32Console::close_(const char *reason) {
  this->active_ = false;
  this->resetting_ = false;
  this->client_.reset();
  ESP_LOGI(TAG, "Client gone: %s", reason);
}

bool Esp32Console::read_client_() {
  uint8_t bytes[256];
  const uint32_t space = std::min<uint32_t>(this->to_esp32_.space(), sizeof(bytes));
  if (space == 0)
    return true;
  const ssize_t len = this->client_->read(bytes, space);
  if (len == 0 || (len < 0 && errno != EWOULDBLOCK && errno != EAGAIN)) {
    this->close_("connection closed");
    return false;
  }
  for (ssize_t i = 0; i < len; i++) {
    if (this->trusted_) {
      this->to_esp32_.write(bytes + i, len - i);
      break;
    }
    if (bytes[i] == '\n') {
      if (this->attempt_ != this->password_) {
        this->close_("wrong password");
        return false;
      }
      this->trusted_ = true;
    } else if (bytes[i] != '\r' && this->attempt_.size() < PASSWORD_MAX) {
      this->attempt_.push_back(static_cast<char>(bytes[i]));
    }
  }
  return true;
}

bool Esp32Console::write_client_() {
  if (!this->trusted_)
    return true;
  uint8_t bytes[256];
  const uint32_t len = this->to_client_.peek(bytes, sizeof(bytes));
  if (len == 0)
    return true;
  const ssize_t sent = this->client_->write(bytes, len);
  if (sent > 0) {
    this->to_client_.drop(sent);
  } else if (errno != EWOULDBLOCK && errno != EAGAIN) {
    this->close_("write error");
    return false;
  }
  return true;
}

}  // namespace esphome::opensyncbox

#endif
