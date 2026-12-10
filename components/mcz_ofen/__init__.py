import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import datetime, number, remote_transmitter, select, sensor, switch, text_sensor, time
from esphome.const import CONF_ID

DEPENDENCIES = ["remote_transmitter"]
AUTO_LOAD = ["text_sensor"]

mcz_ns = cg.esphome_ns.namespace("mcz_ofen")
MczOfen = mcz_ns.class_("MczOfen", cg.Component)

CONF_TRANSMITTER_ID = "transmitter_id"
CONF_TEMPERATURE_ID = "temperature_id"
CONF_TIME_ID = "time_id"
CONF_MODE_ID = "mode_id"
CONF_STUFE_ID = "stufe_id"
CONF_LUEFTER1_ID = "luefter1_id"
CONF_LUEFTER2_ID = "luefter2_id"
CONF_SOLL_ID = "soll_id"
CONF_TIMER_EIN_ID = "timer_ein_id"
CONF_TIMER_AUS_ID = "timer_aus_id"
CONF_LAST_SENT = "last_sent"
CONF_REGELUNG = "regelung"
CONF_TIMER_AKTIV_ID = "timer_aktiv_id"
CONF_TIMER_START_ID = "timer_start_id"
CONF_VERLAUF = "verlauf"
CONF_ADRESSE = "adresse"


def adresse(value):
    """Funkadresse des angelernten Senders: genau 3 Bytes hex, z. B. "AA BB CC" (Bytes 1–3 jedes Pakets)."""
    teile = cv.string_strict(value).replace(":", " ").split()
    try:
        b = [int(x, 16) for x in teile]
    except ValueError as err:
        raise cv.Invalid('adresse: 3 Bytes hex, z. B. "AA BB CC"') from err
    if len(b) != 3 or any(not 0 <= x <= 0xFF for x in b):
        raise cv.Invalid('adresse: genau 3 Bytes hex, z. B. "AA BB CC"')
    if b in ([0xAA, 0xBB, 0xCC], [0, 0, 0], [0xFF, 0xFF, 0xFF]):
        raise cv.Invalid("adresse: das ist der Platzhalter – die Adresse DEINER Fernbedienung eintragen (README)")
    return b


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(MczOfen),
        cv.Required(CONF_TRANSMITTER_ID): cv.use_id(remote_transmitter.RemoteTransmitterComponent),
        cv.Required(CONF_TEMPERATURE_ID): cv.use_id(sensor.Sensor),
        cv.Required(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
        cv.Required(CONF_MODE_ID): cv.use_id(select.Select),
        cv.Required(CONF_STUFE_ID): cv.use_id(number.Number),
        cv.Required(CONF_LUEFTER1_ID): cv.use_id(select.Select),
        cv.Required(CONF_LUEFTER2_ID): cv.use_id(select.Select),
        cv.Required(CONF_SOLL_ID): cv.use_id(number.Number),
        cv.Required(CONF_TIMER_EIN_ID): cv.use_id(datetime.TimeEntity),
        cv.Required(CONF_TIMER_AUS_ID): cv.use_id(datetime.TimeEntity),
        cv.Required(CONF_LAST_SENT): text_sensor.text_sensor_schema(),
        cv.Required(CONF_REGELUNG): text_sensor.text_sensor_schema(),
        cv.Required(CONF_TIMER_AKTIV_ID): cv.use_id(switch.Switch),
        cv.Required(CONF_TIMER_START_ID): cv.use_id(select.Select),
        cv.Required(CONF_VERLAUF): text_sensor.text_sensor_schema(),
        cv.Required(CONF_ADRESSE): adresse,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    for key, setter in (
        (CONF_TRANSMITTER_ID, "set_transmitter"),
        (CONF_TEMPERATURE_ID, "set_temperature"),
        (CONF_TIME_ID, "set_time"),
        (CONF_MODE_ID, "set_mode_select"),
        (CONF_STUFE_ID, "set_stufe_number"),
        (CONF_LUEFTER1_ID, "set_luefter1_select"),
        (CONF_LUEFTER2_ID, "set_luefter2_select"),
        (CONF_SOLL_ID, "set_soll_number"),
        (CONF_TIMER_EIN_ID, "set_timer_ein"),
        (CONF_TIMER_AUS_ID, "set_timer_aus"),
        (CONF_TIMER_AKTIV_ID, "set_timer_aktiv"),
        (CONF_TIMER_START_ID, "set_timer_start_select"),
    ):
        cg.add(getattr(var, setter)(await cg.get_variable(config[key])))
    cg.add(var.set_last_sent_sensor(await text_sensor.new_text_sensor(config[CONF_LAST_SENT])))
    cg.add(var.set_regelung_sensor(await text_sensor.new_text_sensor(config[CONF_REGELUNG])))
    cg.add(var.set_verlauf_sensor(await text_sensor.new_text_sensor(config[CONF_VERLAUF])))
    cg.add(var.set_adresse(*config[CONF_ADRESSE]))
