"""Entities the protocol version of their hub doesn't support are rejected at config time."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).parent.parent))

import esphome.config_validation as cv  # noqa: E402
from esphome.const import CONF_ID, CONF_TIME_ID  # noqa: E402
import esphome.final_validate as fv  # noqa: E402
import pytest  # noqa: E402

from components.jk_bms_ble import (  # noqa: E402
    CONF_JK_BMS_BLE_ID,
    CONF_PROTOCOL_VERSION,
    PROTOCOL_VERSIONS,
    binary_sensor,
    button,
    common_register,
    number,
    select,
    sensor,
    supported_protocol_versions,
    switch,
    text,
    text_sensor,
    validate_protocol_support,
    validate_time_id,
)

HUB_ID = "bms0"


def _final_validate(validator, protocol_version, config, hub_id=HUB_ID):
    token = fv.full_config.set(
        {"jk_bms_ble": [{CONF_ID: hub_id, CONF_PROTOCOL_VERSION: protocol_version}]}
    )
    try:
        return validator({CONF_JK_BMS_BLE_ID: HUB_ID, **config})
    finally:
        fv.full_config.reset(token)


# Keys that only exist to explain their removal
REMOVED_KEYS = {"errors_bitmask"}


def _schema_keys(schema):
    # Unwrap cv.All(deprecated_renames(...), schema)
    if not isinstance(schema, cv.Schema):
        schema = next(v for v in schema.validators if isinstance(v, cv.Schema))
    return {
        str(key)
        for key in schema.schema
        if str(key) not in (CONF_ID, CONF_JK_BMS_BLE_ID, *REMOVED_KEYS)
    }


# Each platform, its schema and its protocol support map: every configurable entity must have an entry
PLATFORMS = [
    ("switch", switch.CONFIG_SCHEMA, switch.FINAL_VALIDATE_SCHEMA.supported),
    ("number", number._NUMBER_CONFIG_SCHEMA, number.FINAL_VALIDATE_SCHEMA.supported),
    ("select", select.CONFIG_SCHEMA, select.FINAL_VALIDATE_SCHEMA.supported),
    ("text", text.CONFIG_SCHEMA, text.FINAL_VALIDATE_SCHEMA.supported),
    ("button", button.CONFIG_SCHEMA, button.BUTTON_PROTOCOL_SUPPORT.supported),
    ("sensor", sensor.CONFIG_SCHEMA, sensor.FINAL_VALIDATE_SCHEMA.supported),
    (
        "text_sensor",
        text_sensor.CONFIG_SCHEMA,
        text_sensor.FINAL_VALIDATE_SCHEMA.supported,
    ),
    (
        "binary_sensor",
        binary_sensor.CONFIG_SCHEMA,
        binary_sensor.FINAL_VALIDATE_SCHEMA.supported,
    ),
]


@pytest.mark.parametrize(("platform", "schema", "supported"), PLATFORMS)
def test_every_entity_has_protocol_versions(platform, schema, supported):
    assert _schema_keys(schema) == set(supported), platform


def test_supported_protocol_versions():
    assert supported_protocol_versions([0x00, 0x1D, 0x1D, 0]) == (
        "JK02_24S",
        "JK02_32S",
    )
    assert supported_protocol_versions([0x6C, 0x00, 0x00, 0]) == ("JK04",)
    assert supported_protocol_versions([0, 0, 0x27, 0]) == ("JK02_32S",)


def test_common_register():
    assert common_register("a", [0x96, 0x96, 0x96, 0]) == 0x96
    assert common_register("a", [0x00, 0x00, 0xA2, 0]) == 0xA2
    with pytest.raises(ValueError, match="one register"):
        common_register("a", [0x6C, 0x00, 0x6D, 0])
    with pytest.raises(ValueError, match="one register"):
        common_register("a", [0x00, 0x00, 0x00, 0])


def test_switch_and_number_follow_their_registers():
    supported = switch.FINAL_VALIDATE_SCHEMA.supported
    assert supported[switch.CONF_BALANCER] == PROTOCOL_VERSIONS
    assert supported[switch.CONF_CHARGING] == ("JK02_24S", "JK02_32S")
    assert supported[switch.CONF_HEATING] == ("JK02_32S",)


@pytest.mark.parametrize("protocol_version", ["JK04", "JK02_24S"])
def test_jk02_32s_switch_is_rejected(protocol_version):
    with pytest.raises(cv.Invalid, match="isn't supported by protocol_version"):
        _final_validate(
            switch.FINAL_VALIDATE_SCHEMA, protocol_version, {switch.CONF_HEATING: {}}
        )


def test_jk02_32s_switch_is_accepted():
    _final_validate(switch.FINAL_VALIDATE_SCHEMA, "JK02_32S", {switch.CONF_HEATING: {}})


def test_number_without_jk04_register_is_rejected_on_jk04():
    with pytest.raises(cv.Invalid, match="JK04"):
        _final_validate(
            number.FINAL_VALIDATE_SCHEMA,
            "JK04",
            {number.CONF_SMART_SLEEP_VOLTAGE: {}},
        )


# JK02_24S uses register 0x01 for the cell recognition voltage and leaves 0x07-0x0A unused.
@pytest.mark.parametrize(
    "key",
    [
        number.CONF_SMART_SLEEP_VOLTAGE,
        number.CONF_CELL_SOC100_VOLTAGE,
        number.CONF_CELL_SOC0_VOLTAGE,
        number.CONF_CELL_REQUEST_CHARGE_VOLTAGE,
        number.CONF_CELL_REQUEST_FLOAT_VOLTAGE,
    ],
)
def test_jk02_32s_numbers_are_rejected_on_jk02_24s(key):
    with pytest.raises(cv.Invalid, match=f"number '{key}'.*supported: JK02_32S"):
        _final_validate(number.FINAL_VALIDATE_SCHEMA, "JK02_24S", {key: {}})
    _final_validate(number.FINAL_VALIDATE_SCHEMA, "JK02_32S", {key: {}})


def test_selects_are_jk02_32s_only():
    with pytest.raises(cv.Invalid, match="supported: JK02_32S"):
        _final_validate(
            select.FINAL_VALIDATE_SCHEMA, "JK02_24S", {select.CONF_UART1_PROTOCOL: {}}
        )
    _final_validate(
        select.FINAL_VALIDATE_SCHEMA, "JK02_32S", {select.CONF_UART1_PROTOCOL: {}}
    )


def test_texts_are_rejected_on_jk04():
    with pytest.raises(cv.Invalid, match="text 'device_password'"):
        _final_validate(
            text.FINAL_VALIDATE_SCHEMA, "JK04", {text.CONF_DEVICE_PASSWORD: {}}
        )
    _final_validate(
        text.FINAL_VALIDATE_SCHEMA, "JK02_24S", {text.CONF_DEVICE_PASSWORD: {}}
    )


def test_user_data_works_with_jk02():
    for protocol_version in ("JK02_24S", "JK02_32S"):
        _final_validate(
            text.FINAL_VALIDATE_SCHEMA, protocol_version, {text.CONF_USER_DATA: {}}
        )
    with pytest.raises(cv.Invalid, match="text 'user_data'"):
        _final_validate(text.FINAL_VALIDATE_SCHEMA, "JK04", {text.CONF_USER_DATA: {}})


@pytest.mark.parametrize("protocol_version", ["JK04", "JK02_24S"])
def test_user_data_2_is_jk02_32s_only(protocol_version):
    with pytest.raises(cv.Invalid, match="text 'user_data_2'.*supported: JK02_32S"):
        _final_validate(
            text.FINAL_VALIDATE_SCHEMA, protocol_version, {text.CONF_USER_DATA_2: {}}
        )


def test_user_data_2_on_jk02_32s_is_accepted():
    _final_validate(text.FINAL_VALIDATE_SCHEMA, "JK02_32S", {text.CONF_USER_DATA_2: {}})


def test_requests_work_with_every_protocol_version():
    for protocol_version in PROTOCOL_VERSIONS:
        _final_validate(
            button.FINAL_VALIDATE_SCHEMA,
            protocol_version,
            {button.CONF_RETRIEVE_SETTINGS: {}, button.CONF_RETRIEVE_DEVICE_INFO: {}},
        )


@pytest.mark.parametrize(
    ("key", "protocol_version"),
    [
        (button.CONF_SHUTDOWN, "JK04"),
        (button.CONF_RETRIEVE_LOGBOOK, "JK04"),
        (button.CONF_HEATING_TEST, "JK02_24S"),
        (button.CONF_SYNC_TIME, "JK04"),
        (button.CONF_SYNC_TIME, "JK02_24S"),
    ],
)
def test_jk02_buttons_are_rejected(key, protocol_version):
    with pytest.raises(cv.Invalid, match=f"button '{key}'"):
        _final_validate(button.FINAL_VALIDATE_SCHEMA, protocol_version, {key: {}})


@pytest.mark.parametrize("protocol_version", ["JK04", "JK02_24S"])
def test_time_id_is_rejected_without_clock(protocol_version):
    with pytest.raises(
        cv.Invalid, match="'time_id' isn't supported.*supported: JK02_32S"
    ):
        validate_time_id(
            {CONF_PROTOCOL_VERSION: protocol_version, CONF_TIME_ID: "sntp"}
        )


def test_time_id_works_with_jk02_32s():
    validate_time_id({CONF_PROTOCOL_VERSION: "JK02_32S", CONF_TIME_ID: "sntp"})
    validate_time_id({CONF_PROTOCOL_VERSION: "JK04"})


def test_other_hubs_are_ignored():
    _final_validate(
        switch.FINAL_VALIDATE_SCHEMA,
        "JK04",
        {switch.CONF_HEATING: {}},
        hub_id="other",
    )


def test_entry_without_register_fails_on_import():
    with pytest.raises(ValueError, match="isn't supported by any protocol version"):
        validate_protocol_support("switch", {"a": [0x00, 0x00, 0x00, 0]})


def test_preset_select_follows_its_option_registers():
    assert select.FINAL_VALIDATE_SCHEMA.supported[select.CONF_LOAD_CONFIG_PRESET] == (
        "JK02_32S",
    )


@pytest.mark.parametrize("protocol_version", ["JK04", "JK02_24S"])
def test_jk02_32s_text_sensors_are_rejected(protocol_version):
    with pytest.raises(
        cv.Invalid,
        match="text_sensor 'supported_commands_bitmask_hex'.*supported: JK02_32S",
    ):
        _final_validate(
            text_sensor.FINAL_VALIDATE_SCHEMA,
            protocol_version,
            {text_sensor.CONF_SUPPORTED_COMMANDS_BITMASK_HEX: {}},
        )


def test_device_info_text_sensors_work_with_every_protocol_version():
    for protocol_version in PROTOCOL_VERSIONS:
        _final_validate(
            text_sensor.FINAL_VALIDATE_SCHEMA,
            protocol_version,
            {
                text_sensor.CONF_DEVICE_MODEL: {},
                text_sensor.CONF_SOFTWARE_VERSION: {},
                text_sensor.CONF_SERIAL_NUMBER: {},
            },
        )


def test_errors_are_rejected_on_jk04():
    with pytest.raises(cv.Invalid, match="text_sensor 'errors'"):
        _final_validate(
            text_sensor.FINAL_VALIDATE_SCHEMA, "JK04", {text_sensor.CONF_ERRORS: {}}
        )
    _final_validate(
        text_sensor.FINAL_VALIDATE_SCHEMA, "JK02_24S", {text_sensor.CONF_ERRORS: {}}
    )


@pytest.mark.parametrize("protocol_version", ["JK04", "JK02_24S"])
def test_cells_beyond_24_are_jk02_32s_only(protocol_version):
    _final_validate(
        sensor.FINAL_VALIDATE_SCHEMA,
        protocol_version,
        {"cell_voltage_24": {}, "cell_resistance_24": {}},
    )
    for key in ("cell_voltage_25", "cell_resistance_32"):
        with pytest.raises(cv.Invalid, match=f"sensor '{key}'"):
            _final_validate(sensor.FINAL_VALIDATE_SCHEMA, protocol_version, {key: {}})
    _final_validate(
        sensor.FINAL_VALIDATE_SCHEMA,
        "JK02_32S",
        {"cell_voltage_32": {}, "cell_resistance_32": {}},
    )


def test_jk04_cell_info_sensors():
    _final_validate(
        sensor.FINAL_VALIDATE_SCHEMA,
        "JK04",
        {sensor.CONF_TOTAL_VOLTAGE: {}, sensor.CONF_BALANCING_CURRENT: {}},
    )
    for key in (
        sensor.CONF_CURRENT,
        sensor.CONF_STATE_OF_CHARGE,
        "temperature_sensor_1",
    ):
        with pytest.raises(cv.Invalid, match=f"sensor '{key}'.*JK02_24S, JK02_32S"):
            _final_validate(sensor.FINAL_VALIDATE_SCHEMA, "JK04", {key: {}})


@pytest.mark.parametrize(
    "key",
    [
        "temperature_sensor_3",
        "device_address",
        "charge_status_id",
        "smart_sleep_countdown",
    ],
)
def test_jk02_32s_sensors_are_rejected_on_jk02_24s(key):
    with pytest.raises(cv.Invalid, match=f"sensor '{key}'.*supported: JK02_32S"):
        _final_validate(sensor.FINAL_VALIDATE_SCHEMA, "JK02_24S", {key: {}})


def test_binary_sensors():
    _final_validate(
        binary_sensor.FINAL_VALIDATE_SCHEMA,
        "JK04",
        {binary_sensor.CONF_BALANCING: {}, binary_sensor.CONF_ONLINE_STATUS: {}},
    )
    with pytest.raises(cv.Invalid, match="binary_sensor 'charging'"):
        _final_validate(
            binary_sensor.FINAL_VALIDATE_SCHEMA,
            "JK04",
            {binary_sensor.CONF_CHARGING: {}},
        )
    with pytest.raises(cv.Invalid, match="binary_sensor 'dry_contact_1'"):
        _final_validate(
            binary_sensor.FINAL_VALIDATE_SCHEMA,
            "JK02_24S",
            {binary_sensor.CONF_DRY_CONTACT_1: {}},
        )


def test_read_only_entity_without_protocol_version_fails_on_import():
    with pytest.raises(ValueError, match="sensor 'a' isn't supported by any"):
        validate_protocol_support("sensor", {"a": [False, False, False]})


def test_read_only_tables_follow_their_columns():
    assert (
        sensor.FINAL_VALIDATE_SCHEMA.supported["cell_voltage_24"] == PROTOCOL_VERSIONS
    )
    assert sensor.FINAL_VALIDATE_SCHEMA.supported["cell_voltage_25"] == ("JK02_32S",)
    assert text_sensor.FINAL_VALIDATE_SCHEMA.supported[text_sensor.CONF_ERRORS] == (
        "JK02_24S",
        "JK02_32S",
    )


def test_wire_resistance_warnings_skip_jk02_24s():
    key = text_sensor.CONF_WIRE_RESISTANCE_WARNING_BITMASK_HEX
    for protocol_version in ("JK04", "JK02_32S"):
        _final_validate(text_sensor.FINAL_VALIDATE_SCHEMA, protocol_version, {key: {}})
    with pytest.raises(cv.Invalid, match=f"text_sensor '{key}'.*JK04, JK02_32S"):
        _final_validate(text_sensor.FINAL_VALIDATE_SCHEMA, "JK02_24S", {key: {}})
