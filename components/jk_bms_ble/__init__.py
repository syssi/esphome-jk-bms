import logging

import esphome.codegen as cg
from esphome.components import ble_client, time
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_THROTTLE, CONF_TIME_ID
import esphome.final_validate as fv

_LOGGER = logging.getLogger(__name__)

CODEOWNERS = ["@syssi", "@txubelaxu"]
DOMAIN = "jk_bms_ble"
DEPENDENCIES = ["ble_client"]
AUTO_LOAD = [
    "binary_sensor",
    "button",
    "number",
    "select",
    "sensor",
    "switch",
    "text",
    "text_sensor",
]
MULTI_CONF = True


def deprecated_renames(renames: dict[str, str]):
    def validator(config):
        config = config.copy()
        for old, new in renames.items():
            if old in config:
                if new in config:
                    raise cv.Invalid(
                        f"Cannot specify both '{old}' and '{new}'; use only '{new}'.",
                        path=[old],
                    )
                _LOGGER.warning(
                    "'%s' is deprecated, use '%s' instead. Will be removed in a future release.",
                    old,
                    new,
                )
                config[new] = config.pop(old)
        return config

    return validator


CONF_JK_BMS_BLE_ID = "jk_bms_ble_id"
CONF_PROTOCOL_VERSION = "protocol_version"
CONF_ERROR_OVERRIDES = "error_overrides"

# fmt: off
DEFAULT_ERRORS_JK02 = (
    "Wire resistance",                      # bit 0
    "MOSFET overtemperature",               # bit 1
    "Cell count is not equal to settings",  # bit 2
    "",                                     # bit 3 "Current sensor anomaly", see below
    "Battery is fully charged",             # bit 4
    "Battery pack overvoltage",             # bit 5
    "Charge overcurrent",                   # bit 6
    "Charge short circuit",                 # bit 7
    "Charge overtemperature",               # bit 8
    "Charge undertemperature",              # bit 9
    "Coprocessor communication error",      # bit 10
    "Cell undervoltage",                    # bit 11
    "Battery pack undervoltage",            # bit 12
    "Discharge overcurrent",                # bit 13
    "Discharge short circuit",              # bit 14
    "Discharge overtemperature",            # bit 15
    "Charging MOSFET abnormal",             # bit 16
    "Discharging MOSFET abnormal",          # bit 17
    "GPS disconnected",                     # bit 18
    "Modify password in time",              # bit 19
    "Discharge on failed",                  # bit 20
    "Battery overtemperature",              # bit 21
    "Temperature sensor anomaly",           # bit 22
    "PL module anomaly",                    # bit 23
    "SCP release failed",                   # bit 24
    "Discharge OCP II",                     # bit 25
    "Discharge OCP III",                    # bit 26
    "Discharge undertemperature alarm",     # bit 27
    "GPS remote lock",                      # bit 28
    "",                                     # bit 29
    "",                                     # bit 30
    "",                                     # bit 31
)
# fmt: on
# Bit 3 ("Current sensor anomaly") is left blank on purpose: the BMS reports it
# regularly and the message isn't helpful. Use error_overrides to show it anyway.
MAX_ERROR_BIT = len(DEFAULT_ERRORS_JK02) - 1


def error_overrides(value):
    # A plain {cv.int_range(...): cv.string_strict} schema rejects an out of range
    # bit with voluptuous' "extra keys not allowed", which tells the user nothing.
    value = cv.Schema({cv.string: cv.string_strict})(value)

    overrides = {}
    for key, label in value.items():
        try:
            bit = cv.int_(key)
        except cv.Invalid:
            raise cv.Invalid(
                f"'{key}' is not a valid error bit, expected a number between 0 and {MAX_ERROR_BIT}",
                path=[key],
            ) from None
        if not 0 <= bit <= MAX_ERROR_BIT:
            raise cv.Invalid(
                f"Error bit {bit} is out of range, must be between 0 and {MAX_ERROR_BIT}",
                path=[key],
            )
        # The YAML loader already turns unquoted keys like 0x1 into "1" and rejects
        # duplicates. Quoted spellings ("0x1", "01", " 1") reach us verbatim; accept
        # only the plain decimal form so two keys can never alias the same bit.
        if key != str(bit):
            raise cv.Invalid(f"Write error bit '{key}' as {bit}", path=[key])
        overrides[bit] = label

    return overrides


jk_bms_ble_ns = cg.esphome_ns.namespace("jk_bms_ble")
JkBmsBle = jk_bms_ble_ns.class_(
    "JkBmsBle", ble_client.BLEClientNode, cg.PollingComponent
)

ProtocolVersion = jk_bms_ble_ns.enum("ProtocolVersion")
PROTOCOL_VERSION_OPTIONS = {
    "JK04": ProtocolVersion.PROTOCOL_VERSION_JK04,
    "JK02_24S": ProtocolVersion.PROTOCOL_VERSION_JK02_24S,
    "JK02_32S": ProtocolVersion.PROTOCOL_VERSION_JK02_32S,
}

# The BMS never acknowledges a write. Each writable entity names the frames whose response shows the written value;
# they are requested shortly after the write, so the entity publishes what the BMS actually stored. Flags, combinable
# with "|". VERIFY_NONE if no frame contains the value or every cell info frame already does.
Verify = jk_bms_ble_ns.enum("Verify")
VERIFY_NONE = Verify.VERIFY_NONE
VERIFY_SETTINGS = Verify.VERIFY_SETTINGS
VERIFY_DEVICE_INFO = Verify.VERIFY_DEVICE_INFO


def check_write_table(table, fields):
    """Fails on import if an entry of a write table lacks a field, its verify frames in particular."""
    for key, entry in table.items():
        if len(entry) != len(fields):
            raise ValueError(
                f"jk_bms_ble: entry '{key}' must be [{', '.join(fields)}], got {entry}"
            )


# Every write table starts with one register per protocol version, in this order. 0x00: the protocol version doesn't
# support the entity.
PROTOCOL_VERSIONS = ("JK04", "JK02_24S", "JK02_32S")
# Read-only entities state their protocol versions directly
PROTOCOL_VERSIONS_JK02 = ("JK02_24S", "JK02_32S")
PROTOCOL_VERSIONS_JK02_32S = ("JK02_32S",)


def supported_protocol_versions(entry):
    """The protocol versions of a write table entry: those with a register."""
    return tuple(
        version
        for version, register in zip(PROTOCOL_VERSIONS, entry[:3], strict=True)
        if register
    )


def common_register(key, entry):
    """The register of an entry that uses the same one for every protocol version it supports. Platforms that hand a
    single register to C++ (select, button, text) rely on that."""
    registers = {register for register in entry[:3] if register}
    if len(registers) != 1:
        raise ValueError(
            f"jk_bms_ble: entry '{key}' needs one register for all its protocol versions, got {entry[:3]}"
        )
    return registers.pop()


def validate_protocol_support(platform, table):
    """A final validation rejecting the entities of a write table the protocol version of their hub doesn't
    support, see supported_protocol_versions()."""
    supported = {
        key: supported_protocol_versions(entry) for key, entry in table.items()
    }
    for key, versions in supported.items():
        if not versions:
            raise ValueError(f"jk_bms_ble: {platform} '{key}' has no register")
    return validate_protocol_versions(platform, supported)


def validate_protocol_versions(platform, supported):
    """A final validation rejecting the entities the protocol version of their hub doesn't support. supported maps
    each entity to the protocol versions whose frames provide it."""
    for key, versions in supported.items():
        if not versions or not set(versions) <= set(PROTOCOL_VERSIONS):
            raise ValueError(
                f"jk_bms_ble: {platform} '{key}' needs protocol versions out of {PROTOCOL_VERSIONS}, got {versions}"
            )

    def validator(config):
        hub_id = config[CONF_JK_BMS_BLE_ID]
        for hub in fv.full_config.get().get(DOMAIN, []):
            if hub[CONF_ID] != hub_id:
                continue
            protocol_version = str(hub[CONF_PROTOCOL_VERSION])
            for key, versions in supported.items():
                if key in config and protocol_version not in versions:
                    raise cv.Invalid(
                        f"The {platform} '{key}' isn't supported by protocol_version {protocol_version} of "
                        f"jk_bms_ble '{hub_id}' (supported: {', '.join(versions)})",
                        path=[key],
                    )
        return config

    validator.supported = supported
    return validator


JK_BMS_BLE_COMPONENT_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_JK_BMS_BLE_ID): cv.use_id(JkBmsBle),
    }
)

CONFIG_SCHEMA = cv.All(
    cv.require_esphome_version(2026, 1, 0),
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(JkBmsBle),
            cv.Required(CONF_PROTOCOL_VERSION): cv.enum(
                PROTOCOL_VERSION_OPTIONS, upper=True
            ),
            cv.Optional(
                CONF_THROTTLE, default="2s"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_ERROR_OVERRIDES): error_overrides,
            cv.Optional(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
        }
    )
    .extend(ble_client.BLE_CLIENT_SCHEMA)
    .extend(cv.polling_component_schema("5s")),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await ble_client.register_ble_node(var, config)

    cg.add(var.set_throttle(config[CONF_THROTTLE]))
    cg.add(var.set_protocol_version(config[CONF_PROTOCOL_VERSION]))

    if CONF_TIME_ID in config:
        cg.add(var.set_time_id(await cg.get_variable(config[CONF_TIME_ID])))

    errors_jk02 = list(DEFAULT_ERRORS_JK02)
    for bit, label in config.get(CONF_ERROR_OVERRIDES, {}).items():
        errors_jk02[bit] = label

    arr_name = f"{config[CONF_ID]}_ERRORS_JK02"
    entries = ", ".join(str(cg.safe_exp(label)) for label in errors_jk02)
    cg.add_global(
        cg.RawStatement(
            f"static constexpr const char *const {arr_name}[] = {{{entries}}};"
        )
    )
    cg.add(var.set_errors_jk02_table(cg.RawExpression(arr_name), len(errors_jk02)))
