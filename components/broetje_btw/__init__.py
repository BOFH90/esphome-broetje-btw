"""Brötje BTW B (BDR Thermea CU-HW-01) – passive L-BUS (CAN) reader.

Listens to the CANopen traffic between the control panel and the main board and decodes
the values the panel polls. Never transmits.
"""
import esphome.codegen as cg
from esphome.components import output
from esphome.components.canbus import CONF_CANBUS_ID, CanbusComponent
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@BOFH90"]
DEPENDENCIES = ["canbus"]
AUTO_LOAD = ["sensor", "text_sensor", "binary_sensor"]
MULTI_CONF = False

CONF_BROETJE_BTW_ID = "broetje_btw_id"
CONF_LOG_FRAMES = "log_frames"
CONF_LANGUAGE = "language"
CONF_FAULT_LED = "fault_led"
CONF_FAULT_TIMEOUT = "fault_timeout"

broetje_btw_ns = cg.esphome_ns.namespace("broetje_btw")
BroetjeBTW = broetje_btw_ns.class_("BroetjeBTW", cg.PollingComponent)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(BroetjeBTW),
        cv.Required(CONF_CANBUS_ID): cv.use_id(CanbusComponent),
        cv.Optional(CONF_LOG_FRAMES, default=True): cv.boolean,
        cv.Optional(CONF_LANGUAGE, default="en"): cv.one_of("en", "de", lower=True),
        cv.Optional(CONF_FAULT_LED): cv.use_id(output.BinaryOutput),
        cv.Optional(CONF_FAULT_TIMEOUT, default="60s"): cv.positive_time_period_milliseconds,
    }
).extend(cv.polling_component_schema("10s"))


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    canbus = await cg.get_variable(config[CONF_CANBUS_ID])
    cg.add(var.set_canbus(canbus))
    cg.add(var.set_log_frames(config[CONF_LOG_FRAMES]))
    cg.add(var.set_language_de(config[CONF_LANGUAGE] == "de"))
    cg.add(var.set_fault_timeout(config[CONF_FAULT_TIMEOUT]))
    if CONF_FAULT_LED in config:
        led = await cg.get_variable(config[CONF_FAULT_LED])
        cg.add(var.set_fault_led(led))
