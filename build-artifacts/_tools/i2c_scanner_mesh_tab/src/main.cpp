#include <Arduino.h>
#include <Wire.h>

// pins of the mesh-tab touch panel (FT6336 at 0x38)
static const int SDA_PIN = 18;
static const int SCL_PIN = 17;
static const int RST_PIN = 1;
static const int INT_PIN = 21;
static const uint8_t TOUCH_ADDR = 0x38;

// the text goes to the USB port and to the UART pins, the serial monitor can be on either
static char line[200];
static void out(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    Serial.print(line);
    Serial0.print(line);
}

static int scan()
{
    int found = 0;
    out("scan:");
    for (uint8_t a = 1; a < 127; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) {
            out(" 0x%02x", a);
            found++;
        }
    }
    out("  (%d found)\n", found);
    return found;
}

// write the register number with a stop, then read, no repeated start
static bool readReg(uint8_t reg, uint8_t *buf, size_t len)
{
    Wire.beginTransmission(TOUCH_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(true) != 0)
        return false;
    if (Wire.requestFrom((uint16_t)TOUCH_ADDR, (uint8_t)len, true) != len)
        return false;
    for (size_t i = 0; i < len; i++)
        buf[i] = Wire.read();
    return true;
}

void setup()
{
    Serial.begin(115200);
    Serial0.begin(115200);
    delay(3000);
    out("\nI2C scanner: SDA=%d SCL=%d touch RST=%d INT=%d, the touch chip should be at 0x38\n", SDA_PIN, SCL_PIN, RST_PIN, INT_PIN);
    pinMode(INT_PIN, INPUT_PULLUP);
    Wire.begin(SDA_PIN, SCL_PIN, 100000);
    Wire.setTimeOut(100);
}

void loop()
{
    static int round = 0;
    round++;
    // odd rounds: reset line left alone, even rounds: reset pulsed low then high
    if (round % 2 == 0) {
        pinMode(RST_PIN, OUTPUT);
        digitalWrite(RST_PIN, LOW);
        delay(10);
        digitalWrite(RST_PIN, HIGH);
        delay(300);
        out("round %d: RST (GPIO%d) pulsed low then high\n", round, RST_PIN);
    } else {
        pinMode(RST_PIN, INPUT);
        out("round %d: RST (GPIO%d) released, floating\n", round, RST_PIN);
    }
    out("INT (GPIO%d) level = %d\n", INT_PIN, digitalRead(INT_PIN));
    int found = scan();
    Wire.beginTransmission(TOUCH_ADDR);
    int err = Wire.endTransmission();
    out("probe 0x38: result %d (0 = answers, 2 = no answer to the address, 3 = no answer to data, 5 = timeout)\n", err);
    uint8_t id[6] = {0};
    if (readReg(0xA3, id, 6))
        out("0x38 registers A3..A8: %02x %02x %02x %02x %02x %02x  (A3 chip id, A8 vendor id)\n", id[0], id[1], id[2], id[3], id[4], id[5]);
    else
        out("0x38 register read failed\n");
    uint8_t pts = 0;
    if (readReg(0x02, &pts, 1))
        out("touch points = %d (touch the screen now)\n", pts & 0x0F);
    if (found == 0)
        out("nothing on the bus: check SDA/SCL wires, 3V3 and GND of the touch panel\n");
    out("\n");
    delay(2000);
}
