import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC, ICON_EMPTY, ICON_TIMELAPSE

from . import (
    CONF_JK_BMS_BLE_ID,
    JK_BMS_BLE_COMPONENT_SCHEMA,
    PROTOCOL_VERSIONS,
    PROTOCOL_VERSIONS_JK02,
    PROTOCOL_VERSIONS_JK02_32S,
    deprecated_renames,
    validate_protocol_versions,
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

TEXT_SENSORS = [
    CONF_ERRORS,
    CONF_ERRORS_BITMASK_HEX,
    CONF_BALANCER_STATUS,
    CONF_TOTAL_RUNTIME_FORMATTED,
    CONF_CHARGE_STATUS,
    CONF_SOFTWARE_VERSION,
    CONF_HARDWARE_VERSION,
    CONF_BATTERY_TYPE,
    CONF_DEVICE_MODEL,
    CONF_DEVICE_NAME,
    CONF_MANUFACTURING_DATE,
    CONF_SERIAL_NUMBER,
    CONF_DEVICE_TIME,
    CONF_SUPPORTED_COMMANDS_BITMASK_HEX,
    CONF_WIRE_RESISTANCE_WARNING_BITMASK_HEX,
]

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
            # JK02_32S only: bit N is set if the balance wire of cell N + 1 has a warning
            cv.Optional(
                CONF_WIRE_RESISTANCE_WARNING_BITMASK_HEX
            ): text_sensor.text_sensor_schema(icon=ICON_WIRE_RESISTANCE_WARNING),
        }
    ),
)

# The protocol versions whose frames provide each text sensor
TEXT_SENSOR_PROTOCOL_VERSIONS = {
    CONF_ERRORS: PROTOCOL_VERSIONS_JK02,
    CONF_ERRORS_BITMASK_HEX: PROTOCOL_VERSIONS_JK02,
    CONF_BALANCER_STATUS: PROTOCOL_VERSIONS,
    CONF_TOTAL_RUNTIME_FORMATTED: PROTOCOL_VERSIONS,
    CONF_CHARGE_STATUS: PROTOCOL_VERSIONS_JK02_32S,
    CONF_SOFTWARE_VERSION: PROTOCOL_VERSIONS,
    CONF_HARDWARE_VERSION: PROTOCOL_VERSIONS,
    CONF_BATTERY_TYPE: PROTOCOL_VERSIONS_JK02_32S,
    CONF_DEVICE_MODEL: PROTOCOL_VERSIONS,
    CONF_DEVICE_NAME: PROTOCOL_VERSIONS,
    CONF_MANUFACTURING_DATE: PROTOCOL_VERSIONS,
    CONF_SERIAL_NUMBER: PROTOCOL_VERSIONS,
    CONF_DEVICE_TIME: PROTOCOL_VERSIONS_JK02_32S,
    CONF_SUPPORTED_COMMANDS_BITMASK_HEX: PROTOCOL_VERSIONS_JK02_32S,
    CONF_WIRE_RESISTANCE_WARNING_BITMASK_HEX: PROTOCOL_VERSIONS_JK02_32S,
}

FINAL_VALIDATE_SCHEMA = validate_protocol_versions(
    "text_sensor", TEXT_SENSOR_PROTOCOL_VERSIONS
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_JK_BMS_BLE_ID])
    for key in TEXT_SENSORS:
        if key in config:
            conf = config[key]
            sens = await text_sensor.new_text_sensor(conf)
            cg.add(getattr(hub, f"set_{key}_text_sensor")(sens))
