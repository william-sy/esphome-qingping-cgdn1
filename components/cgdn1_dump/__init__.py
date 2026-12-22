"""One-shot raw dump of the *inactive* OTA slot (normally the stock firmware) over TCP.

Opt-in (substitution `dump`). Read it with:  nc <device-ip> 8266 > stock_slot.bin
The running slot is never served, so the API key / WiFi password in it stay private.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_PORT

CODEOWNERS = ["@william-sy"]
DEPENDENCIES = ["esp32", "network"]

ns = cg.esphome_ns.namespace("cgdn1_dump")
Cgdn1Dump = ns.class_("Cgdn1Dump", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(Cgdn1Dump),
        cv.Optional(CONF_PORT, default=8266): cv.port,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    cg.add_global(cg.RawStatement('#include "esphome/components/cgdn1_dump/cgdn1_dump.h"'))
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_port(config[CONF_PORT]))
