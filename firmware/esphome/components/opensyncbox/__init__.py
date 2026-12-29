import gzip
from pathlib import Path
import re

import esphome.codegen as cg
from esphome.components import binary_sensor, sensor, socket, text_sensor, web_server_base
from esphome.components.web_server_base import CONF_WEB_SERVER_BASE_ID
import esphome.config_validation as cv
from esphome.const import (
    CONF_DISABLED_BY_DEFAULT,
    CONF_ID,
    CONF_PASSWORD,
    CONF_PORT,
    DEVICE_CLASS_CONNECTIVITY,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_PERCENT,
)
from esphome import pins

CODEOWNERS = ["@andronedev"]
DEPENDENCIES = ["bk72xx"]
AUTO_LOAD = ["binary_sensor", "number", "select", "sensor", "socket", "switch", "text_sensor"]

CONF_BOX_ID = "box_id"
CONF_ESP32_CONSOLE = "esp32_console"
CONF_ESP32_FIRMWARE = "esp32_firmware"
CONF_ALLOW_FROM = "allow_from"
CONF_FORMAT = "format"
CONF_FRAME_RATE = "frame_rate"
CONF_FROZEN = "frozen"
CONF_LEFT_COLOUR = "left_colour"
CONF_LIVE_COLOURS = "live_colours"
CONF_PICTURE_BRIGHTNESS = "picture_brightness"
CONF_REJECTED_FRAMES = "rejected_frames"
CONF_RIGHT_COLOUR = "right_colour"
CONF_SETTING = "setting"
CONF_SIGNAL = "signal"
CONF_STRIP_ENABLE_PIN = "strip_enable_pin"
CONF_WEB_PAGE = "web_page"

# Built by firmware/build.sh.
LIBRARY = Path(__file__).parent / "libopensyncbox.a"

PAGE = Path(__file__).parents[3] / "web" / "index.html"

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
    "start_gap": 20,
    "end_gap": 21,
    "source": 22,
    "colour": 23,
}

opensyncbox_ns = cg.esphome_ns.namespace("opensyncbox")
OpenSyncBox = opensyncbox_ns.class_("OpenSyncBox", cg.Component)
LiveColours = opensyncbox_ns.class_("LiveColours")
WebPage = opensyncbox_ns.class_("WebPage", cg.Component)

# These follow the picture, and would fill the history of Home Assistant.
HIDDEN = {cv.Optional(CONF_DISABLED_BY_DEFAULT, default=True): cv.boolean}


def reserve_sockets(config):
    if CONF_ESP32_CONSOLE in config:
        socket.consume_sockets(1, "opensyncbox", socket.SocketType.TCP_LISTEN)(config)
        socket.consume_sockets(1, "opensyncbox")(config)
    if CONF_LIVE_COLOURS in config:
        socket.consume_sockets(1, "opensyncbox", socket.SocketType.UDP)(config)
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
            cv.Optional(CONF_LIVE_COLOURS): cv.Schema(
                {
                    cv.GenerateID(): cv.declare_id(LiveColours),
                    cv.Optional(CONF_PORT, default=4048): cv.port,
                    # DDP has no password, so there is no way to open it to everyone by leaving this out.
                    cv.Required(CONF_ALLOW_FROM): cv.All(socket.IPV4_ALLOW_SCHEMA, cv.Length(min=1)),
                }
            ),
            cv.Optional(CONF_WEB_PAGE): cv.All(
                lambda value: value or {},
                cv.Schema(
                    {
                        cv.GenerateID(): cv.declare_id(WebPage),
                        cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(web_server_base.WebServerBase),
                    }
                ).extend(cv.COMPONENT_SCHEMA),
            ),
            cv.Optional(CONF_SIGNAL): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_CONNECTIVITY,
            ),
            cv.Optional(CONF_FROZEN): binary_sensor.binary_sensor_schema(),
            cv.Optional(CONF_LEFT_COLOUR): text_sensor.text_sensor_schema().extend(HIDDEN),
            cv.Optional(CONF_RIGHT_COLOUR): text_sensor.text_sensor_schema().extend(HIDDEN),
            cv.Optional(CONF_PICTURE_BRIGHTNESS): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                accuracy_decimals=1,
            ).extend(HIDDEN),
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


def build_page():
    """The page with its styles and scripts inside, compressed."""
    page = PAGE.read_text(encoding="utf-8")
    read = lambda name: (PAGE.parent / name).read_text(encoding="utf-8")  # noqa: E731
    page = re.sub(r'<link rel="stylesheet" href="([^"]+)">', lambda m: f"<style>{read(m[1])}</style>", page)
    page = re.sub(r'<script src="([^"]+)"></script>', lambda m: f"<script>{read(m[1])}</script>", page)
    return gzip.compress(page.encode(), mtime=0)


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
    if live := config.get(CONF_LIVE_COLOURS):
        cg.add_define("USE_OPENSYNCBOX_LIVE")
        receiver = cg.new_Pvariable(live[CONF_ID], live[CONF_PORT])
        socket.add_ipv4_allow(receiver.set_allowed, live[CONF_ALLOW_FROM], live[CONF_ID])
        cg.add(var.set_live_colours(receiver))
    if page := config.get(CONF_WEB_PAGE):
        cg.add_define("USE_OPENSYNCBOX_PAGE")
        content = build_page()
        cg.extern_progmem_array("OPENSYNCBOX_PAGE", cg.uint8, list(content))
        cg.add_define("OPENSYNCBOX_PAGE_SIZE", len(content))
        server = await cg.get_variable(page[CONF_WEB_SERVER_BASE_ID])
        await cg.register_component(cg.new_Pvariable(page[CONF_ID], var, server), page)
    if CONF_SIGNAL in config:
        cg.add(var.set_signal_sensor(await binary_sensor.new_binary_sensor(config[CONF_SIGNAL])))
    if CONF_FROZEN in config:
        cg.add(var.set_frozen_sensor(await binary_sensor.new_binary_sensor(config[CONF_FROZEN])))
    if CONF_LEFT_COLOUR in config:
        cg.add(var.set_left_sensor(await text_sensor.new_text_sensor(config[CONF_LEFT_COLOUR])))
    if CONF_RIGHT_COLOUR in config:
        cg.add(var.set_right_sensor(await text_sensor.new_text_sensor(config[CONF_RIGHT_COLOUR])))
    if CONF_PICTURE_BRIGHTNESS in config:
        cg.add(var.set_brightness_sensor(await sensor.new_sensor(config[CONF_PICTURE_BRIGHTNESS])))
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
