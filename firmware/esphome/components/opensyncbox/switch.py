import esphome.codegen as cg
from esphome.components import switch

from . import opensyncbox_ns, register_setting, setting_schema

SettingSwitch = opensyncbox_ns.class_("SettingSwitch", switch.Switch, cg.Component)

CONFIG_SCHEMA = switch.switch_schema(
    SettingSwitch,
    default_restore_mode="DISABLED",
).extend(setting_schema(["enabled", "clockwise", "letterbox"]))


async def to_code(config):
    var = await switch.new_switch(config)
    await register_setting(var, config)
