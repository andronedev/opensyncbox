import esphome.codegen as cg
from esphome.components import light
from esphome.components.light.effects import register_rgb_effect, validate_effects
import esphome.config_validation as cv
from esphome.const import (
    CONF_DEFAULT_TRANSITION_LENGTH,
    CONF_EFFECTS,
    CONF_INITIAL_STATE,
    CONF_NAME,
    CONF_OUTPUT_ID,
    CONF_RESTORE_MODE,
    CONF_RESTORE_STATE,
)

from . import CONF_BOX_ID, OpenSyncBox, opensyncbox_ns

StripLight = opensyncbox_ns.class_("StripLight", light.LightOutput, cg.Component)
PictureEffect = opensyncbox_ns.class_("PictureEffect", light.LightEffect)

PICTURE_EFFECT = "opensyncbox_picture"


@register_rgb_effect(PICTURE_EFFECT, PictureEffect, "Picture", {})
async def picture_effect_to_code(config, effect_id):
    return cg.new_Pvariable(effect_id, config[CONF_NAME])


def kept_by_the_box(value):
    raise cv.Invalid("The box restores its last state by itself")


CONFIG_SCHEMA = light.LIGHT_SCHEMA.extend(
    {
        cv.GenerateID(CONF_OUTPUT_ID): cv.declare_id(StripLight),
        cv.GenerateID(CONF_BOX_ID): cv.use_id(OpenSyncBox),
        cv.Optional(CONF_DEFAULT_TRANSITION_LENGTH, default="1s"): cv.positive_time_period_milliseconds,
        # The other effects of ESPHome would write to the flash with every step.
        cv.Optional(CONF_EFFECTS, default=[PICTURE_EFFECT]): cv.All(
            validate_effects([PICTURE_EFFECT]), cv.Length(min=1, max=1)
        ),
        cv.Optional(CONF_INITIAL_STATE): kept_by_the_box,
        cv.Optional(CONF_RESTORE_MODE): kept_by_the_box,
        cv.Optional(CONF_RESTORE_STATE): kept_by_the_box,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = await light.new_light(config, await cg.get_variable(config[CONF_BOX_ID]))
    await cg.register_component(var, {})
