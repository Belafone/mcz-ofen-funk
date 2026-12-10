"""Login-Seite /login für die Ofen-Oberfläche: ohne Anmeldung erreichbar, ausfüllbar von Passwort-Managern."""

import gzip
from pathlib import Path

import esphome.codegen as cg
from esphome.components import web_server_base
from esphome.components.web_server_base import CONF_WEB_SERVER_BASE_ID
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_RAW_DATA_ID

DEPENDENCIES = ["web_server"]
AUTO_LOAD = ["web_server_base"]

ofen_login_ns = cg.esphome_ns.namespace("ofen_login")
OfenLogin = ofen_login_ns.class_("OfenLogin", cg.Component)

HIER = Path(__file__).parent
PLATZHALTER = "/*LOGIN_JS*/"


def seite_gzip() -> bytes:
    html = (HIER / "login.html").read_text(encoding="utf-8")
    js = (HIER / "login.js").read_text(encoding="utf-8")
    if html.count(PLATZHALTER) != 1:
        raise cv.Invalid(f"login.html braucht genau einen {PLATZHALTER}")
    # mtime=0: gleiche Eingabe → gleiche Bytes → kein unnötiger Neubau
    return gzip.compress(html.replace(PLATZHALTER, js).encode("utf-8"), mtime=0)


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(OfenLogin),
            cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(web_server_base.WebServerBase),
            cv.GenerateID(CONF_RAW_DATA_ID): cv.declare_id(cg.uint8),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp8266,
)


async def to_code(config):
    base = await cg.get_variable(config[CONF_WEB_SERVER_BASE_ID])
    var = cg.new_Pvariable(config[CONF_ID], base)
    await cg.register_component(var, config)
    daten = seite_gzip()
    arr = cg.progmem_array(config[CONF_RAW_DATA_ID], list(daten))
    cg.add(var.set_seite(arr, len(daten)))
