#pragma once

#include "esphome/core/defines.h"

#ifdef USE_OPENSYNCBOX_CONSOLE

#include <memory>
#include <string>

#include "esphome/components/socket/socket.h"

namespace esphome::opensyncbox {

/// The ESP32 console over TCP, carried by the SPI link. It also takes firmware updates for the ESP32.
/// Protocol: esp32/main/link.h in the ESP32 firmware. One client at a time, which first sends the password.
class Esp32Console {
 public:
  // Eight idle bytes, header, data, checksum, rounded up to four bytes.
  static constexpr size_t REPLY_LEN = 1044;

  Esp32Console(uint16_t port, const char *password);

  /// Serves the client. Called from the main loop.
  void loop();
  /// Reads the status block that follows the cells of a frame. Called from the receiver task.
  void receive(const uint8_t *block);
  /// Prepares the bytes to send during the next frame, or returns null without a client. Same task.
  uint8_t *reply();

 protected:
  /// One writer, one reader. The counters never wrap back: position = counter % SIZE.
  struct Ring {
    static constexpr uint32_t SIZE = 4096;
    uint8_t data[SIZE];
    volatile uint32_t written{0}, taken{0};

    uint32_t used() const { return this->written - this->taken; }
    uint32_t space() const { return SIZE - this->used(); }
    void write(const uint8_t *bytes, uint32_t len);
    uint32_t peek(uint8_t *bytes, uint32_t max) const;
    void drop(uint32_t len) { this->taken = this->taken + len; }
    void clear() { this->taken = this->written; }
  };
  static constexpr uint32_t CHUNK = 1024;

  void listen_();
  void accept_();
  void close_(const char *reason);
  bool read_client_();
  bool write_client_();

  uint16_t port_;
  std::string password_;
  std::unique_ptr<socket::Socket> server_, client_;
  bool failed_{false}, trusted_{false};
  std::string attempt_;
  uint32_t reset_since_{0};

  Ring to_client_, to_esp32_;
  volatile bool active_{false}, resetting_{false};
  // Receiver task only.
  bool cleared_{false};
  uint8_t chunk_[CHUNK];
  uint16_t chunk_len_{0};
  uint8_t sent_id_{0}, received_id_{0};
  uint8_t reply_[REPLY_LEN]{};
};

}  // namespace esphome::opensyncbox

#endif
