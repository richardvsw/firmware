#include "variant.h"
#include "Arduino.h"
#include "driver/gpio.h"
#include "Observer.h" // not sleep.h: that pulls in configuration.h and every library header before the library include paths exist
extern Observable<void *> notifyDeepSleep; // defined in src/sleep.cpp

namespace
{
// Turns the peripheral 3.3 V rail off before deep sleep and holds it low while asleep.
class RailSleeper
{
  public:
    CallbackObserver<RailSleeper, void *> obs = CallbackObserver<RailSleeper, void *>(this, &RailSleeper::onDeepSleep);
    int onDeepSleep(void *unused)
    {
        digitalWrite(PIN_3V3_EN, LOW);
        gpio_hold_en((gpio_num_t)PIN_3V3_EN); // keep it low while the pad is high-Z
        gpio_deep_sleep_hold_en();
        return 0;
    }
};
RailSleeper railSleeper;
} // namespace

// Runs before consoleInit(): no LOG_* here.
void earlyInitVariant()
{
    // release latches left from the last deep sleep
    for (int i = 0; i <= 48; i++)
        if (GPIO_IS_VALID_OUTPUT_GPIO(i))
            gpio_hold_dis((gpio_num_t)i);
    gpio_deep_sleep_hold_dis();

    pinMode(PIN_3V3_EN, OUTPUT);
    digitalWrite(PIN_3V3_EN, HIGH);
    delay(100);

    // all chip selects idle before any bus starts
    pinMode(LORA_CS, OUTPUT);
    digitalWrite(LORA_CS, HIGH);
    pinMode(SDCARD_CS, OUTPUT);
    digitalWrite(SDCARD_CS, HIGH);
    pinMode(TFT_CS, OUTPUT);
    digitalWrite(TFT_CS, HIGH);
    pinMode(TOUCH_RST, OUTPUT);
    digitalWrite(TOUCH_RST, HIGH);
    delay(100);
}

// After radio init, so the radio is put to sleep before the rail goes off.
void lateInitVariant()
{
    railSleeper.obs.observe(&notifyDeepSleep);
}
