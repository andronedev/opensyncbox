import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv

from . import CONF_BOX_ID, CONF_SETTING, OpenSyncBox, opensyncbox_ns, register_setting

SettingSwitch = opensyncbox_ns.class_("SettingSwitch", switch.Switch, cg.Component)
SyncSwitch = opensyncbox_ns.class_("SyncSwitch", switch.Switch, cg.Component)


def schema(type_):
    return (
        switch.switch_schema(type_, default_restore_mode="DISABLED")
        .extend({cv.GenerateID(CONF_BOX_ID): cv.use_id(OpenSyncBox)})
        .extend(cv.COMPONENT_SCHEMA)
    )


CONFIG_SCHEMA = cv.typed_schema(
    {
        # Not a setting of the core: the strip is enabled and shows the picture.
        "sync": schema(SyncSwitch),
        "enabled": schema(SettingSwitch),
        "clockwise": schema(SettingSwitch),
        "letterbox": schema(SettingSwitch),
    },
    key=CONF_SETTING,
    lower=True,
)


async def to_code(config):
    var = await switch.new_switch(config)
    if config[CONF_SETTING] == "sync":
        await cg.register_component(var, config)
        cg.add(var.set_box(await cg.get_variable(config[CONF_BOX_ID])))
    else:
        await register_setting(var, config)
