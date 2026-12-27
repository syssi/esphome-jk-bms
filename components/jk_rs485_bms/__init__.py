import esphome.codegen as cg
from esphome.components import jk_rs485_sniffer
import esphome.config_validation as cv
from esphome.const import CONF_ID

from ..jk_rs485_sniffer import CONF_JK_RS485_SNIFFER_ID, JK_RS485_SNIFFER_COMPONENT_SCHEMA, jk_rs485_sniffer_ns

AUTO_LOAD = ["jk_rs485_sniffer", "binary_sensor", "number", "sensor", "switch", "text_sensor"]
CODEOWNERS = ["@syssi"]
MULTI_CONF = True

CONF_JK_RS485_BMS_ID = "jk_rs485_bms_id"
CONF_OFFLINE_TIMEOUT = "offline_timeout"
CONF_CHECK_SETTINGS = "check_settings"
CONF_RS485_ADDRESS = "rs485_address"

jk_rs485_bms_ns = cg.esphome_ns.namespace("jk_rs485_bms")
JkRS485Bms = jk_rs485_bms_ns.class_("JkRS485Bms", cg.PollingComponent, jk_rs485_sniffer.JkRS485SnifferDevice)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(JkRS485Bms),
            cv.Required(CONF_RS485_ADDRESS): cv.int_range(min=0x00, max=0x0F),
            # Reject settings in a wrong order, such as a SOC 0% voltage below the undervoltage protection
            cv.Optional(CONF_CHECK_SETTINGS, default=True): cv.boolean,
            # Time without valid cell info to report the BMS as offline
            # (default: 10 times update_interval, at least 30 s)
            cv.Optional(CONF_OFFLINE_TIMEOUT): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=cv.TimePeriod(seconds=10), max=cv.TimePeriod(seconds=120)),
            ),
        }
    )
    .extend(cv.polling_component_schema("5s"))
    .extend(jk_rs485_sniffer.jk_rs485_sniffer_device_schema())
)

JK_RS485_BMS_COMPONENT_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_JK_RS485_BMS_ID): cv.use_id(JkRS485Bms),
    }
)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])                               #definicion var: BMS (conf_id)
    await cg.register_component(var, config)                              #registro de var y su config
    await jk_rs485_sniffer.register_jk_rs485_bms_device(var, config)      #registro de SNIFFER_DEVICE
    cg.add(var.set_address(config[CONF_RS485_ADDRESS]))                   #JK_RS485_BMS --> address
    cg.add(var.set_check_settings(config[CONF_CHECK_SETTINGS]))
    if CONF_OFFLINE_TIMEOUT in config:
        cg.add(var.set_offline_timeout(config[CONF_OFFLINE_TIMEOUT]))
    hub = await cg.get_variable(config[CONF_JK_RS485_SNIFFER_ID])
    #cg.add(getattr(hub, f"set_bms")(var))
    cg.add(var.set_sniffer_parent(hub))    
