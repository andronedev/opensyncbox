#pragma once

#include <string>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/number/number.h"
#include "esphome/components/select/select.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text_sensor/text_sensor.h"

#include "esp32_console.h"
#include "live_colours.h"
#include "opensyncbox_core.h"

namespace esphome::opensyncbox {

class Setting;

/// Receives pictures from the ESP32, hands them to the Rust core and drives the strip.
class OpenSyncBox : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  // Before Wi-Fi: the strip must work without a network.
  float get_setup_priority() const override { return setup_priority::HARDWARE; }

  void set_strip_enable_pin(GPIOPin *pin) { this->strip_enable_pin_ = pin; }
#ifdef USE_OPENSYNCBOX_CONSOLE
  void set_console(uint16_t port, const char *password) { this->console_ = new Esp32Console(port, password); }
#endif
#ifdef USE_OPENSYNCBOX_LIVE
  void set_live_colours(LiveColours *live) { this->live_ = live; }
#endif
  void set_stock_esp32(bool stock) { this->stock_esp32_ = stock; }
  void set_signal_sensor(binary_sensor::BinarySensor *sensor) { this->signal_sensor_ = sensor; }
  void set_format_sensor(text_sensor::TextSensor *sensor) { this->format_sensor_ = sensor; }
  void set_frame_rate_sensor(sensor::Sensor *sensor) { this->frame_rate_sensor_ = sensor; }
  void set_rejected_sensor(sensor::Sensor *sensor) { this->rejected_sensor_ = sensor; }
  void set_frozen_sensor(binary_sensor::BinarySensor *sensor) { this->frozen_sensor_ = sensor; }
  void set_left_sensor(text_sensor::TextSensor *sensor) { this->left_sensor_ = sensor; }
  void set_right_sensor(text_sensor::TextSensor *sensor) { this->right_sensor_ = sensor; }
  void set_brightness_sensor(sensor::Sensor *sensor) { this->brightness_sensor_ = sensor; }

  int32_t get(uint8_t setting);
  void set(uint8_t setting, int32_t value);
  void add_setting(uint8_t id, Setting *setting) { this->settings_[id] = setting; }
  /// Changes a setting through its owner, which saves it and tells Home Assistant. Main loop only.
  void apply(uint8_t setting, int32_t value);
  /// Gives the change just applied its own length. Zero shows it at once.
  void fade(uint32_t milliseconds);
  /// True while the strip is lit and follows the picture.
  bool follows_picture() { return this->get(OSB_ENABLED) != 0 && this->get(OSB_SOURCE) == 0; }
  /// Calls back after every change of a setting, in the main loop.
  template<typename F> void on_change(F &&callback) { this->changed_.add(std::forward<F>(callback)); }
  void notify() { this->changed_.call(); }
  /// Lights a few zones in a plain colour (0xRRGGBB) for five seconds, or until a call with no zone.
  void test(uint32_t first, uint32_t count, uint32_t colour);
  /// The state, the settings and the colours of the strip, as JSON.
  std::string live();

 protected:
  static void receive_task(void *box);
  static void strip_task(void *box);
  void receive_();
  void report_ambient_();
  void update_strip_();

  GPIOPin *strip_enable_pin_{nullptr};
  binary_sensor::BinarySensor *signal_sensor_{nullptr};
  text_sensor::TextSensor *format_sensor_{nullptr};
  sensor::Sensor *frame_rate_sensor_{nullptr};
  sensor::Sensor *rejected_sensor_{nullptr};
  binary_sensor::BinarySensor *frozen_sensor_{nullptr};
  text_sensor::TextSensor *left_sensor_{nullptr};
  text_sensor::TextSensor *right_sensor_{nullptr};
  sensor::Sensor *brightness_sensor_{nullptr};

#ifdef USE_OPENSYNCBOX_CONSOLE
  Esp32Console *console_{nullptr};
#endif
#ifdef USE_OPENSYNCBOX_LIVE
  LiveColours *live_{nullptr};
#endif
  Setting *settings_[OSB_SETTINGS]{};
  CallbackManager<void()> changed_;
  osb_engine *engine_{nullptr};
  Mutex engine_lock_;
  bool stock_esp32_{false};
  size_t frame_len_{0};
  uint8_t *receiving_{nullptr};
  uint8_t *received_{nullptr};
  volatile bool frame_ready_{false};
  uint8_t strip_[OSB_STRIP_BYTES];
  bool strip_powered_{false};
  uint32_t dark_since_{0};
  uint32_t last_sent_us_{0};
  volatile bool frozen_{false};
  volatile uint32_t frames_{0};
  volatile uint32_t rejected_{0};
  uint32_t reported_frames_{0};
  volatile uint32_t frame_rate_{0};
  uint32_t last_report_{0};
};

/// One setting of the core, kept across restarts.
class Setting : public Component {
 public:
  void set_box(OpenSyncBox *box) { this->box_ = box; }
  void set_setting(uint8_t setting) {
    this->setting_ = setting;
    this->box_->add_setting(setting, this);
  }
  virtual void apply(int32_t value) = 0;
  float get_setup_priority() const override { return setup_priority::DATA; }

 protected:
  int32_t restore_(ESPPreferenceObject storage);
  void store_(int32_t value);

  OpenSyncBox *box_{nullptr};
  uint8_t setting_{0};
  ESPPreferenceObject storage_;
};

/// A setting without an entity of its own.
class PlainSetting : public Setting {
 public:
  PlainSetting(OpenSyncBox *box, uint8_t setting) {
    this->set_box(box);
    this->set_setting(setting);
    this->restore_(global_preferences->make_preference<int32_t>(fnv1_hash("opensyncbox setting") + setting));
  }

  void apply(int32_t value) override { this->store_(value); }
};

class SettingNumber : public number::Number, public Setting {
 public:
  void setup() override {
    int32_t min, max;
    osb_range(this->setting_, &min, &max);
    this->traits.set_min_value(min);
    this->traits.set_max_value(max);
    this->publish_state(this->restore_(this->make_entity_preference<int32_t>()));
  }

  void apply(int32_t value) override { this->make_call().set_value(value).perform(); }

 protected:
  void control(float value) override {
    this->store_(static_cast<int32_t>(value));
    this->publish_state(value);
  }
};

class SettingSelect : public select::Select, public Setting {
 public:
  void setup() override { this->publish_state(this->restore_(this->make_entity_preference<int32_t>())); }

  void apply(int32_t value) override { this->make_call().set_index(value).perform(); }

 protected:
  void control(size_t index) override {
    this->store_(static_cast<int32_t>(index));
    this->publish_state(index);
  }
};

class SettingSwitch : public switch_::Switch, public Setting {
 public:
  void setup() override { this->publish_state(this->restore_(this->make_entity_preference<int32_t>()) != 0); }

  void apply(int32_t value) override { this->control(value != 0); }

 protected:
  void write_state(bool state) override {
    this->store_(state);
    this->publish_state(state);
  }
};

/// On while the strip follows the picture. It keeps nothing itself, so it always agrees with the light.
class SyncSwitch : public switch_::Switch, public Component {
 public:
  void set_box(OpenSyncBox *box) { this->box_ = box; }
  void setup() override;
  // After the settings are restored.
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }

 protected:
  void write_state(bool state) override;

  OpenSyncBox *box_{nullptr};
};

}  // namespace esphome::opensyncbox
