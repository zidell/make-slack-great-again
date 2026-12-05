// The retained UI's native accessibility adapter. Hooks live at ownership
// boundaries so recycling rows and rebuilding screens cannot leave stale nodes.
#pragma once
namespace ui { class View; class Window; }
namespace ui::accessibility {
#ifdef __linux__
void start();
void stop();
void addWindow(Window *, const char *title);
void removeWindow(Window *);
void changed(View *parent, View *child, int index, bool added);
void destroyed(View *);
void focusChanged(View *old, View *current);
#else
inline void start() {}
inline void stop() {}
inline void addWindow(Window *, const char *) {}
inline void removeWindow(Window *) {}
inline void changed(View *, View *, int, bool) {}
inline void destroyed(View *) {}
inline void focusChanged(View *, View *) {}
#endif
}
