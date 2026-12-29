import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv

from . import CONF_BROETJE_BTW_ID, BroetjeBTW

DEPENDENCIES = ["broetje_btw"]

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_BROETJE_BTW_ID): cv.use_id(BroetjeBTW),
        cv.Optional("status"): text_sensor.text_sensor_schema(icon="mdi:heat-pump-outline"),
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_BROETJE_BTW_ID])
    if "status" in config:
        sens = await text_sensor.new_text_sensor(config["status"])
        cg.add(parent.set_status_text_sensor(sens))
