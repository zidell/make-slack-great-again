# Linux native UI accessibility

The Qt removal (`1ef72198`) left roles and accessible names in the retained UI but no native accessibility bridge. This was an implementation gap, not a Gikey configuration reset. Rebuilding or restarting either app could not restore the missing information.

`src/ui/accessibility_linux.cpp` connects the shared retained tree to ATK and the standard AT-SPI bridge. The adapter runs on the UI thread; the platform timer dispatches pending GLib work without polling the widget tree. Window, View ownership and focus hooks keep native objects tied to live views. Destroyed objects become defunct even when an assistive client retains a reference. Popups, ancestor clipping and native mapping state determine visibility.

The bridge exports control roles, names, actions, focus and window-relative coordinates. Wayland cannot supply a global origin, so SCREEN coordinates use the ATK unavailable-origin sentinel; consumers must combine WINDOW coordinates with compositor geometry. ScrollArea exports its actual vertical scrollbar hit zone and VERTICAL state, in addition to scroll actions. Action names alone are insufficient evidence of vertical scrolling in Chromium-like accessibility trees.

Build dependencies on Linux: `atk`, `atk-bridge-2.0` and their transitive GLib dependencies. `scripts/configure-linux.sh` installs the Debian/Ubuntu development packages. CMake requires the bridge rather than silently building a local app without it. The adapter is Linux-only; UIA and NSAccessibility adapters are still unimplemented.

## Validation: 2026-12-05, KDE Wayland

- Built the normal local executable at `build/msga`; the desktop entry still targets this path.
- Quit the previous process through its exported tray Quit action, then launched the replacement in an independent user systemd unit. Confirmed the process survives the launch command.
- All 19 UI ctest groups pass. The new accessibility group covers roles, geometry, focus, disabled actions, removed/recreated views, scrolling, vertical scrollbar state, native hiding and modal occlusion. Tests use the headless UI and fake controls.
- Through Gikey's real worker, three read-only collections of the live msga window each produced 51 candidates including a scroll region in 766–810 ms, with all coordinates inside the native client rectangle. Page-priority collection and subsequent click/scroll target validation also passed. No synthetic keys or clicks were sent to the personal Slack account.
- The broader suite was not fully green: `text_emoji_color` and `text_emoji_paint` failed color-font assertions; `i18n_up_to_date` differed in raw-deflate output bytes. The generated translation payload decompresses to identical content; no translation strings were changed for this work. The full run ended before its last test completed. The focused UI suite above completed normally.
