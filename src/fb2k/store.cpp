#include "sdk.h"
#include "store.h"
namespace led6 {
namespace {
// {9C1B6E54-3A0F-4E57-9D0C-6B8A2F4E1D71}
constexpr GUID guid_cfg = {0x9c1b6e54,0x3a0f,0x4e57,{0x9d,0x0c,0x6b,0x8a,0x2f,0x4e,0x1d,0x71}};
cfg_var_modern::cfg_blob g_blob(guid_cfg);   // SDK 2.0+: persistenza gestita da foobar2000
Settings g_settings; bool g_loaded = false; unsigned g_rev = 1;
}
const Settings& currentSettings() {
    if (!g_loaded) {
        const auto m = g_blob.get();
        if (!m.is_valid() || !Settings::deserialize(m->data(), m->size(), g_settings)) g_settings = Settings::defaults();
        g_loaded = true;
    }
    return g_settings;
}
void commitSettings(const Settings& s) {
    g_settings = s; g_loaded = true; ++g_rev;
    const auto bytes = g_settings.serialize();
    g_blob.set(bytes.data(), bytes.size());
}
unsigned settingsRevision() { return g_rev; }
}
