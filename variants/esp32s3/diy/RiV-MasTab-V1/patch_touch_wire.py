# MAS TAB: touch (FT6336) and INA219 share I2C pins 16/17. LovyanGFX drives the peripheral itself and the INA219 stopped
# answering afterwards. The touch driver goes through Arduino Wire instead. Runs after patch_touch.py, library copy only.
import os

Import("env")

SRC = env.subst("$PROJECT_DIR/.pio/libdeps/${PIOENV}/LovyanGFX/src/lgfx/v1/touch/Touch_FT5x06.cpp")

REGS = """  // RIV touch over Wire
  bool Touch_FT5x06::_write_reg(uint8_t reg, uint8_t val)
  {
    Wire.beginTransmission((uint8_t)_cfg.i2c_addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
  }

  bool Touch_FT5x06::_read_reg(uint8_t reg, uint8_t *data, size_t length)
  {
    Wire.beginTransmission((uint8_t)_cfg.i2c_addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((uint8_t)_cfg.i2c_addr, (uint8_t)length) != length) return false;
    for (size_t i = 0; i < length; ++i) data[i] = Wire.read();
    return true;
  }

"""

DATA = """  size_t Touch_FT5x06::_read_data(uint8_t* readdata)
  {
    // register 0x02: number of points, then 6 bytes per point (the last two of the last point are not needed)
    if (!_read_reg(0x02, readdata, 1)) return 0;
    uint_fast8_t points = std::min<uint_fast8_t>(max_touch_points, readdata[0] & 0x0Fu);
    if (!points) return 1;
    uint8_t buf[30];
    size_t len = points * 6 - 1;
    if (!_read_reg(0x02, buf, len)) return 0;
    memcpy(readdata, buf, len);
    return len;
  }

"""


def cut(s, start, end, new):
    a = s.index(start)
    b = s.index(end, a)
    return s[:a] + new + s[b:]


if os.path.exists(SRC):
    with open(SRC, "r", encoding="utf-8", newline="") as f:
        s = f.read()
    crlf = "\r\n" in s
    s = s.replace("\r\n", "\n")
    if "RIV touch over Wire" not in s:
        s = cut(s, "  bool Touch_FT5x06::_write_reg(", "  bool Touch_FT5x06::_check_init(", REGS)
        s = cut(s, "  size_t Touch_FT5x06::_read_data(", "  uint_fast8_t Touch_FT5x06::getTouchRaw(", DATA)
        old = "    return (lgfx::i2c::init(_cfg.i2c_port, _cfg.pin_sda, _cfg.pin_scl).has_value()) && _check_init();\n"
        assert s.count(old) == 1, "patch_touch_wire: init anchor not found"
        s = s.replace(old, "    Wire.begin((int)_cfg.pin_sda, (int)_cfg.pin_scl);\n    Wire.setClock(_cfg.freq);\n"
                           "    return _check_init();\n")
        if "#include <Wire.h>" not in s:
            s = s.replace('#include "Touch_FT5x06.hpp"\n', '#include "Touch_FT5x06.hpp"\n#include <Arduino.h>\n#include <Wire.h>\n', 1)
        with open(SRC, "w", encoding="utf-8", newline="") as f:
            f.write(s.replace("\n", "\r\n") if crlf else s)
        print("patch_touch_wire: patched " + SRC)
