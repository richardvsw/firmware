"""MAS TAB: guard the ESP-IDF PHY PLL tracking timer.

With no access point in reach the Wi-Fi code goes through its "disconnected sleep" path and disables the PHY, which stops and
deletes the PLL tracking timer. That timer is created when the PHY is enabled, and on this path it does not exist, so
esp_timer_stop(NULL) / esp_timer_delete(NULL) panic with LoadProhibited / StoreProhibited about every 30 s while the node searches
for its network. The guard does nothing when there is no timer, and a second init does not create a second one.

The file belongs to the framework-espidf package, the patch is idempotent and the IDF libraries are rebuilt from it (the sdkconfig
line in the env changes with it, that is what makes the build rebuild them)."""
import os

Import("env")

pkg = env.PioPlatform().get_package_dir("framework-espidf")
path = os.path.join(pkg or "", "components", "esp_phy", "src", "phy_common.c")

OLD_INIT = """void phy_track_pll_init(void)
{
    const esp_timer_create_args_t phy_track_pll_timer_args = {"""
NEW_INIT = """void phy_track_pll_init(void)
{
    if (phy_track_pll_timer != NULL) { // RIV phy guard
        return;
    }
    const esp_timer_create_args_t phy_track_pll_timer_args = {"""
OLD_DEINIT = """void phy_track_pll_deinit(void)
{
    ESP_ERROR_CHECK(esp_timer_stop(phy_track_pll_timer));
    ESP_ERROR_CHECK(esp_timer_delete(phy_track_pll_timer));
}"""
NEW_DEINIT = """void phy_track_pll_deinit(void)
{
    if (phy_track_pll_timer == NULL) { // RIV phy guard: never created on the disconnected sleep path
        return;
    }
    esp_timer_stop(phy_track_pll_timer);
    esp_timer_delete(phy_track_pll_timer);
    phy_track_pll_timer = NULL;
}"""

if not os.path.exists(path):
    print("PHY-PATCH WARNING: file not found:", path)
else:
    with open(path, "r", encoding="utf-8", newline="") as f:
        s = f.read()
    crlf = "\r\n" in s
    s = s.replace("\r\n", "\n")
    if "RIV phy guard" in s:
        pass
    elif OLD_INIT in s and OLD_DEINIT in s:
        s = s.replace(OLD_INIT, NEW_INIT, 1).replace(OLD_DEINIT, NEW_DEINIT, 1)
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(s.replace("\n", "\r\n") if crlf else s)
        print("Patched", path)
    else:
        print("PHY-PATCH WARNING: anchors not found in", path)
