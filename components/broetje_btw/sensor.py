import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_TEMPERATURE,
    STATE_CLASS_MEASUREMENT,
    UNIT_CELSIUS,
    UNIT_PERCENT,
)

from . import CONF_BROETJE_BTW_ID, BroetjeBTW

DEPENDENCIES = ["broetje_btw"]

TEMP = sensor.sensor_schema(
    unit_of_measurement=UNIT_CELSIUS,
    accuracy_decimals=1,
    device_class=DEVICE_CLASS_TEMPERATURE,
    state_class=STATE_CLASS_MEASUREMENT,
)

SENSORS = {
    # key: (schema, setter)
    "tank_temperature_bottom": TEMP,
    "tank_temperature_top": TEMP,
    "ambient_temperature": TEMP,
    "evaporation_temperature": TEMP,
    "dhw_setpoint": TEMP,
    "tank_fill_level": sensor.sensor_schema(
        unit_of_measurement=UNIT_PERCENT,
        accuracy_decimals=0,
        icon="mdi:water-percent",
        state_class=STATE_CLASS_MEASUREMENT,
    ),
    "showers": sensor.sensor_schema(
        accuracy_decimals=0, icon="mdi:shower-head", state_class=STATE_CLASS_MEASUREMENT
    ),
    "status_code": sensor.sensor_schema(accuracy_decimals=0, icon="mdi:state-machine"),
    "sub_status_code": sensor.sensor_schema(accuracy_decimals=0, icon="mdi:state-machine"),
}

CONFIG_SCHEMA = cv.Schema(
    {cv.GenerateID(CONF_BROETJE_BTW_ID): cv.use_id(BroetjeBTW)}
).extend({cv.Optional(k): v for k, v in SENSORS.items()})


async def to_code(config):
    parent = await cg.get_variable(config[CONF_BROETJE_BTW_ID])
    for key in SENSORS:
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(getattr(parent, f"set_{key}_sensor")(sens))
