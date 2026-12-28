import esphome.codegen as cg
from esphome.components import select

from . import CONF_SETTING, opensyncbox_ns, register_setting, setting_schema

SettingSelect = opensyncbox_ns.class_("SettingSelect", select.Select, cg.Component)

# In the order of the values in firmware/rust/core/src/settings.rs.
OPTIONS = {
    "mode": ["Film", "Game", "Night"],
    "hdr": ["Automatic", "SDR", "HDR10", "HLG"],
    "start_corner": ["Bottom left", "Top left", "Top right", "Bottom right"],
    "colour_order": ["RGB", "RBG", "GRB", "GBR", "BRG", "BGR"],
}

CONFIG_SCHEMA = select.select_schema(
    SettingSelect,
    entity_category="config",
).extend(setting_schema(OPTIONS))


async def to_code(config):
    var = await select.new_select(config, options=OPTIONS[config[CONF_SETTING]], fixed_options=True)
    await register_setting(var, config)
