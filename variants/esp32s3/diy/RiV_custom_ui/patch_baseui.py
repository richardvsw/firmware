# Connects RiV_custom_ui to BaseUI. Nothing under src/ is changed: each file below is copied into the build
# folder, the copy is patched, and the copy is compiled instead. Only environments that load this script are affected.
import os

Import("env")

OUT = os.path.join(env.subst("$BUILD_DIR"), "riv_patched")
GUARD = "#ifdef RIV_CUSTOM_UI\n%s#endif\n"


def patch(name, text, anchor, add, after=True):
    if text.count(anchor) != 1:
        raise SystemExit("RiV_custom_ui: anchor found %d times in %s: %r" % (text.count(anchor), name, anchor))
    block = GUARD % add
    return text.replace(anchor, anchor + block if after else block + anchor, 1)


def patch_screen(n, s):
    s = patch(n, s, '#include "main.h"\n', '#include "RivUi.h"\n')
    # one frame for the whole UI, in place of the BaseUI frame carousel (a critical fault frame stays first)
    s = patch(n, s, "    fsi.frameCount = numframes;   // Total framecount is used to apply FOCUS_PRESERVE\n",
              "    {\n"
              "        const size_t rivAt = error_code ? 1 : 0;\n"
              "        numframes = rivAt;\n"
              "        normalFrames[numframes++] = rivui::drawFrame;\n"
              "        const uint8_t faultAt = error_code ? 0 : 255;\n"
              "        fsi = FramesetInfo();\n"
              "        fsi.positions.fault = faultAt;\n"
              "        fsi.positions.home = rivAt;\n"
              "        fsi.positions.textMessage = rivAt;\n"
              "        indicatorIcons.clear();\n"
              "        moduleFrames.clear();\n"
              "        focus = FOCUS_DEFAULT;\n"
              "    }\n", after=False)
    # keys go to this UI first (menus and popups are handled earlier, so they keep working)
    s = patch(n, s, "    // UP/DOWN in message screen scrolls through message threads\n",
              "    if (showingNormalScreen && ui->getUiState()->currentFrame == framesetInfo.positions.home) {\n"
              "        if (rivui::handleInput(event)) {\n"
              "            setFastFramerate();\n"
              "            updateUiFrame(ui);\n"
              "        }\n"
              "        return 0;\n"
              "    }\n", after=False)
    s = patch(n, s, "    textMessageFrameShown = showingNormalScreen && framesetInfo.positions.textMessage != 255 && ui &&\n"
                    "                            ui->getUiState()->currentFrame == framesetInfo.positions.textMessage;\n",
              "    textMessageFrameShown = showingNormalScreen && rivui::chatOpen();\n")
    return s


def patch_canned(n, s):
    # BaseUI's composer must not react to typing: this UI has its own chat input
    s = patch(n, s, "int CannedMessageModule::handleInputEvent(const InputEvent *event)\n{\n", "    return 0;\n")
    # ...and it must not switch the keyboard between typing and arrow mode behind this UI's back (e.g. after a send)
    mode = "    runState = newState;\n    if (inputBroker) {\n"
    if s.count(mode) != 1:
        raise SystemExit("RiV_custom_ui: keyboard mode block not found in " + n)
    return s.replace(mode, "    runState = newState;\n#ifdef RIV_CUSTOM_UI\n    if (false) {\n#else\n    if (inputBroker) {\n#endif\n")


def patch_uirenderer(n, s):
    return patch(n, s, "void UIRenderer::drawNavigationBar(OLEDDisplay *display, OLEDDisplayUiState *state)\n{\n",
                 "    return; // the RiV UI draws its own tab bar\n")


def redirect(rel, fn):
    def middleware(e, node):
        src = node.srcnode().get_abspath()
        with open(src, "r", encoding="utf-8", newline="") as f:
            text = f.read().replace("\r\n", "\n")
        text = fn(rel, text)
        dst = os.path.join(OUT, os.path.basename(src))
        os.makedirs(OUT, exist_ok=True)
        old = None
        if os.path.exists(dst):
            with open(dst, "r", encoding="utf-8", newline="") as f:
                old = f.read()
        if old != text:
            with open(dst, "w", encoding="utf-8", newline="") as f:
                f.write(text)
        print("RiV_custom_ui: building patched copy of " + rel)
        # quoted includes in the original resolve next to the original file
        return e.Object(os.path.splitext(dst)[0] + ".riv.o", e.File(dst),
                        CPPPATH=[os.path.dirname(src)] + e["CPPPATH"])

    env.AddBuildMiddleware(middleware, "*" + rel)


redirect("graphics/Screen.cpp", patch_screen)
redirect("modules/CannedMessageModule.cpp", patch_canned)
redirect("graphics/draw/UIRenderer.cpp", patch_uirenderer)
