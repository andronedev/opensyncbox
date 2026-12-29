from pathlib import Path

import esphome.codegen as cg
from esphome.components import binary_sensor, sensor, socket, text_sensor
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    CONF_PASSWORD,
    CONF_PORT,
    DEVICE_CLASS_CONNECTIVITY,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
)
from esphome import pins

CODEOWNERS = ["@andronedev"]
DEPENDENCIES = ["bk72xx"]
AUTO_LOAD = ["binary_sensor", "number", "select", "sensor", "socket", "switch", "text_sensor"]

CONF_BOX_ID = "box_id"
CONF_ESP32_CONSOLE = "esp32_console"
CONF_ESP32_FIRMWARE = "esp32_firmware"
CONF_FORMAT = "format"
CONF_FRAME_RATE = "frame_rate"
CONF_REJECTED_FRAMES = "rejected_frames"
CONF_SETTING = "setting"
CONF_SIGNAL = "signal"
CONF_STRIP_ENABLE_PIN = "strip_enable_pin"

# Built by firmware/build.sh.
LIBRARY = Path(__file__).parent / "libopensyncbox.a"

# Same numbers as firmware/rust/core/src/settings.rs.
SETTINGS = {
    "left": 0,
    "top": 1,
    "right": 2,
    "bottom": 3,
    "start_corner": 4,
    "clockwise": 5,
    "skip": 6,
    "strip_zones": 7,
    "colour_order": 8,
    "mode": 9,
    "hdr": 10,
    "brightness": 11,
    "saturation": 12,
    "depth": 13,
    "red": 14,
    "green": 15,
    "blue": 16,
    "letterbox": 17,
    "smoothing": 18,
    "enabled": 19,
}

opensyncbox_ns = cg.esphome_ns.namespace("opensyncbox")
OpenSyncBox = opensyncbox_ns.class_("OpenSyncBox", cg.Component)


def reserve_sockets(config):
    if CONF_ESP32_CONSOLE in config:
        socket.consume_sockets(1, "opensyncbox", socket.SocketType.TCP_LISTEN)(config)
        socket.consume_sockets(1, "opensyncbox")(config)
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(OpenSyncBox),
            cv.Required(CONF_STRIP_ENABLE_PIN): pins.gpio_output_pin_schema,
            cv.Optional(CONF_ESP32_FIRMWARE, default="open"): cv.one_of("open", "stock", lower=True),
            cv.Optional(CONF_ESP32_CONSOLE): cv.Schema(
                {
                    cv.Optional(CONF_PORT, default=2323): cv.port,
                    cv.Required(CONF_PASSWORD): cv.All(cv.string_strict, cv.Length(min=8, max=80)),
                }
            ),
            cv.Optional(CONF_SIGNAL): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_CONNECTIVITY,
            ),
            cv.Optional(CONF_FORMAT): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_FRAME_RATE): sensor.sensor_schema(
                unit_of_measurement="fps",
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_REJECTED_FRAMES): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_TOTAL_INCREASING,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on(["bk72xx"]),
    reserve_sockets,
)


def setting_schema(names):
    """Options shared by the number, select and switch platforms."""
    return cv.Schema(
        {
            cv.GenerateID(CONF_BOX_ID): cv.use_id(OpenSyncBox),
            cv.Required(CONF_SETTING): cv.one_of(*names, lower=True),
        }
    ).extend(cv.COMPONENT_SCHEMA)


async def register_setting(var, config):
    await cg.register_component(var, config)
    cg.add(var.set_box(await cg.get_variable(config[CONF_BOX_ID])))
    cg.add(var.set_setting(SETTINGS[config[CONF_SETTING]]))


async def to_code(config):
    if not LIBRARY.exists():
        raise cv.Invalid(f"{LIBRARY.name} is missing: run firmware/build.sh")

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_strip_enable_pin(await cg.gpio_pin_expression(config[CONF_STRIP_ENABLE_PIN])))
    cg.add(var.set_stock_esp32(config[CONF_ESP32_FIRMWARE] == "stock"))

    if console := config.get(CONF_ESP32_CONSOLE):
        cg.add_define("USE_OPENSYNCBOX_CONSOLE")
        cg.add(var.set_console(console[CONF_PORT], console[CONF_PASSWORD]))
    if CONF_SIGNAL in config:
        cg.add(var.set_signal_sensor(await binary_sensor.new_binary_sensor(config[CONF_SIGNAL])))
    if CONF_FORMAT in config:
        cg.add(var.set_format_sensor(await text_sensor.new_text_sensor(config[CONF_FORMAT])))
    if CONF_FRAME_RATE in config:
        cg.add(var.set_frame_rate_sensor(await sensor.new_sensor(config[CONF_FRAME_RATE])))
    if CONF_REJECTED_FRAMES in config:
        cg.add(var.set_rejected_sensor(await sensor.new_sensor(config[CONF_REJECTED_FRAMES])))

    # The SPI receiver is part of the SDK, but not built by default.
    cg.add_platformio_option("custom_options.sys_config#h", ["CFG_USE_SPI=1", "CFG_USE_SPI_DMA_SLAVE=1"])
    cg.add_build_flag(f"-L{LIBRARY.parent}")
    cg.add_build_flag("-lopensyncbox")
