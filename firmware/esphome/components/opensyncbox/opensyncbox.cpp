#include "opensyncbox.h"

#include <Arduino.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <utility>

#include "esphome/core/log.h"

extern "C" {
#include "arm_arch.h"
#include "rtos_pub.h"
#include "spi_pub.h"
// The SDK hides these two behind a build option.
int bk_spi_slave_dma_init(UINT32 rate, UINT32 mode);
int bk_spi_slave_dma_xfer(struct spi_message *message);
}

namespace esphome::opensyncbox {

static const char *const TAG = "opensyncbox";

// Beken priorities: a lower number is more important. The receiver must be ready again before the next frame, even
// while Wi-Fi is busy.
static const uint8_t RECEIVE_PRIORITY = 1;
static const uint8_t STRIP_PRIORITY = 3;
static const uint32_t TASK_STACK = 4096;

static const uint32_t STRIP_BAUD = 6500000;
static const uint32_t STRIP_PERIOD_MS = 8;
static const uint32_t STRIP_RESET_US = 300;
static const uint32_t STRIP_POWER_UP_MS = 4;
static const uint32_t STRIP_POWER_OFF_MS = 5000;
static const uint32_t UART2_FIFO_STATUS = 0x00802208;
static const uint32_t UART_TX_EMPTY = 1u << 17;

static const uint32_t REPORT_PERIOD_MS = 1000;
#ifdef USE_OPENSYNCBOX_LIVE
// Packets read between two updates of the strip, so that a flood cannot hold it back.
static const uint8_t LIVE_PACKETS = 4;
#endif

void OpenSyncBox::setup() {
  this->strip_enable_pin_->setup();
  this->strip_enable_pin_->digital_write(false);
  Serial2.begin(STRIP_BAUD, SERIAL_6N1);
  this->engine_ = osb_start();
  for (uint8_t setting = 0; setting < OSB_SETTINGS; setting++) {
    if (this->settings_[setting] == nullptr)
      new PlainSetting(this, setting);  // NOLINT(cppcoreguidelines-owning-memory): it lives as long as the box
  }

  this->frame_len_ = this->stock_esp32_ ? OSB_FRAME_STOCK : OSB_FRAME_OPEN;
  RAMAllocator<uint8_t> allocator;
  this->receiving_ = allocator.allocate(this->frame_len_);
  this->received_ = allocator.allocate(this->frame_len_);
  // The stock ESP32 firmware uses SPI mode 1, the open one mode 0.
  const uint32_t mode = this->stock_esp32_ ? SPI_CPHA : 0;
  if (this->receiving_ == nullptr || this->received_ == nullptr || bk_spi_slave_dma_init(1000000, mode) != 0 ||
      rtos_create_thread(nullptr, RECEIVE_PRIORITY, "osb_receive", receive_task, TASK_STACK, this) != kNoErr ||
      rtos_create_thread(nullptr, STRIP_PRIORITY, "osb_strip", strip_task, TASK_STACK, this) != kNoErr) {
    this->mark_failed();
  }
}

void OpenSyncBox::receive_task(void *box) {
  while (true)
    static_cast<OpenSyncBox *>(box)->receive_();
}

void OpenSyncBox::receive_() {
  osb_prepare(this->receiving_, this->frame_len_);
  struct spi_message message = {};
  message.recv_buf = this->receiving_;
  message.recv_len = this->frame_len_;
#ifdef USE_OPENSYNCBOX_CONSOLE
  if (this->console_ != nullptr) {
    message.send_buf = this->console_->reply();
    message.send_len = message.send_buf != nullptr ? Esp32Console::REPLY_LEN : 0;
  }
#endif
  bk_spi_slave_dma_xfer(&message);
#ifdef USE_OPENSYNCBOX_CONSOLE
  if (this->console_ != nullptr) {
    // The status block follows the cells, and its checksum tells whether it is really there.
    const size_t status = 16 + this->receiving_[4] * this->receiving_[5] * 3;
    if (status + 512 <= this->frame_len_)
      this->console_->receive(this->receiving_ + status);
  }
#endif
  // A frame that arrives while the previous one is still in use is dropped.
  if (!this->frame_ready_) {
    std::swap(this->receiving_, this->received_);
    // One core: the compiler is the only one that could reorder this.
    std::atomic_signal_fence(std::memory_order_seq_cst);
    this->frame_ready_ = true;
  }
}

void OpenSyncBox::strip_task(void *box) {
  while (true) {
    static_cast<OpenSyncBox *>(box)->update_strip_();
    rtos_delay_milliseconds(STRIP_PERIOD_MS);
  }
}

void OpenSyncBox::update_strip_() {
#ifdef USE_OPENSYNCBOX_LIVE
  // Read here and not in the main loop, which can be busy with Home Assistant for longer than a frame.
  uint8_t packet[LiveColours::PACKET_LEN];
  size_t packet_len;
  for (uint8_t i = 0; this->live_ != nullptr && i < LIVE_PACKETS && this->live_->receive(packet, &packet_len); i++) {
    LockGuard guard(this->engine_lock_);
    osb_ddp(this->engine_, packet, packet_len, micros());
  }
#endif
  bool lit;
  size_t len;
  {
    LockGuard guard(this->engine_lock_);
    if (this->frame_ready_) {
      std::atomic_signal_fence(std::memory_order_seq_cst);
      const int32_t result = osb_push(this->engine_, this->received_, this->frame_len_, micros());
      std::atomic_signal_fence(std::memory_order_seq_cst);
      this->frame_ready_ = false;
      if (result > 0)
        this->frames_ = this->frames_ + 1;
      if (result < 0)
        this->rejected_ = this->rejected_ + 1;
    }
    osb_tick(this->engine_, micros());
    osb_info_t info;
    osb_info(this->engine_, &info);
    this->frozen_ = info.still;
    uint32_t zones;
    const uint8_t *colours = osb_colours(this->engine_, &zones);
    lit = std::any_of(colours, colours + zones * 3, [](uint8_t value) { return value != 0; });
    len = osb_encode(this->engine_, this->strip_, sizeof(this->strip_));
  }

  const uint32_t now = millis();
  if (lit)
    this->dark_since_ = now;
  const bool wanted = lit || (this->strip_powered_ && now - this->dark_since_ < STRIP_POWER_OFF_MS);
  if (wanted != this->strip_powered_) {
    this->strip_powered_ = wanted;
    this->strip_enable_pin_->digital_write(wanted);
    if (wanted)
      rtos_delay_milliseconds(STRIP_POWER_UP_MS);
  }
  if (!wanted)
    return;

  const uint32_t since = micros() - this->last_sent_us_;
  if (since < STRIP_RESET_US)
    delayMicroseconds(STRIP_RESET_US - since);
  {
    // A pause in the middle would be read as the end of the data. Under 1 ms for 28 zones.
    InterruptLock lock;
    Serial2.write(this->strip_, len);
    while ((REG_READ(UART2_FIFO_STATUS) & UART_TX_EMPTY) == 0) {
    }
  }
  this->last_sent_us_ = micros();
}

void OpenSyncBox::loop() {
#ifdef USE_OPENSYNCBOX_CONSOLE
  if (this->console_ != nullptr)
    this->console_->loop();
#endif
#ifdef USE_OPENSYNCBOX_LIVE
  if (this->live_ != nullptr)
    this->live_->loop();
#endif
  if (this->frozen_sensor_ != nullptr)
    this->frozen_sensor_->publish_state(this->frozen_);
  const uint32_t now = millis();
  const uint32_t elapsed = now - this->last_report_;
  if (elapsed < REPORT_PERIOD_MS)
    return;
  this->last_report_ = now;

  osb_info_t info;
  {
    LockGuard guard(this->engine_lock_);
    osb_info(this->engine_, &info);
  }
  this->report_ambient_();
  const uint32_t frames = this->frames_;
  const float rate = (frames - this->reported_frames_) * 1000.0f / elapsed;
  this->reported_frames_ = frames;
  this->frame_rate_ = static_cast<uint32_t>(rate + 0.5f);

  if (this->signal_sensor_ != nullptr)
    this->signal_sensor_->publish_state(info.signal);
  if (this->frame_rate_sensor_ != nullptr)
    this->frame_rate_sensor_->publish_state(rate);
  if (this->rejected_sensor_ != nullptr && this->rejected_sensor_->get_raw_state() != this->rejected_)
    this->rejected_sensor_->publish_state(this->rejected_);
  if (this->format_sensor_ != nullptr) {
    static const char *const TRANSFERS[] = {"SDR", "HDR10", "HLG"};
    char text[32] = "None";
    if (info.signal && info.width != 0)
      snprintf(text, sizeof(text), "%ux%u %u Hz %s", info.width, info.height, info.refresh, TRANSFERS[info.transfer]);
    else if (info.signal)
      snprintf(text, sizeof(text), "%s", TRANSFERS[info.transfer]);
    if (this->format_sensor_->state != text)
      this->format_sensor_->publish_state(text);
  }
}

void OpenSyncBox::report_ambient_() {
  if (this->left_sensor_ == nullptr && this->right_sensor_ == nullptr && this->brightness_sensor_ == nullptr)
    return;
  osb_ambient_t ambient;
  {
    LockGuard guard(this->engine_lock_);
    if (osb_ambient(this->engine_, &ambient, micros()) == 0)
      return;
  }
  const auto publish = [](text_sensor::TextSensor *sensor, int32_t colour) {
    if (sensor == nullptr || colour < 0)
      return;
    char text[8];
    snprintf(text, sizeof(text), "#%06X", (unsigned) colour);
    sensor->publish_state(text);
  };
  publish(this->left_sensor_, ambient.left);
  publish(this->right_sensor_, ambient.right);
  if (this->brightness_sensor_ != nullptr && ambient.brightness >= 0)
    this->brightness_sensor_->publish_state(ambient.brightness / 10.0f);
}

void OpenSyncBox::dump_config() {
  ESP_LOGCONFIG(TAG,
                "OpenSyncBox:\n"
                "  ESP32 firmware: %s",
                this->stock_esp32_ ? "stock" : "open");
  LOG_PIN("  Strip enable pin: ", this->strip_enable_pin_);
#ifdef USE_OPENSYNCBOX_LIVE
  if (this->live_ != nullptr)
    this->live_->dump_config();
#endif
  if (this->is_failed())
    ESP_LOGE(TAG, "  Not enough memory, or the SPI receiver did not start");
}

int32_t OpenSyncBox::get(uint8_t setting) {
  LockGuard guard(this->engine_lock_);
  return osb_get(this->engine_, setting);
}

void OpenSyncBox::set(uint8_t setting, int32_t value) {
  LockGuard guard(this->engine_lock_);
  osb_set(this->engine_, setting, value);
}

void OpenSyncBox::apply(uint8_t setting, int32_t value) {
  if (setting < OSB_SETTINGS && this->get(setting) != value)
    this->settings_[setting]->apply(value);
}

void OpenSyncBox::fade(uint32_t milliseconds) {
  LockGuard guard(this->engine_lock_);
  osb_fade(this->engine_, milliseconds);
}

void OpenSyncBox::test(uint32_t first, uint32_t count, uint32_t colour) {
  LockGuard guard(this->engine_lock_);
  osb_test(this->engine_, first, count, colour, micros());
}

std::string OpenSyncBox::live() {
  osb_info_t info;
  int32_t settings[OSB_SETTINGS];
  uint8_t colours[OSB_STRIP_BYTES / 8];
  uint32_t zones;
  {
    LockGuard guard(this->engine_lock_);
    osb_info(this->engine_, &info);
    for (uint8_t i = 0; i < OSB_SETTINGS; i++)
      settings[i] = osb_get(this->engine_, i);
    memcpy(colours, osb_colours(this->engine_, &zones), sizeof(colours));
  }
  char text[128];
  snprintf(text, sizeof(text),
           "{\"signal\":%u,\"live\":%u,\"hdr\":%u,\"width\":%u,\"height\":%u,\"rate\":%u,\"rejected\":%u,\"settings\":[",
           info.signal, info.live, info.transfer, info.width, info.height, (unsigned) this->frame_rate_,
           (unsigned) this->rejected_);
  std::string json = text;
  json.reserve(700);
  for (uint8_t i = 0; i < OSB_SETTINGS; i++) {
    snprintf(text, sizeof(text), i == 0 ? "%d" : ",%d", (int) settings[i]);
    json += text;
  }
  json += "],\"strip\":\"";
  for (uint32_t i = 0; i < zones * 3; i++) {
    snprintf(text, sizeof(text), "%02x", colours[i]);
    json += text;
  }
  return json + "\"}";
}

int32_t Setting::restore_(ESPPreferenceObject storage) {
  this->storage_ = storage;
  int32_t value;
  if (this->storage_.load(&value))
    this->box_->set(this->setting_, value);
  return this->box_->get(this->setting_);
}

void Setting::store_(int32_t value) {
  this->box_->set(this->setting_, value);
  this->storage_.save(&value);
  this->box_->notify();
}

void SyncSwitch::setup() {
  this->publish_state(this->box_->follows_picture());
  this->box_->on_change([this]() { this->publish_state(this->box_->follows_picture()); });
}

void SyncSwitch::write_state(bool state) {
  if (state) {
    this->box_->apply(OSB_SOURCE, 0);
    this->box_->apply(OSB_ENABLED, 1);
  } else if (this->box_->follows_picture()) {
    this->box_->apply(OSB_ENABLED, 0);
  }
  this->publish_state(this->box_->follows_picture());
}

}  // namespace esphome::opensyncbox
