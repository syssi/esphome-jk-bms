import logging

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import uart
from esphome.const import CONF_ID
from esphome import pins
from esphome.core import CORE

_LOGGER = logging.getLogger(__name__)

DEPENDENCIES = ["uart"]
MULTI_CONF = True
CONF_JK_RS485_SNIFFER_ID = "jk_rs485_sniffer_id"
CONF_RX_TIMEOUT = "rx_timeout"
CONF_PROTOCOL_VERSION = "protocol_version"
CONF_TALK_PIN = "talk_pin"
CONF_CELL_INFO_INTERVAL = "cell_info_interval"
CONF_SETTINGS_INTERVAL = "settings_interval"
CONF_POLL_INTERVAL = "poll_interval"
CONF_BMS_POLL_GAP = "bms_poll_gap"
CONF_SILENCE_AFTER_ANSWER = "silence_after_answer"
CONF_LIVE_INTERVAL = "live_interval"


def interval(minimum, maximum):
    return cv.All(
        cv.positive_time_period_milliseconds,
        cv.Range(min=cv.TimePeriod(milliseconds=minimum), max=cv.TimePeriod(milliseconds=maximum)),
    )


def live_interval(value):
    value = cv.positive_time_period_milliseconds(value)
    if value.total_milliseconds == 0:  # disabled
        return value
    return interval(200, 10000)(value)


jk_rs485_sniffer_ns = cg.esphome_ns.namespace("jk_rs485_sniffer")

try:
    JkRS485Sniffer
    JkRS485SnifferDevice
except NameError:
    JkRS485Sniffer = jk_rs485_sniffer_ns.class_("JkRS485Sniffer", cg.Component, uart.UARTDevice)
    JkRS485SnifferDevice = jk_rs485_sniffer_ns.class_("JkRS485SnifferDevice")


ProtocolVersion = jk_rs485_sniffer_ns.enum("ProtocolVersion")
PROTOCOL_VERSION_OPTIONS = {
    "JK04": ProtocolVersion.PROTOCOL_VERSION_JK04,
    "JK02_24S": ProtocolVersion.PROTOCOL_VERSION_JK02_24S,
    "JK02_32S": ProtocolVersion.PROTOCOL_VERSION_JK02_32S,
}

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(JkRS485Sniffer),
            cv.Optional(CONF_PROTOCOL_VERSION, default="JK02_32S"): cv.enum(
                PROTOCOL_VERSION_OPTIONS, upper=True
            ),         
            cv.Optional(CONF_TALK_PIN): pins.internal_gpio_output_pin_schema,
            # No longer used, accepted so that existing configurations stay valid
            cv.Optional(
                CONF_RX_TIMEOUT, default="50ms"
            ): cv.positive_time_period_milliseconds,            
            # How often each BMS is asked for its cells and for its settings. A BMS counts as
            # offline when either of them is older than 60 s.
            cv.Optional(CONF_CELL_INFO_INTERVAL, default="5s"): interval(1000, 30000),
            cv.Optional(CONF_SETTINGS_INTERVAL, default="10s"): interval(5000, 30000),
            # Shortest time between two requests, to any BMS and to the same one
            cv.Optional(CONF_POLL_INTERVAL, default="750ms"): interval(100, 5000),
            cv.Optional(CONF_BMS_POLL_GAP, default="2500ms"): interval(500, 10000),
            # As master, silence left on the bus once a BMS has answered completely. A lower
            # poll_interval is only useful together with a short silence.
            cv.Optional(CONF_SILENCE_AFTER_ANSWER, default="100ms"): interval(50, 400),
            # Short reads of voltage, current, SOC and alarms of each BMS between the complete
            # frames, only as master. 0s: disabled
            cv.Optional(CONF_LIVE_INTERVAL, default="0s"): live_interval,
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(uart.UART_DEVICE_SCHEMA)
)

# Longest frame on the bus. ESPHome uses a 256-byte buffer by default.
RESPONSE_SIZE = 308


def warn_small_rx_buffer(config):
    full_config = fv.full_config.get()
    path = full_config.get_path_for_id(config[uart.CONF_UART_ID])[:-1]
    size = full_config.get_config_for_path(path).get("rx_buffer_size")
    if size is not None and size < RESPONSE_SIZE:
        _LOGGER.warning(
            "jk_rs485_sniffer: rx_buffer_size of %s is %d bytes and a JK answer has %d. "
            "Set it to 512 or frames may be lost when the ESP is busy.",
            config[uart.CONF_UART_ID],
            size,
            RESPONSE_SIZE,
        )
    return config


FINAL_VALIDATE_SCHEMA = warn_small_rx_buffer

JK_RS485_SNIFFER_COMPONENT_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_JK_RS485_SNIFFER_ID): cv.use_id(JkRS485Sniffer),
    }
)


async def to_code(config):
    cg.add_global(jk_rs485_sniffer_ns.using)
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    await uart.register_uart_device(var, config)

    cg.add(var.set_cell_info_interval(config[CONF_CELL_INFO_INTERVAL]))
    cg.add(var.set_settings_interval(config[CONF_SETTINGS_INTERVAL]))
    cg.add(var.set_poll_interval(config[CONF_POLL_INTERVAL]))
    cg.add(var.set_bms_poll_gap(config[CONF_BMS_POLL_GAP]))
    cg.add(var.set_silence_after_answer(config[CONF_SILENCE_AFTER_ANSWER]))

    cg.add(var.set_live_interval(config[CONF_LIVE_INTERVAL]))

    if CONF_TALK_PIN in config:
       talk_pin = await cg.gpio_pin_expression(config[CONF_TALK_PIN])
       cg.add(var.set_talk_pin(talk_pin))
       cg.add(var.set_talk_pin_needed(True))
    else:
       cg.add(var.set_talk_pin_needed(False))



def jk_rs485_sniffer_device_schema():
    schema = {
        cv.GenerateID(CONF_JK_RS485_SNIFFER_ID): cv.use_id(JkRS485Sniffer),
    }
    return cv.Schema(schema)


async def register_jk_rs485_bms_device(var, config):
    parent = await cg.get_variable(config[CONF_JK_RS485_SNIFFER_ID])
    cg.add(var.set_parent(parent))
##    cg.add(var.set_address(config[CONF_ADDRESS]))
    cg.add(parent.register_device(var))
