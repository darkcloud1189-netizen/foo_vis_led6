// Default UI: implementazione diretta di ui_element / ui_element_instance (senza ATL/WTL).
#include "view.h"
namespace led6 {
namespace {
// {5E2A7C19-84B3-4F0A-A6D2-13C9E07B5A42}
constexpr GUID guid_element = {0x5e2a7c19,0x84b3,0x4f0a,{0xa6,0xd2,0x13,0xc9,0xe0,0x7b,0x5a,0x42}};
constexpr wchar_t kClass[] = L"foo_vis_led6_dui";

class Instance : public ui_element_instance {
public:
    explicit Instance(ui_element_instance_callback_ptr cb) : callback_(cb) {}
    void create(HWND parent) {
        WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = core_api::get_my_instance();
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = kClass;
        RegisterClassW(&wc);                  // le chiamate successive falliscono senza effetti
        CreateWindowExW(0, kClass, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, parent, nullptr, wc.hInstance, this);
    }
    fb2k::hwnd_t get_wnd() override { return wnd_; }
    void set_configuration(ui_element_config::ptr) override {}  // la config è globale (cfg_blob)
    ui_element_config::ptr get_configuration() override { return ui_element_config::g_create_empty(guid_element); }
    GUID get_guid() override { return guid_element; }
    GUID get_subclass() override { return ui_element_subclass_playback_visualisation; }
private:
    static LRESULT CALLBACK proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<Instance*>(GetWindowLongPtrW(wnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<Instance*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(wnd, GWLP_USERDATA, LONG_PTR(self));
            self->wnd_ = wnd; self->keepAlive_ = self;  // vivo finché esiste la finestra
        }
        if (self) {
            if (msg == WM_NCDESTROY) {
                SetWindowLongPtrW(wnd, GWLP_USERDATA, 0); self->wnd_ = nullptr;
                service_ptr_t<ui_element_instance> last = self->keepAlive_; self->keepAlive_.release();
            } else if (!(msg == WM_CONTEXTMENU && self->callback_->is_edit_mode_enabled())) {
                LRESULT r;
                if (self->view_.handle(wnd, msg, wp, lp, r)) return r;
            }
        }
        return DefWindowProcW(wnd, msg, wp, lp);
    }
    HWND wnd_ = nullptr;
    ui_element_instance_callback_ptr callback_;
    service_ptr_t<ui_element_instance> keepAlive_;
    SpectrumView view_;
};

class Element : public ui_element {
public:
    GUID get_guid() override { return guid_element; }
    GUID get_subclass() override { return ui_element_subclass_playback_visualisation; }
    void get_name(pfc::string_base& out) override { out = "Spettro LED 6 canali"; }
    ui_element_instance_ptr instantiate(fb2k::hwnd_t parent, ui_element_config::ptr, ui_element_instance_callback_ptr cb) override {
        service_ptr_t<Instance> p = new service_impl_t<Instance>(cb);
        p->create(parent);
        return p;
    }
    ui_element_config::ptr get_default_configuration() override { return ui_element_config::g_create_empty(guid_element); }
    ui_element_children_enumerator_ptr enumerate_children(ui_element_config::ptr) override { return nullptr; }
};
service_factory_single_t<Element> g_element_factory;
}
}
