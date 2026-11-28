// CardputerZero: the battery as Linux reports it (BQ27220 fuel gauge, /sys/class/power_supply), and Linux's time zone.
#include "NodeDB.h"
#include "Power.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace
{
class CzBattery : public HasBatteryLevel
{
    char dir[300] = "";

    bool find()
    {
        if (dir[0])
            return true;
        DIR *d = opendir("/sys/class/power_supply");
        if (!d)
            return false;
        while (struct dirent *e = readdir(d)) {
            if (e->d_name[0] == '.')
                continue;
            char base[300], type[24];
            snprintf(base, sizeof(base), "/sys/class/power_supply/%s", e->d_name);
            if (text(base, "type", type, sizeof(type)) && strcmp(type, "Battery") == 0) {
                snprintf(dir, sizeof(dir), "%s", base);
                break;
            }
        }
        closedir(d);
        return dir[0] != 0;
    }

    static bool text(const char *base, const char *name, char *out, size_t n)
    {
        char path[340];
        snprintf(path, sizeof(path), "%s/%s", base, name);
        FILE *f = fopen(path, "r");
        if (!f)
            return false;
        bool ok = fgets(out, (int)n, f) != nullptr;
        fclose(f);
        if (ok)
            out[strcspn(out, "\r\n")] = 0;
        return ok;
    }

    long number(const char *name, long fallback)
    {
        char buf[24];
        return find() && text(dir, name, buf, sizeof(buf)) ? atol(buf) : fallback;
    }

    bool status(const char *want)
    {
        char buf[24];
        return find() && text(dir, "status", buf, sizeof(buf)) && strcmp(buf, want) == 0;
    }

  public:
    int getBatteryPercent() override { return (int)number("capacity", -1); }
    uint16_t getBattVoltage() override { return (uint16_t)(number("voltage_now", 0) / 1000); }
    bool isBatteryConnect() override { return number("present", 0) == 1; }
    // there is no charger "online" file: anything but discharging means external power
    bool isVbusIn() override { return find() && !status("Discharging"); }
    bool isCharging() override { return status("Charging"); }
    bool available() { return find() && isBatteryConnect(); }
};

CzBattery czBattery;
} // namespace

void lateInitVariant()
{
    if (power && czBattery.available())
        power->setBatterySensor(&czBattery);
    // no time zone chosen in the app: show the time as Linux does, not as UTC
    if (!config.device.tzdef[0]) {
        unsetenv("TZ");
        tzset();
    }
}
