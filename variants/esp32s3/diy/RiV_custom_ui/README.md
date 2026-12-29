# RiV_custom_ui

BaseUI with Meshtastic UI (MUI) looks and behaviour. All the screen code for this custom UI lives here.
It is shared code, like `RiV_mui_extras` is for MUI. Board settings stay in each board's own variant folder.

First board: `../RiV_cardputer-adv` (240x135, keyboard).

## Rules

- A board opts in from its own `platformio.ini`. Boards that do not opt in must build exactly as before.
- Layout code is guarded per board or screen size. The first layout is 240x135 only, guarded by `RIV_ADV`.
- Behaviour (Esc goes back, lists stop at the ends, the highlight stays visible) can be shared between boards.
- Mockup first: layout changes need approval before they are built.
- BaseUI is changed only through small connection points; keep the rest in this folder.

Approved layout (2026-11-29): Home, Nodes, Chats, chat, Map, Settings. Tabs are on keys 3-7 (changed from 4-8 so
they match the ADV's physical keys below the screen).

## Files

- `RivUi.cpp` / `RivUi.h`: all screens and key handling.
- `gen_emoji.py` / `RivEmojiData.inc`: extra popular emoji (Noto Emoji artwork, SIL OFL 1.1) added to BaseUI's set.
- `patch_baseui.py`: the connection points. It patches copies of `Screen.cpp`, `CannedMessageModule.cpp` and
  `UIRenderer.cpp` in the build folder; `src/` is not changed. The build stops if an upstream change moves an anchor.

## Keys

- Main screens: 3-7 pick a tab; left/right arrows also change tab (on the map they pan); up/down move; Enter opens;
  Esc or Del goes back; Esc on Home turns the screen off; the side button moves to the next tab.
- Chat: type, Enter sends, Del erases, Esc (the `` ` `` key) goes back, Fn + up/down scrolls messages.
- Map and radar: `+`/`=` and `-` zoom; Enter re-centres the map.

The map has node positions only, no roads or tiles.
