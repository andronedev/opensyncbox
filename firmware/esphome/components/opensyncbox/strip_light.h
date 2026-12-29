#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LIGHT

#include <memory>

#include "esphome/components/light/light_effect.h"
#include "esphome/components/light/light_output.h"
#include "opensyncbox.h"

namespace esphome::opensyncbox {

/// The strip as a light. The settings of the core say what it shows, and the core paints and fades it: this only
/// translates between them and ESPHome, in both directions.
class StripLight : public light::LightOutput, public Component {
 public:
  explicit StripLight(OpenSyncBox *box) : box_(box) {}

  void setup() override;
  // After the settings are restored.
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }

  light::LightTraits get_traits() override;
  void setup_state(light::LightState *state) override { this->state_ = state; }
  void write_state(light::LightState *state) override {}
  std::unique_ptr<light::LightTransformer> create_default_transition() override;
  void set_transition(uint32_t milliseconds) { this->transition_ = milliseconds; }

 protected:
  /// From the light to the settings.
  void push_();
  /// From the settings to the light.
  void pull_();

  OpenSyncBox *box_;
  light::LightState *state_{nullptr};
  uint32_t transition_{0};
  bool busy_{false};
};

/// The light follows the picture while this effect runs.
class PictureEffect : public light::LightEffect {
 public:
  using LightEffect::LightEffect;
  void apply() override {}
};

}  // namespace esphome::opensyncbox

#endif
