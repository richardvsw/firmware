# CYD hardware connection points. Nothing under src/ is changed: copies in the build folder are patched and compiled.
import os

Import("env")

OUT = os.path.join(env.subst("$BUILD_DIR"), "riv_patched")


def once(name, text, anchor, new, start=0):
    i = text.find(anchor, start)
    if i < 0:
        raise SystemExit("RiV_cyd: anchor not found in %s: %r" % (name, anchor))
    return text[:i] + new + text[i + len(anchor):]


def patch_radio(n, s):
    # MQTT only: a radio that transmits nothing. Without any interface the router refuses to send to other nodes
    # before the packet ever reaches MQTT.
    anchor = "std::unique_ptr<RadioInterface> initLoRa()\n{\n"
    return once(n, s, anchor,
                "#ifdef RIV_MQTT_ONLY\n"
                "namespace\n{\n"
                "class RivNoRadio : public RadioInterface\n{\n"
                "  public:\n"
                "    ErrorCode send(meshtastic_MeshPacket *p) override\n"
                "    {\n"
                "        packetPool.release(p); // MQTT already has its copy; nothing goes on air\n"
                "        return ERRNO_OK;\n"
                "    }\n"
                "    uint32_t getPacketTime(uint32_t, bool) override { return 0; }\n"
                "};\n"
                "} // namespace\n"
                "#endif\n\n" + anchor +
                "#ifdef RIV_MQTT_ONLY\n"
                "    {\n"
                "        std::unique_ptr<RadioInterface> none(new RivNoRadio);\n"
                "        none->init();\n"
                "        LOG_INFO(\"MQTT only: no LoRa radio, nothing is transmitted\");\n"
                "        return none;\n"
                "    }\n"
                "#endif\n")


def patch_main(n, s):
    # there is no radio, and the touch controller uses the second SPI peripheral
    anchor = "    SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);\n"
    return once(n, s, anchor, "#ifndef RIV_MQTT_ONLY\n" + anchor + "#endif\n")


def patch_tft(n, s):
    base = s.find("#elif defined(ST7789_CS)\n")
    if base < 0:
        raise SystemExit("RiV_cyd: ST7789 section not found")
    s = once(n, s, "    lgfx::Touch_GT911 _touch_instance;\n",
             "#ifdef RIV_CYD\n    lgfx::Touch_XPT2046 _touch_instance;\n#else\n"
             "    lgfx::Touch_GT911 _touch_instance;\n#endif\n", base)
    s = once(n, s, "            _touch_instance.config(cfg);\n",
             "#ifdef RIV_CYD\n"
             "            cfg.pin_cs = RIV_TOUCH_CS;\n"
             "            cfg.spi_host = VSPI_HOST;\n"
             "            cfg.pin_sclk = RIV_TOUCH_SCLK;\n"
             "            cfg.pin_mosi = RIV_TOUCH_MOSI;\n"
             "            cfg.pin_miso = RIV_TOUCH_MISO;\n"
             "            cfg.pin_int = -1;\n"
             "            cfg.freq = 1000000;\n"
             "            cfg.bus_shared = false;\n"
             "            // raw readings of a typical panel; to be calibrated on the real board\n"
             "            cfg.x_min = 300;\n"
             "            cfg.x_max = 3900;\n"
             "            cfg.y_min = 300;\n"
             "            cfg.y_max = 3900;\n"
             "            cfg.offset_rotation = 0;\n"
             "#endif\n"
             "            _touch_instance.config(cfg);\n", base)
    connect = s.find("bool TFTDisplay::connect()")
    return once(n, s, "    tft->fillScreen(getThemeDefaultOffColor());\n",
                "#ifdef RIV_CYD\n    tft->setRotation(RIV_ROTATION);\n#endif\n"
                "    tft->fillScreen(getThemeDefaultOffColor());\n", connect)


def redirect(rel, fn):
    def middleware(e, node):
        src = node.srcnode().get_abspath()
        with open(src, "r", encoding="utf-8", newline="") as f:
            text = fn(rel, f.read().replace("\r\n", "\n"))
        dst = os.path.join(OUT, os.path.basename(src))
        os.makedirs(OUT, exist_ok=True)
        old = None
        if os.path.exists(dst):
            with open(dst, "r", encoding="utf-8", newline="") as f:
                old = f.read()
        if old != text:
            with open(dst, "w", encoding="utf-8", newline="") as f:
                f.write(text)
        print("RiV_cyd: building patched copy of " + rel)
        return e.Object(os.path.splitext(dst)[0] + ".riv.o", e.File(dst), CPPPATH=[os.path.dirname(src)] + e["CPPPATH"])

    env.AddBuildMiddleware(middleware, "*" + rel)


redirect("mesh/RadioInterface.cpp", patch_radio)
redirect("src/main.cpp", patch_main)
redirect("graphics/TFTDisplay.cpp", patch_tft)
