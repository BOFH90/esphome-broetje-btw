import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import DEVICE_CLASS_PROBLEM

from . import CONF_BROETJE_BTW_ID, BroetjeBTW

DEPENDENCIES = ["broetje_btw"]

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_BROETJE_BTW_ID): cv.use_id(BroetjeBTW),
        cv.Optional("can_fault"): binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_PROBLEM),
        cv.Optional("pv_active"): binary_sensor.binary_sensor_schema(icon="mdi:solar-power"),
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_BROETJE_BTW_ID])
    if "can_fault" in config:
        sens = await binary_sensor.new_binary_sensor(config["can_fault"])
        cg.add(parent.set_can_fault_binary_sensor(sens))
    if "pv_active" in config:
        sens = await binary_sensor.new_binary_sensor(config["pv_active"])
        cg.add(parent.set_pv_active_binary_sensor(sens))
