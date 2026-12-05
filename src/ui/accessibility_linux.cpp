// ATK supplies the standard AT-SPI D-Bus adapter; no Gikey-specific protocol.
// Everything runs on the UI thread, including native accessibility requests.
#include "ui/accessibility.h"
#include "ui/scroll.h"
#include "ui/widgets.h"
#include <atk/atk.h>
#include <atk-bridge.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace {
struct MsgaAccessible { AtkObject parent; ui::View *view; ui::Window *window; bool application; bool scrollbar; char *label; };
struct MsgaAccessibleClass { AtkObjectClass parent; };
void componentInit(AtkComponentIface *);
void actionInit(AtkActionIface *);
G_DEFINE_TYPE_WITH_CODE(MsgaAccessible, msga_accessible, ATK_TYPE_OBJECT,
    G_IMPLEMENT_INTERFACE(ATK_TYPE_COMPONENT, componentInit)
    G_IMPLEMENT_INTERFACE(ATK_TYPE_ACTION, actionInit))
std::unordered_map<ui::View *, AtkObject *> views, scrollbars;
std::vector<AtkObject *> windows;
AtkObject *application = nullptr;
plat::TimerId pumpTimer = 0;
bool bridgeStarted = false;
MsgaAccessible *node(gpointer p) { return reinterpret_cast<MsgaAccessible *>(p); }
AtkObject *forView(ui::View *v);
AtkObject *scrollbarFor(ui::View *v);
AtkObject *forWindow(ui::Window *w) {
    for (auto *o : windows) if (node(o)->window == w) return o;
    return nullptr;
}
bool showing(MsgaAccessible *n) {
    if (n->application) return true;
    auto *w = n->view ? n->view->window() : n->window;
    if (!w || !w->native().isVisible() || w->native().isMinimized()) return false;
    if (n->view) {
        for (auto *v = n->view; v; v = v->parent()) if (!v->visible()) return false;
        if (ui::empty(n->view->windowRect())) return false;
        if (auto *modal=w->topPopup([](const ui::Popup &p) { return p.modal(); });
            modal && !n->view->isAncestorOf(modal) && !modal->isAncestorOf(n->view)) return false;
    }
    return true;
}
ui::Window *windowOf(MsgaAccessible *n) { return n->view ? n->view->window() : n->window; }
AtkObject *parentOf(AtkObject *o) {
    auto *n = node(o);
    if (n->application) return nullptr;
    if (!n->view) return n->window ? application : nullptr;
    if (n->scrollbar) return forView(n->view);
    if (auto *p = n->view->parent()) return forView(p);
    return forWindow(n->view->window());
}
gint childCount(AtkObject *o) {
    auto *n = node(o);
    if (n->application) return int(windows.size());
    if (n->scrollbar) return 0;
    if (n->view) return int(n->view->childCount()) + (n->view->accessibleScrollable() ? 1 : 0);
    return n->window ? 2 : 0;
}
AtkObject *childAt(AtkObject *o, gint i) {
    if (i < 0 || i >= childCount(o)) return nullptr;
    auto *n = node(o);
    auto *c = n->application ? windows[size_t(i)] : n->view ? (size_t(i)==n->view->childCount() ? scrollbarFor(n->view) : forView(n->view->child(size_t(i)))) :
        forView(i == 0 ? &n->window->root() : &n->window->accessibilityOverlay());
    return ATK_OBJECT(g_object_ref(c));
}
gint indexOf(AtkObject *o) {
    auto *p = parentOf(o);
    if (!p) return -1;
    for (int i = 0; i < childCount(p); ++i) {
        auto *c = childAt(p, i); bool same = c == o; g_object_unref(c);
        if (same) return i;
    }
    return -1;
}
const gchar *nameOf(AtkObject *o) {
    auto *n = node(o);
    if (n->scrollbar) return "Vertical scroll bar";
    if (!n->view) return n->label ? n->label : "";
    auto label = n->view->accessibleName();
    if (label.empty()) label = n->view->tooltip();
    if (!n->label || label != n->label) { g_free(n->label); n->label = g_strdup(label.c_str()); }
    return n->label;
}
AtkRole roleOf(AtkObject *o) {
    auto *n = node(o);
    if (n->application) return ATK_ROLE_APPLICATION;
    if (!n->view) return n->window ? ATK_ROLE_FRAME : ATK_ROLE_UNKNOWN;
    if (n->scrollbar) return ATK_ROLE_SCROLL_BAR;
    // MessageList deliberately reports List, but still inherits ScrollArea.
    if ((n->view && n->view->accessibleScrollable())) return ATK_ROLE_SCROLL_PANE;
    switch (n->view->role()) {
    case ui::Role::Text: return ATK_ROLE_STATIC;
    case ui::Role::Button: return ATK_ROLE_PUSH_BUTTON;
    case ui::Role::CheckBox: return ATK_ROLE_CHECK_BOX;
    case ui::Role::Tab: return ATK_ROLE_PAGE_TAB;
    case ui::Role::Image: return ATK_ROLE_IMAGE;
    case ui::Role::List: return ATK_ROLE_LIST;
    case ui::Role::ListItem: return ATK_ROLE_LIST_ITEM;
    case ui::Role::TextInput: return ATK_ROLE_ENTRY;
    case ui::Role::Menu: return ATK_ROLE_POPUP_MENU;
    case ui::Role::MenuItem: return ATK_ROLE_MENU_ITEM;
    case ui::Role::ScrollArea: return ATK_ROLE_SCROLL_PANE;
    case ui::Role::Separator: return ATK_ROLE_SEPARATOR;
    case ui::Role::Tooltip: return ATK_ROLE_TOOL_TIP;
    default: return ATK_ROLE_PANEL;
    }
}
AtkStateSet *statesOf(AtkObject *o) {
    auto *n = node(o); auto *s = atk_state_set_new();
    if (!n->application && !windowOf(n)) { atk_state_set_add_state(s, ATK_STATE_DEFUNCT); return s; }
    if (showing(n)) { atk_state_set_add_state(s, ATK_STATE_VISIBLE); atk_state_set_add_state(s, ATK_STATE_SHOWING); }
    if (!n->view || n->view->enabled()) { atk_state_set_add_state(s, ATK_STATE_ENABLED); atk_state_set_add_state(s, ATK_STATE_SENSITIVE); }
    if (auto *w = windowOf(n); w && w->isActive()) atk_state_set_add_state(s, ATK_STATE_ACTIVE);
    if (n->scrollbar) atk_state_set_add_state(s, ATK_STATE_VERTICAL);
    if (n->view && !n->scrollbar) {
        if (n->view->focusable()) atk_state_set_add_state(s, ATK_STATE_FOCUSABLE);
        if (n->view->focused()) atk_state_set_add_state(s, ATK_STATE_FOCUSED);
        if (n->view->role() == ui::Role::TextInput && n->view->enabled()) atk_state_set_add_state(s, ATK_STATE_EDITABLE);
    }
    return s;
}
ui::RectF rectangle(MsgaAccessible *n, AtkCoordType type) {
    auto *w = windowOf(n); if (!w || !showing(n)) return {};
    ui::RectF r = n->view ? n->view->windowRect() : ui::RectF{0, 0, w->size().w, w->size().h};
    if (n->scrollbar) {
        auto b=n->view->accessibleScrollbar(); auto p=n->view->mapToWindow({b.x,b.y});
        r=ui::intersect(r,{p.x,p.y,b.w,b.h});
    }
    if (type == ATK_XY_SCREEN) {
        // Wayland forbids global positions. Report an unavailable origin;
        // consumers must request ATK_XY_WINDOW instead of inventing one.
        auto p = w->native().position();
        if (!p) { r.x = r.y = G_MININT; return r; }
        r.x += float(p->x); r.y += float(p->y);
    } else if (type == ATK_XY_PARENT && n->view && n->view->parent()) {
        auto p = n->view->parent()->mapToWindow({0,0}); r.x -= p.x; r.y -= p.y;
    }
    return r;
}
void extents(AtkComponent *c, gint *x, gint *y, gint *w, gint *h, AtkCoordType type) {
    auto r = rectangle(node(c), type);
    *x = int(std::floor(r.x)); *y = int(std::floor(r.y)); *w = int(std::ceil(r.w)); *h = int(std::ceil(r.h));
}
gboolean contains(AtkComponent *c, gint x, gint y, AtkCoordType type) {
    return rectangle(node(c), type).contains({float(x),float(y)});
}
AtkObject *atPoint(AtkComponent *c, gint x, gint y, AtkCoordType type) {
    auto *n = node(c); auto *w = windowOf(n);
    if (!w || !contains(c,x,y,type)) return nullptr;
    if (n->scrollbar) return ATK_OBJECT(g_object_ref(c));
    auto r = rectangle(n,type); auto local = n->view ? n->view->windowRect() : ui::RectF{};
    auto *hit = w->viewAt({float(x)-r.x+local.x,float(y)-r.y+local.y});
    if (!hit || (n->view && !n->view->isAncestorOf(hit))) return nullptr;
    return ATK_OBJECT(g_object_ref(forView(hit)));
}
gboolean grabFocus(AtkComponent *c) {
    auto *n = node(c); if (!n->view || !showing(n) || !n->view->enabled() || !n->view->focusable()) return false;
    n->view->focus(); return true;
}
void componentInit(AtkComponentIface *i) {
    i->get_extents=extents; i->contains=contains; i->ref_accessible_at_point=atPoint; i->grab_focus=grabFocus;
    i->get_layer=[](AtkComponent *) { return ATK_LAYER_WIDGET; };
}
int actionCount(AtkAction *a) {
    auto *v = node(a)->view;
    if (v && v->accessibleScrollable()) return 2;
    return v && v->accessibleClickable() ? 1 : 0;
}
const gchar *actionName(AtkAction *a, gint i) {
    if (i<0 || i>=actionCount(a)) return nullptr;
    return (node(a)->view && node(a)->view->accessibleScrollable()) ? (i==0?"scrollUp":"scrollDown") : "click";
}
gboolean doAction(AtkAction *a, gint i) {
    if (i<0 || i>=actionCount(a) || !showing(node(a)) || !node(a)->view->enabled()) return false;
    // Execute after the native request completes: handlers may destroy nodes.
    auto *object = ATK_OBJECT(g_object_ref(a));
    ui::app()->platform().post([object,i] {
        auto *n = node(object);
        if (n->view && showing(n) && n->view->enabled()) {
            if (n->view->accessibleScrollable()) n->view->accessibleScroll(i==0?-.8f:.8f);
            else if (n->view->accessibleClickable()) n->view->accessibleClick();
        }
        g_object_unref(object);
    });
    return true;
}
void actionInit(AtkActionIface *i) { i->get_n_actions=actionCount; i->get_name=actionName; i->do_action=doAction; }
void msga_accessible_init(MsgaAccessible *) {}
void msga_accessible_class_init(MsgaAccessibleClass *c) {
    auto *a = ATK_OBJECT_CLASS(c);
    a->get_name=nameOf; a->get_role=roleOf; a->get_parent=parentOf; a->get_n_children=childCount;
    a->ref_child=childAt; a->get_index_in_parent=indexOf; a->ref_state_set=statesOf;
    G_OBJECT_CLASS(c)->finalize=[](GObject *o) { g_free(node(o)->label); G_OBJECT_CLASS(msga_accessible_parent_class)->finalize(o); };
}
AtkObject *make() { return ATK_OBJECT(g_object_new(msga_accessible_get_type(),nullptr)); }
AtkObject *scrollbarFor(ui::View *v) {
    auto it=scrollbars.find(v); if(it!=scrollbars.end()) return it->second;
    auto *o=make(); node(o)->view=v; node(o)->scrollbar=true; scrollbars.emplace(v,o); return o;
}
AtkObject *forView(ui::View *v) {
    if (!v) return nullptr;
    auto it=views.find(v); if (it!=views.end()) return it->second;
    auto *o=make(); node(o)->view=v; views.emplace(v,o); return o;
}
}
namespace ui::accessibility {
void start() {
    if (application) return;
    application=make(); node(application)->application=true; node(application)->label=g_strdup("msga");
    auto *util=ATK_UTIL_CLASS(g_type_class_ref(ATK_TYPE_UTIL));
    util->get_root=[] { return application; };
    util->get_toolkit_name=[] { return "msga-ui"; };
    util->get_toolkit_version=[] { return "1"; };
    g_type_class_unref(util);
    if (std::strcmp(app()->platform().backendName(), "headless")==0) return;
    bridgeStarted=atk_bridge_adaptor_init(nullptr,nullptr)==0;
    // Only dispatch pending native requests, never poll the UI tree. The
    // platform event loop stays the sole owner of views and actions.
    pumpTimer=app()->addTimer(10,true,[] { for(int i=0;i<32 && g_main_context_pending(nullptr);++i) g_main_context_iteration(nullptr,false); });
}
void stop() {
    if (pumpTimer) { app()->cancelTimer(pumpTimer); pumpTimer=0; }
    if (bridgeStarted) { atk_bridge_adaptor_cleanup(); bridgeStarted=false; }
    for (auto &[v,o]:views) { node(o)->view=nullptr; g_object_unref(o); }
    views.clear();
    for (auto &[v,o]:scrollbars) { node(o)->view=nullptr; g_object_unref(o); }
    scrollbars.clear();
    if (application) { g_object_unref(application); application=nullptr; }
}
void addWindow(Window *w,const char *title) {
    if (!application) return;
    auto *o=make(); node(o)->window=w; node(o)->label=g_strdup(title); windows.push_back(o);
    g_signal_emit_by_name(application,"children-changed::add",int(windows.size()-1),o,nullptr);
}
void removeWindow(Window *w) {
    auto *o=forWindow(w); if (!o) return;
    int i=int(std::find(windows.begin(),windows.end(),o)-windows.begin());
    windows.erase(windows.begin()+i); node(o)->window=nullptr;
    g_signal_emit_by_name(application,"children-changed::remove",i,o,nullptr);
    atk_object_notify_state_change(o,ATK_STATE_DEFUNCT,true); g_object_unref(o);
}
void changed(View *parent,View *child,int index,bool added) {
    if (!application || !parent->window()) return;
    auto *p=forView(parent); auto *c=forView(child);
    g_signal_emit_by_name(p,added?"children-changed::add":"children-changed::remove",index,c,nullptr);
}
void destroyed(View *v) {
    auto bar=scrollbars.find(v);
    if(bar!=scrollbars.end()) { auto *o=bar->second;scrollbars.erase(bar);node(o)->view=nullptr;atk_object_notify_state_change(o,ATK_STATE_DEFUNCT,true);g_object_unref(o); }
    auto it=views.find(v); if(it==views.end()) return;
    auto *o=it->second; views.erase(it); node(o)->view=nullptr;
    atk_object_notify_state_change(o,ATK_STATE_DEFUNCT,true); g_object_unref(o);
}
void focusChanged(View *old,View *current) {
    if (!application) return;
    if (old) atk_object_notify_state_change(forView(old),ATK_STATE_FOCUSED,false);
    if (current) atk_object_notify_state_change(forView(current),ATK_STATE_FOCUSED,true);
}
}
