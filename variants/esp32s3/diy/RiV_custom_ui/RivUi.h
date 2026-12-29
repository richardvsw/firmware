// RiV custom UI: BaseUI with Meshtastic UI looks and behaviour.
// These are the only entry points BaseUI uses. patch_baseui.py adds the calls to build-time copies of BaseUI files.
#pragma once

#include "input/InputBroker.h"
#include <OLEDDisplay.h>
#include <OLEDDisplayUi.h>

namespace rivui
{
// The single frame that draws every RiV screen
void drawFrame(OLEDDisplay *display, OLEDDisplayUiState *state, int16_t x, int16_t y);
// True when the event was used by this UI
bool handleInput(const InputEvent *event);
// True while a chat is on screen (new-message popups are not needed then)
bool chatOpen();
} // namespace rivui
