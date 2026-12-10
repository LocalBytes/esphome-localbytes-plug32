from esphome import automation
import esphome.codegen as cg
from esphome.components import binary_sensor, number, output, switch, wifi
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    CONF_INITIAL_VALUE,
    CONF_POWER,
    CONF_SSID,
    CONF_VOLTAGE,
)
from esphome.core import CORE, ID
import esphome.final_validate as fv
from esphome.types import ConfigType

CODEOWNERS = ["@LocalBytes"]
DEPENDENCIES = ["wifi"]

CONF_ARM_TIMEOUT = "arm_timeout"
CONF_BUTTON_ID = "button_id"
CONF_CURRENT_RESISTOR_ID = "current_resistor_id"
CONF_DETECT_TIMEOUT = "detect_timeout"
CONF_FAIL_LED_ID = "fail_led_id"
CONF_PASS_LED_ID = "pass_led_id"
CONF_POWER_MONITOR_ID = "power_monitor_id"
CONF_REFERENCE_POWER = "reference_power"
CONF_REFERENCE_VOLTAGE = "reference_voltage"
CONF_RELAY_ID = "relay_id"
CONF_VOLTAGE_DIVIDER_ID = "voltage_divider_id"

HLW8032Component = cg.esphome_ns.namespace("hlw8032").class_("HLW8032Component")

factory_test_ns = cg.esphome_ns.namespace("factory_test")
FactoryTestComponent = factory_test_ns.class_("FactoryTestComponent", cg.Component)
IsActiveCondition = factory_test_ns.class_(
    "IsActiveCondition",
    automation.Condition,
    cg.Parented.template(FactoryTestComponent),
)

power = cv.float_with_unit("power", "(W|w|watt|Watt|watts|Watts)?")

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(FactoryTestComponent),
        # Defaults live in factory_test.h
        cv.Optional(CONF_SSID): cv.ssid,
        cv.Optional(CONF_DETECT_TIMEOUT): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_ARM_TIMEOUT): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_REFERENCE_VOLTAGE): cv.voltage,
        cv.Optional(CONF_REFERENCE_POWER): power,
        cv.Required(CONF_BUTTON_ID): cv.use_id(binary_sensor.BinarySensor),
        cv.Required(CONF_RELAY_ID): cv.use_id(switch.Switch),
        cv.Required(CONF_PASS_LED_ID): cv.use_id(output.BinaryOutput),
        cv.Required(CONF_FAIL_LED_ID): cv.use_id(output.BinaryOutput),
        cv.Required(CONF_POWER_MONITOR_ID): cv.use_id(HLW8032Component),
        cv.Required(CONF_VOLTAGE_DIVIDER_ID): cv.use_id(number.Number),
        cv.Required(CONF_CURRENT_RESISTOR_ID): cv.use_id(number.Number),
    }
).extend(cv.COMPONENT_SCHEMA)

_MONITOR_SENSORS = (
    (CONF_VOLTAGE, "set_voltage_sensor"),
    (CONF_POWER, "set_power_sensor"),
)
_DESIGN_NUMBERS = (
    (CONF_VOLTAGE_DIVIDER_ID, "set_design_voltage_divider"),
    (CONF_CURRENT_RESISTOR_ID, "set_design_current_resistor"),
)


def _find_config(full_config: ConfigType, domain: str, id_: ID) -> ConfigType:
    for conf in full_config.get(domain, []):
        if conf.get(CONF_ID) == id_:
            return conf
    raise cv.Invalid(f"No {domain} with ID '{id_}'")


def _final_validate(config: ConfigType) -> ConfigType:
    full_config = fv.full_config.get()
    monitor = _find_config(full_config, "sensor", config[CONF_POWER_MONITOR_ID])
    for key, _ in _MONITOR_SENSORS:
        if key not in monitor:
            raise cv.Invalid(f"The power monitor needs a {key} sensor")
    for conf_key, _ in _DESIGN_NUMBERS:
        number_config = _find_config(full_config, "number", config[conf_key])
        if CONF_INITIAL_VALUE not in number_config:
            raise cv.Invalid(f"'{config[conf_key]}' needs an initial_value: the design value")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate

_OPTIONAL_VALUES = (
    (CONF_SSID, "set_ssid"),
    (CONF_DETECT_TIMEOUT, "set_detect_timeout"),
    (CONF_ARM_TIMEOUT, "set_arm_timeout"),
    (CONF_REFERENCE_VOLTAGE, "set_reference_voltage"),
    (CONF_REFERENCE_POWER, "set_reference_power"),
)
_SETTERS = (
    (CONF_BUTTON_ID, "set_button"),
    (CONF_RELAY_ID, "set_relay"),
    (CONF_PASS_LED_ID, "set_pass_led"),
    (CONF_FAIL_LED_ID, "set_fail_led"),
    (CONF_VOLTAGE_DIVIDER_ID, "set_voltage_divider_number"),
    (CONF_CURRENT_RESISTOR_ID, "set_current_resistor_number"),
)


async def to_code(config: ConfigType) -> None:
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    wifi.request_wifi_scan_results_listener()
    # Otherwise a plug with a saved network only scans for that network
    wifi.request_wifi_scan_results()

    for conf_key, setter in _OPTIONAL_VALUES:
        if conf_key in config:
            cg.add(getattr(var, setter)(config[conf_key]))

    monitor = _find_config(CORE.config, "sensor", config[CONF_POWER_MONITOR_ID])
    for key, setter in _MONITOR_SENSORS:
        target = await cg.get_variable(monitor[key][CONF_ID])
        cg.add(getattr(var, setter)(target))
    for conf_key, setter in _DESIGN_NUMBERS:
        number_config = _find_config(CORE.config, "number", config[conf_key])
        cg.add(getattr(var, setter)(number_config[CONF_INITIAL_VALUE]))

    for conf_key, setter in _SETTERS:
        target = await cg.get_variable(config[conf_key])
        cg.add(getattr(var, setter)(target))


automation.register_parented_condition(
    "factory_test.is_active",
    IsActiveCondition,
    automation.maybe_simple_id({cv.GenerateID(): cv.use_id(FactoryTestComponent)}),
)
