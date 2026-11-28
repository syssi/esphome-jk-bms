import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC, ICON_EMPTY, ICON_TIMELAPSE

from . import (
    CONF_JK_BMS_BLE_ID,
    JK_BMS_BLE_COMPONENT_SCHEMA,
    deprecated_renames,
    validate_protocol_support,
)

try:
    from esphome.components.const import CONF_SERIAL_NUMBER
except ImportError:  # ESPHome < 2026.11.0
    CONF_SERIAL_NUMBER = "serial_number"

try:
    from esphome.components.const import CONF_HARDWARE_VERSION
except ImportError:  # ESPHome < 2026.12.0
    CONF_HARDWARE_VERSION = "hardware_version"

DEPENDENCIES = ["jk_bms_ble"]

CODEOWNERS = ["@syssi", "@txubelaxu"]

CONF_ERRORS = "errors"
CONF_ERRORS_BITMASK_HEX = "errors_bitmask_hex"
CONF_BALANCER_STATUS = "balancer_status"
CONF_TOTAL_RUNTIME_FORMATTED = "total_runtime_formatted"
CONF_CHARGE_STATUS = "charge_status"
CONF_SOFTWARE_VERSION = "software_version"
CONF_BATTERY_TYPE = "battery_type"
CONF_DEVICE_MODEL = "device_model"
CONF_DEVICE_NAME = "device_name"
CONF_MANUFACTURING_DATE = "manufacturing_date"
CONF_DEVICE_TIME = "device_time"
CONF_SUPPORTED_COMMANDS_BITMASK_HEX = "supported_commands_bitmask_hex"
CONF_WIRE_RESISTANCE_WARNING_BITMASK_HEX = "wire_resistance_warning_bitmask_hex"

ICON_ERRORS = "mdi:alert-circle-outline"
ICON_BALANCER_STATUS = "mdi:heart-pulse"
ICON_CHARGE_STATUS = "mdi:battery-clock"
ICON_BATTERY_TYPE = "mdi:battery-heart-variant"
ICON_DEVICE_MODEL = "mdi:chip"
ICON_DEVICE_ID = "mdi:identifier"
ICON_MANUFACTURING_DATE = "mdi:calendar"
ICON_SERIAL_NUMBER = "mdi:identifier"
ICON_DEVICE_TIME = "mdi:clock-outline"
ICON_SUPPORTED_COMMANDS = "mdi:format-list-checks"
ICON_WIRE_RESISTANCE_WARNING = "mdi:cable-data"

# Whether the frames of each protocol version provide the text sensor.
TEXT_SENSORS = {
    # JK04, JK02_24S, JK02_32S
    CONF_ERRORS: [False, True, True],
    CONF_ERRORS_BITMASK_HEX: [False, True, True],
    CONF_BALANCER_STATUS: [True, True, True],
    CONF_TOTAL_RUNTIME_FORMATTED: [True, True, True],
    CONF_CHARGE_STATUS: [False, False, True],
    CONF_SOFTWARE_VERSION: [True, True, True],
    CONF_HARDWARE_VERSION: [True, True, True],
    CONF_BATTERY_TYPE: [False, False, True],
    CONF_DEVICE_MODEL: [True, True, True],
    CONF_DEVICE_NAME: [True, True, True],
    CONF_MANUFACTURING_DATE: [True, True, True],
    CONF_SERIAL_NUMBER: [True, True, True],
    CONF_DEVICE_TIME: [False, False, True],
    CONF_SUPPORTED_COMMANDS_BITMASK_HEX: [False, False, True],
    CONF_WIRE_RESISTANCE_WARNING_BITMASK_HEX: [True, False, True],
}

_RENAMED_TEXT_SENSORS = {
    "operation_status": "balancer_status",
}

CONFIG_SCHEMA = cv.All(
    deprecated_renames(_RENAMED_TEXT_SENSORS),
    JK_BMS_BLE_COMPONENT_SCHEMA.extend(
        {
            cv.Optional(CONF_ERRORS): text_sensor.text_sensor_schema(
                icon=ICON_ERRORS,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_ERRORS_BITMASK_HEX): text_sensor.text_sensor_schema(
                text_sensor.TextSensor, icon=ICON_ERRORS
            ),
            cv.Optional(CONF_BALANCER_STATUS): text_sensor.text_sensor_schema(
                icon=ICON_BALANCER_STATUS
            ),
            cv.Optional(CONF_TOTAL_RUNTIME_FORMATTED): text_sensor.text_sensor_schema(
                icon=ICON_TIMELAPSE
            ),
            cv.Optional(CONF_CHARGE_STATUS): text_sensor.text_sensor_schema(
                icon=ICON_CHARGE_STATUS
            ),
            cv.Optional(CONF_SOFTWARE_VERSION): text_sensor.text_sensor_schema(
                icon=ICON_EMPTY,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_HARDWARE_VERSION): text_sensor.text_sensor_schema(
                icon=ICON_EMPTY,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_BATTERY_TYPE): text_sensor.text_sensor_schema(
                icon=ICON_BATTERY_TYPE,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_DEVICE_MODEL): text_sensor.text_sensor_schema(
                icon=ICON_DEVICE_MODEL,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_DEVICE_NAME): text_sensor.text_sensor_schema(
                icon=ICON_DEVICE_ID,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_MANUFACTURING_DATE): text_sensor.text_sensor_schema(
                icon=ICON_MANUFACTURING_DATE,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_SERIAL_NUMBER): text_sensor.text_sensor_schema(
                icon=ICON_SERIAL_NUMBER,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_DEVICE_TIME): text_sensor.text_sensor_schema(
                icon=ICON_DEVICE_TIME,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            # JK02_32S only: bit N of the 256-bit value is set if the BMS supports command N
            cv.Optional(
                CONF_SUPPORTED_COMMANDS_BITMASK_HEX
            ): text_sensor.text_sensor_schema(
                icon=ICON_SUPPORTED_COMMANDS,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            # JK04 and JK02_32S only: bit N is set if the balance wire of cell N + 1 has a warning
            cv.Optional(
                CONF_WIRE_RESISTANCE_WARNING_BITMASK_HEX
            ): text_sensor.text_sensor_schema(icon=ICON_WIRE_RESISTANCE_WARNING),
        }
    ),
)

FINAL_VALIDATE_SCHEMA = validate_protocol_support("text_sensor", TEXT_SENSORS)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_JK_BMS_BLE_ID])
    for key in TEXT_SENSORS:
        if key in config:
            conf = config[key]
            sens = await text_sensor.new_text_sensor(conf)
            cg.add(getattr(hub, f"set_{key}_text_sensor")(sens))
