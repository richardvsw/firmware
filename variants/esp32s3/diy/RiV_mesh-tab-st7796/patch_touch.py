import os
from SCons.Script import Import

Import("env")

SRC = env.subst("$PROJECT_DIR/.pio/libdeps/${PIOENV}/LovyanGFX/src/lgfx/v1/touch/Touch_FT5x06.cpp")

OLD = """    _inited = _write_reg(0x00, 0x00)
          && _read_reg(FT5x06_CIPHER_REG, tmp, 6)
          && _write_reg(FT5x06_INTMODE_REG, 0x00) // INT Polling mode
          && tmp[5]
          ;
"""

NEW = """    bool w0 = _write_reg(0x00, 0x00);
    bool rd = _read_reg(FT5x06_CIPHER_REG, tmp, 6);
    bool wi = _write_reg(FT5x06_INTMODE_REG, 0x00);
    Serial.printf("FT5x06 touch init: write0=%d read=%d intmode=%d id=%02x %02x %02x %02x %02x %02x addr=%02x\\n", w0, rd, wi, tmp[0], tmp[1],
                  tmp[2], tmp[3], tmp[4], tmp[5], (unsigned)_cfg.i2c_addr);
    _inited = w0 && rd && wi; // some FT6336 chips return 0 as vendor id
"""

# The screen sleep puts the FT6336 in hibernate, which it only leaves through its reset pin. The stock wakeup() first talks to the
# chip over I2C, gets no answer while it hibernates and returns before it pulses anything, so touch stayed dead until a reboot.
OLD_WAKE = """  void Touch_FT5x06::wakeup(void)
  {
    if (!_check_init()) return;
    if (_cfg.pin_int >= 0)
    {
      lgfx::pinMode(_cfg.pin_int, pin_mode_t::input_pulldown);
      delayMicroseconds(512);
      lgfx::pinMode(_cfg.pin_int, pin_mode_t::input_pullup);
    }
    _write_reg(FT5x06_POWER_REG, FT5x06_MONITOR);
  }
"""

NEW_WAKE = """  void Touch_FT5x06::wakeup(void)
  {
    // RIV touch wake: reset first, a hibernating FT6336 does not answer on I2C
    if (_cfg.pin_rst >= 0)
    {
      lgfx::pinMode(_cfg.pin_rst, pin_mode_t::output);
      lgfx::gpio_lo(_cfg.pin_rst);
      lgfx::delay(5);
      lgfx::gpio_hi(_cfg.pin_rst);
      lgfx::delay(300); // the controller needs about 300 ms after reset before it answers
    }
    else if (_cfg.pin_int >= 0)
    {
      lgfx::pinMode(_cfg.pin_int, pin_mode_t::input_pulldown);
      delayMicroseconds(512);
      lgfx::pinMode(_cfg.pin_int, pin_mode_t::input_pullup);
    }
    if (_cfg.pin_int >= 0)
      lgfx::pinMode(_cfg.pin_int, pin_mode_t::input_pullup);
    if (!_check_init()) return;
    _write_reg(FT5x06_POWER_REG, FT5x06_MONITOR);
  }
"""

# init() only holds reset low for 1 ms and reads the chip at once. A cold boot hides that (the other start-up work takes longer than the
# chip needs), a warm reboot does not: the read came back all zeros and touch stayed dead until power was cycled.
OLD_INIT = """      lgfx::gpio_lo(_cfg.pin_rst);
      lgfx::delay(1);
      lgfx::gpio_hi(_cfg.pin_rst);
    }

    if (_cfg.pin_int >= 0)
    {
      lgfx::pinMode(_cfg.pin_int, pin_mode_t::input_pullup);
    }
    return (lgfx::i2c::init"""

NEW_INIT = """      lgfx::gpio_lo(_cfg.pin_rst);
      lgfx::delay(5); // RIV touch init
      lgfx::gpio_hi(_cfg.pin_rst);
      lgfx::delay(300); // the controller needs about 300 ms after reset before it answers
    }

    if (_cfg.pin_int >= 0)
    {
      lgfx::pinMode(_cfg.pin_int, pin_mode_t::input_pullup);
    }
    return (lgfx::i2c::init"""

if os.path.exists(SRC):
    with open(SRC, "r", encoding="utf-8", newline="") as f:
        s = f.read()
    crlf = "\r\n" in s
    s = s.replace("\r\n", "\n")
    changed = False
    if "FT5x06 touch init" not in s and OLD in s:
        s = s.replace(OLD, NEW, 1)
        s = s.replace('#include "Touch_FT5x06.hpp"\n', '#include "Touch_FT5x06.hpp"\n#include <Arduino.h>\n#include <Wire.h>\n', 1)
        changed = True
    elif "FT5x06 touch init" not in s:
        print("TOUCH-PATCH WARNING: anchor not found in", SRC)
    if "RIV touch wake" not in s and OLD_WAKE in s:
        s = s.replace(OLD_WAKE, NEW_WAKE, 1)
        changed = True
    elif "RIV touch wake" not in s:
        print("TOUCH-PATCH WARNING: wakeup anchor not found in", SRC)
    if "RIV touch init" not in s and OLD_INIT in s:
        s = s.replace(OLD_INIT, NEW_INIT, 1)
        changed = True
    elif "RIV touch init" not in s:
        print("TOUCH-PATCH WARNING: init anchor not found in", SRC)
    if changed:
        with open(SRC, "w", encoding="utf-8", newline="") as f:
            f.write(s.replace("\n", "\r\n") if crlf else s)
        print("Patched", SRC)
