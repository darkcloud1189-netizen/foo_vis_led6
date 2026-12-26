// Columns UI (ui_extension): compilato solo con LED6_COLUMNS_UI=ON.
#include "view.h"
#include <columns_ui-sdk/ui_extension.h>
namespace led6 {
namespace {
// {B7D4F1A2-6C38-4B95-8E17-2A0D9C5F3E86}
constexpr GUID guid_panel = {0xb7d4f1a2,0x6c38,0x4b95,{0x8e,0x17,0x2a,0x0d,0x9c,0x5f,0x3e,0x86}};

class Panel : public uie::container_uie_window_v3 {
public:
    const GUID& get_extension_guid() const override { return guid_panel; }
    void get_name(pfc::string_base& out) const override { out = "Spettro LED 6 canali"; }
    void get_category(pfc::string_base& out) const override { out = "Visualisations"; }
    unsigned get_type() const override { return uie::type_panel; }
    bool get_is_single_instance() const override { return false; }
    uie::container_window_v3_config get_window_config() override {
        uie::container_window_v3_config c{L"foo_vis_led6_cui"};
        c.use_transparent_background = false;
        return c;
    }
    LRESULT on_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) override {
        LRESULT r;
        return view_.handle(wnd, msg, wp, lp, r) ? r : DefWindowProcW(wnd, msg, wp, lp);
    }
private:
    SpectrumView view_;
};
uie::window_factory<Panel> g_panel_factory;
}
}
