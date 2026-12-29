# MAS TAB: INA219 wrote environment fields even for a power metrics request (the app showed "Channel 3 0.00V").
# Compiles a patched copy from the build folder, src/ stays untouched.
import os

Import("env")

OLD = """    measurement->variant.environment_metrics.has_voltage = true;
    measurement->variant.environment_metrics.has_current = true;
"""
NEW = """    if (measurement->which_variant == meshtastic_Telemetry_power_metrics_tag) { // RIV ina219 power metrics
        measurement->variant.power_metrics.has_ch1_voltage = true;
        measurement->variant.power_metrics.has_ch1_current = true;
        measurement->variant.power_metrics.ch1_voltage = ina219.getBusVoltage_V();
        measurement->variant.power_metrics.ch1_current = ina219.getCurrent_mA() * INA219_MULTIPLIER;
        return true;
    }

""" + OLD


def patched(env, node):
    src = node.srcnode().get_abspath()
    with open(src, "r", encoding="utf-8") as f:
        s = f.read()
    assert s.count(OLD) == 1, "patch_ina219: anchor not found"
    out = os.path.join(env.subst("$BUILD_DIR"), "riv_gen", "INA219Sensor.cpp")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        f.write(s.replace(OLD, NEW))
    print("patch_ina219: compiling " + out)
    return env.Object(
        target=out + ".o", source=env.File(out), CPPPATH=env["CPPPATH"] + [os.path.dirname(src)]
    )


env.AddBuildMiddleware(patched, "*INA219Sensor.cpp")
