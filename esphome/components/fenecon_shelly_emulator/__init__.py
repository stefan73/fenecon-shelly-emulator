import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import CONF_ID
from esphome.core import CORE

AUTO_LOAD = ["sensor"]
DEPENDENCIES = ["network"]

CONF_POWER_SENSOR = "power_sensor"
CONF_ENERGY_SENSOR = "energy_sensor"
CONF_TIMEOUT_SECONDS = "timeout_seconds"
CONF_DEVICE_NAME = "device_name"
CONF_MODEL = "model"
CONF_APP = "app"
CONF_FIRMWARE_VERSION = "firmware_version"
CONF_OVERPOWER_LIMIT_W = "overpower_limit_w"
CONF_MAC_OVERRIDE = "mac_override"

fenecon_ns = cg.esphome_ns.namespace("fenecon_shelly_emulator")
FeneconShellyEmulator = fenecon_ns.class_("FeneconShellyEmulator", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(FeneconShellyEmulator),
        cv.Required(CONF_POWER_SENSOR): cv.use_id(sensor.Sensor),
        cv.Required(CONF_ENERGY_SENSOR): cv.use_id(sensor.Sensor),
        cv.Optional(CONF_TIMEOUT_SECONDS, default=120): cv.int_range(min=5, max=3600),
        cv.Optional(CONF_DEVICE_NAME, default="Virtual Plug S Gen3"): cv.string_strict,
        cv.Optional(CONF_MODEL, default="S3PL-00112EU"): cv.string_strict,
        cv.Optional(CONF_APP, default="PlugSG3"): cv.string_strict,
        cv.Optional(CONF_FIRMWARE_VERSION, default="1.5.1"): cv.string_strict,
        cv.Optional(CONF_OVERPOWER_LIMIT_W, default=20000.0): cv.float_range(min=0.0),
        cv.Optional(CONF_MAC_OVERRIDE, default=""): cv.string_strict,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    if CORE.is_esp32:
        cg.add_library("WiFi", None)
        cg.add_library("WebServer", None)

    power_sensor = await cg.get_variable(config[CONF_POWER_SENSOR])
    cg.add(var.set_power_sensor(power_sensor))

    energy_sensor = await cg.get_variable(config[CONF_ENERGY_SENSOR])
    cg.add(var.set_energy_sensor(energy_sensor))

    cg.add(var.set_timeout_seconds(config[CONF_TIMEOUT_SECONDS]))
    cg.add(var.set_device_name(config[CONF_DEVICE_NAME]))
    cg.add(var.set_model(config[CONF_MODEL]))
    cg.add(var.set_app(config[CONF_APP]))
    cg.add(var.set_firmware_version(config[CONF_FIRMWARE_VERSION]))
    cg.add(var.set_overpower_limit_w(config[CONF_OVERPOWER_LIMIT_W]))
    cg.add(var.set_mac_override(config[CONF_MAC_OVERRIDE]))
