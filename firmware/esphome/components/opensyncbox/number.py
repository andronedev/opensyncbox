import esphome.codegen as cg
from esphome.components import number

from . import SETTINGS, opensyncbox_ns, register_setting, setting_schema

SettingNumber = opensyncbox_ns.class_("SettingNumber", number.Number, cg.Component)

CONFIG_SCHEMA = number.number_schema(
    SettingNumber,
    entity_category="config",
).extend(setting_schema(SETTINGS))


async def to_code(config):
    # The core gives the real range when the box starts.
    var = await number.new_number(config, min_value=0, max_value=1, step=1, range_in_flash=False)
    await register_setting(var, config)
