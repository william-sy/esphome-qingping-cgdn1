"""One-shot raw dump of the *inactive* OTA slot (normally the stock firmware) over TCP.

Opt-in (substitution `dump`). Read it with:  (echo "$TOKEN"; sleep 60) | nc <device-ip> 8266 > stock_slot.bin
Safeguards: a mandatory shared token, one complete dump then the listener closes, and the slot is
refused unless its app descriptor is readable and names a different project than the running
image (a previous ESPHome build there would hold the same API key / WiFi password).
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_PORT

CONF_TOKEN = "token"
CONF_EXPECT_PROJECT = "expect_project"
CODEOWNERS = ["@william-sy"]
DEPENDENCIES = ["esp32", "network"]

ns = cg.esphome_ns.namespace("cgdn1_dump")
Cgdn1Dump = ns.class_("Cgdn1Dump", cg.Component)

def _real_token(value):
    if value.startswith("change-me"):
        raise cv.Invalid("dump_token is still the placeholder from secrets.yaml.example: set your own")
    return value


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(Cgdn1Dump),
        cv.Optional(CONF_PORT, default=8266): cv.port,
        # Exact project_name the slot must report (allowlist, fail closed). Unset: only the
        # denylist applies; the log prints the slot's name, put it here to lock it in.
        cv.Optional(CONF_EXPECT_PROJECT): cv.All(cv.string_strict, cv.Length(min=1, max=31)),
        cv.Required(CONF_TOKEN): cv.All(cv.string_strict, cv.Length(min=16, max=64), _real_token),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    cg.add_global(cg.RawStatement('#include "esphome/components/cgdn1_dump/cgdn1_dump.h"'))
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_port(config[CONF_PORT]))
    cg.add(var.set_token(config[CONF_TOKEN]))
    if CONF_EXPECT_PROJECT in config:
        cg.add(var.set_expect_project(config[CONF_EXPECT_PROJECT]))
