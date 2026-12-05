#include "harness.h"
#include <atk/atk.h>
using namespace uitest;
namespace {
AtkObject *content(ui::Window *w) {
    auto *root=atk_get_root();
    for (int i=0;i<atk_object_get_n_accessible_children(root);++i) {
        auto *frame=atk_object_ref_accessible_child(root,i);
        int x,y,width,height; atk_component_get_extents(ATK_COMPONENT(frame),&x,&y,&width,&height,ATK_XY_WINDOW);
        auto *c=atk_object_ref_accessible_child(frame,0);
        // Each case owns just one window.
        g_object_unref(frame);
        if (width==int(w->size().w) && height==int(w->size().h)) return c;
        g_object_unref(c);
    }
    return nullptr;
}
}
TEST("accessibility: native roles, geometry, actions and destroyed nodes") {
    Win w(400,300);
    auto *b=w.root().add<ui::Button>("Local fixture");
    b->style().size(120,40); b->style().alignSelf(ui::Align::Start);
    int clicks=0; b->onClick=[&] { ++clicks; };
    w.frame();
    auto *c=content(w.w.get()); REQUIRE(c);
    auto *a=atk_object_ref_accessible_child(c,0); REQUIRE(a);
    CHECK(atk_object_get_role(a)==ATK_ROLE_PUSH_BUTTON);
    CHECK(std::string(atk_object_get_name(a))=="Local fixture");
    int x,y,width,height; atk_component_get_extents(ATK_COMPONENT(a),&x,&y,&width,&height,ATK_XY_WINDOW);
    CHECK(width==120); CHECK(height==40);
    CHECK(atk_action_get_n_actions(ATK_ACTION(a))==1);
    CHECK(atk_action_do_action(ATK_ACTION(a),0)); w.frame(); CHECK(clicks==1);
    b->setEnabled(false); CHECK(!atk_action_do_action(ATK_ACTION(a),0));
    b->setEnabled(true); CHECK(atk_component_grab_focus(ATK_COMPONENT(a)));
    auto *states=atk_object_ref_state_set(a); CHECK(atk_state_set_contains_state(states,ATK_STATE_FOCUSED)); g_object_unref(states);
    auto removed=w.root().remove(b); removed.reset();
    states=atk_object_ref_state_set(a); CHECK(atk_state_set_contains_state(states,ATK_STATE_DEFUNCT)); g_object_unref(states);
    CHECK(atk_action_get_n_actions(ATK_ACTION(a))==0);
    CHECK(atk_object_get_n_accessible_children(c)==0);
    auto *replacement=w.root().add<ui::Button>("Replacement"); (void)replacement; w.frame();
    auto *fresh=atk_object_ref_accessible_child(c,0); CHECK(fresh!=a);
    CHECK(std::string(atk_object_get_name(fresh))=="Replacement");
    g_object_unref(fresh); g_object_unref(a); g_object_unref(c);
}
TEST("accessibility: scroll containers retain scrolling when their semantic role is list") {
    Win w(400,300);
    auto *s=w.root().add<ui::ScrollView>(); s->setRole(ui::Role::List);
    for(int i=0;i<40;++i) s->content()->add<ui::Button>("Row")->style().size(200,40);
    w.frame();
    auto *c=content(w.w.get()); REQUIRE(c);
    auto *a=atk_object_ref_accessible_child(c,0); REQUIRE(a);
    CHECK(atk_object_get_role(a)==ATK_ROLE_SCROLL_PANE);
    CHECK(atk_action_get_n_actions(ATK_ACTION(a))==2);
    auto *bar=atk_object_ref_accessible_child(a,atk_object_get_n_accessible_children(a)-1); REQUIRE(bar);
    CHECK(atk_object_get_role(bar)==ATK_ROLE_SCROLL_BAR);
    auto *vertical=atk_object_ref_state_set(bar); CHECK(atk_state_set_contains_state(vertical,ATK_STATE_VERTICAL)); g_object_unref(vertical);
    g_object_unref(bar);
    CHECK(atk_action_do_action(ATK_ACTION(a),1)); w.frame(); CHECK(s->scrollOffset()>0);
    s->setVisible(false);
    auto *states=atk_object_ref_state_set(a); CHECK(!atk_state_set_contains_state(states,ATK_STATE_SHOWING)); g_object_unref(states);
    CHECK(!atk_action_do_action(ATK_ACTION(a),1));
    g_object_unref(a); g_object_unref(c);
}
TEST("accessibility: hidden native windows and modal popups hide covered controls") {
    Win w(400,300);
    w.root().add<ui::Button>("Covered"); w.frame();
    auto *c=content(w.w.get()); REQUIRE(c);
    auto *a=atk_object_ref_accessible_child(c,0); REQUIRE(a);
    auto shows=[&] { auto *s=atk_object_ref_state_set(a);bool result=atk_state_set_contains_state(s,ATK_STATE_SHOWING);g_object_unref(s);return result; };
    CHECK(shows()); w.native().hide(); CHECK(!shows()); w.native().show(); w.frame(); CHECK(shows());
    auto popup=std::make_unique<ui::Popup>();popup->style().size(160,100);
    auto *p=w.w->showPopup(std::move(popup));w.frame(); CHECK(!shows());
    CHECK(!atk_action_do_action(ATK_ACTION(a),0));
    w.w->closePopup(p);w.frame();CHECK(shows());
    g_object_unref(a);g_object_unref(c);
}
