#include "strip_light.h"

#ifdef USE_LIGHT

#include <algorithm>
#include <cmath>

#include "esphome/components/light/light_state.h"

namespace esphome::opensyncbox {

// The colour reported while the strip follows the picture. Nobody picks this one by hand, so any other colour in a call
// is a choice, and Home Assistant can send this one back when it restores a scene.
static const int32_t PICTURE_COLOUR = 0xFFFFFE;
static const uint32_t PICTURE_EFFECT = 1;

/// Hands the length of a transition to the core, which does the fade.
class CoreTransition : public light::LightTransformer {
 public:
  explicit CoreTransition(StripLight *light) : light_(light) {}
  void start() override { this->light_->set_transition(this->length_); }
  optional<light::LightColorValues> apply() override { return {}; }

 protected:
  StripLight *light_;
};

static int32_t colour_of(const light::LightColorValues &values) {
  const auto code = [&](float part) { return static_cast<int32_t>(lroundf(part * values.get_color_brightness() * 255)); };
  return code(values.get_red()) << 16 | code(values.get_green()) << 8 | code(values.get_blue());
}

/// A light that is on is never at 0 %.
static int32_t percent_of(const light::LightColorValues &values) {
  return std::max<int32_t>(lroundf(values.get_brightness() * 100), 1);
}

light::LightTraits StripLight::get_traits() {
  light::LightTraits traits;
  traits.set_supported_color_modes({light::ColorMode::RGB});
  return traits;
}

std::unique_ptr<light::LightTransformer> StripLight::create_default_transition() {
  return make_unique<CoreTransition>(this);
}

void StripLight::setup() {
  this->pull_();
  this->state_->add_remote_values_callback([this]() { this->push_(); });
  this->box_->on_change([this]() { this->pull_(); });
}

void StripLight::push_() {
  if (this->busy_)
    return;
  // Only a flash gives a transition without length. It is cancelled: it would write a passing colour to the settings.
  const bool transition = this->state_->is_transitioning();
  if (transition && this->transition_ == 0) {
    this->pull_();
    return;
  }

  this->busy_ = true;
  bool changed = false;
  const auto apply = [&](uint8_t setting, int32_t value) {
    if (this->box_->get(setting) == value)
      return;
    this->box_->apply(setting, value);
    changed = true;
  };
  const auto &values = this->state_->remote_values;
  const bool was_lit = this->box_->get(OSB_ENABLED) != 0;
  const bool followed = this->box_->get(OSB_SOURCE) == 0;
  const bool effect = this->state_->get_current_effect_index() == PICTURE_EFFECT;
  bool follow = effect;
  if (values.is_on()) {
    const int32_t colour = colour_of(values);
    const bool picked = colour != (followed ? PICTURE_COLOUR : this->box_->get(OSB_COLOUR));
    // ESPHome keeps the effect when a colour is picked, and forgets it when the light goes off.
    if (followed)
      follow = was_lit ? effect && !picked : effect || !picked;
    if (!follow && picked && colour != PICTURE_COLOUR)
      apply(OSB_COLOUR, colour);
    apply(OSB_SOURCE, follow ? 0 : 1);
    apply(OSB_BRIGHTNESS, percent_of(values));
  }
  apply(OSB_ENABLED, values.is_on());
  // An effect cannot come with a transition: the core then uses its own.
  const bool effect_started = effect && !(was_lit && followed);
  if (changed && !effect_started)
    this->box_->fade(transition ? this->transition_ : 0);
  this->busy_ = false;
  this->pull_();
}

void StripLight::pull_() {
  if (this->busy_)
    return;
  const bool lit = this->box_->get(OSB_ENABLED) != 0;
  const bool follow = this->box_->get(OSB_SOURCE) == 0;
  const int32_t percent = this->box_->get(OSB_BRIGHTNESS);
  const int32_t colour = follow ? PICTURE_COLOUR : this->box_->get(OSB_COLOUR);
  const uint32_t effect = lit && follow ? PICTURE_EFFECT : 0;

  const auto &values = this->state_->remote_values;
  const bool other_brightness = percent_of(values) != percent || values.get_brightness() == 0;
  const bool other_colour = colour_of(values) != colour;
  const bool other_effect = this->state_->get_current_effect_index() != effect;
  if (values.is_on() == lit && !other_brightness && !other_colour && !other_effect)
    return;

  auto call = this->state_->make_call();
  call.set_state(lit);
  if (other_brightness)
    call.set_brightness(percent / 100.0f);
  if (other_colour) {
    const float red = (colour >> 16) / 255.0f, green = (colour >> 8 & 0xFF) / 255.0f, blue = (colour & 0xFF) / 255.0f;
    const float peak = std::max({red, green, blue});
    call.set_color_brightness(peak);
    if (peak > 0)
      call.set_rgb(red / peak, green / peak, blue / peak);
  }
  // Going off stops the effect by itself.
  if (lit && other_effect)
    call.set_effect(effect);
  this->busy_ = true;
  call.perform();
  this->busy_ = false;
}

}  // namespace esphome::opensyncbox

#endif
