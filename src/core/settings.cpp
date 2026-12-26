#include "settings.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace led6 {
Settings Settings::defaults() {
    Settings s;
    auto mk = [](const char* n, bool g, std::initializer_list<uint32_t> col) {
        const float db[6] = {-60, -24, -12, -6, -3, 0};
        Preset p{n, g, {}}; int i = 0;
        for (uint32_t c : col) p.stops.push_back({db[i++], c});
        return p;
    };
    s.presets = {
        mk("Classico", false, {0x00803CFF,0x00C853FF,0xAEEA00FF,0xFFD600FF,0xFF6D00FF,0xFF1744FF}),
        mk("Ghiaccio", true,  {0x0D47A1FF,0x0288D1FF,0x00E5FFFF,0xB2FFFFFF,0xFFFFFFFF,0xFF4081FF}),
        mk("Ambra",    true,  {0x5D2E00FF,0xA65300FF,0xFF8F00FF,0xFFC107FF,0xFFE57FFF,0xFF3D00FF}),
    };
    return s;
}
int Settings::presetFor(int channel, float fc) const {
    int result = globalPreset;
    for (const auto& o : overrides)          // vince l'ultimo inserito
        if ((o.channelMask >> channel & 1) && fc >= o.fLo && fc < o.fHi) result = o.preset;
    return result >= 0 && result < int(presets.size()) ? result : 0;
}
void ColorLut::build(const Preset& p) {
    for (int i = 0; i < kSize; ++i) {
        const float db = kMin + i * kStep;
        uint32_t col = 0x808080FF;
        if (!p.stops.empty()) {
            size_t k = 0;
            while (k + 1 < p.stops.size() && p.stops[k + 1].db <= db) ++k;
            col = p.stops[k].rgba;
            if (p.gradient && k + 1 < p.stops.size() && db > p.stops[k].db) {
                const float t = (db - p.stops[k].db) / (p.stops[k + 1].db - p.stops[k].db);
                uint32_t mix = 0;
                for (int sh = 0; sh < 32; sh += 8) {
                    const float a = float(col >> sh & 255), b = float(p.stops[k + 1].rgba >> sh & 255);
                    mix |= uint32_t(a + (b - a) * t + 0.5f) << sh;
                }
                col = mix;
            }
        }
        c[i] = col;
    }
}
std::string formatPreset(const Preset& p) {
    std::string s = p.name + (p.gradient ? ";grad" : ";step");
    char buf[48];
    for (const auto& st : p.stops) {
        std::snprintf(buf, sizeof buf, ";%g:#%08X", st.db, unsigned(st.rgba));
        s += buf;
    }
    return s;
}
bool parsePreset(const std::string& text, Preset& out) {
    Preset p; size_t pos = 0; int field = 0;
    while (pos <= text.size()) {
        size_t end = text.find(';', pos); if (end == std::string::npos) end = text.size();
        std::string f = text.substr(pos, end - pos);
        while (!f.empty() && (f.back() == '\r' || f.back() == '\n' || f.back() == ' ')) f.pop_back();
        if (field == 0) p.name = f;
        else if (field == 1) { if (f != "grad" && f != "step") return false; p.gradient = f == "grad"; }
        else if (!f.empty()) {
            char* e = nullptr; const float db = std::strtof(f.c_str(), &e);
            if (e == f.c_str() || !std::isfinite(db) || std::strncmp(e, ":#", 2)) return false;
            char* e2 = nullptr; const unsigned long v = std::strtoul(e + 2, &e2, 16);
            if (e2 - (e + 2) != 8 || *e2) return false;
            p.stops.push_back({db, uint32_t(v)});
        }
        pos = end + 1; ++field;
    }
    if (p.name.empty() || p.stops.empty() || p.stops.size() > 16) return false;
    std::sort(p.stops.begin(), p.stops.end(), [](const Stop& a, const Stop& b) { return a.db < b.db; });
    out = std::move(p); return true;
}

// Serializzazione binaria versionata, con controlli sui limiti.
namespace {
constexpr uint32_t kMagic = 0x3644454C, kVersion = 4;
struct Writer {
    std::vector<uint8_t> b;
    template<class T> void put(const T& v) { auto p = reinterpret_cast<const uint8_t*>(&v); b.insert(b.end(), p, p + sizeof v); }
    void str(const std::string& s) { put(uint32_t(s.size())); b.insert(b.end(), s.begin(), s.end()); }
};
struct Reader {
    const uint8_t* p; size_t left; bool ok = true;
    template<class T> T get() { T v{}; if (left < sizeof v) { ok = false; return v; } std::memcpy(&v, p, sizeof v); p += sizeof v; left -= sizeof v; return v; }
    std::string str() { const auto n = get<uint32_t>(); if (!ok || n > left || n > 4096) { ok = false; return {}; } std::string s(reinterpret_cast<const char*>(p), n); p += n; left -= n; return s; }
};
// Un unico elenco di campi per lettura e scrittura.
template<class S, class F> void fields(S& s, F&& f) {
    auto& d = s.dsp;
    f(d.fMin); f(d.fMax); f(d.octaveFraction); f(d.customBands); f(d.window); f(d.kWeighting);
    f(d.attackMs); f(d.releaseDbPerS); f(d.peakHoldMs); f(d.peakDecayDbPerS);
    f(d.clipDb); f(d.clipHoldMs); f(d.calibrationDb);
    f(s.view); f(s.ledMinDb); f(s.ledMaxDb); f(s.ledCount); f(s.globalPreset);
}
}
std::vector<uint8_t> Settings::serialize() const {
    Writer w; w.put(kMagic); w.put(kVersion);
    fields(*this, [&](const auto& v) { w.put(v); });
    w.put(uint32_t(presets.size()));
    for (const auto& p : presets) w.str(formatPreset(p));
    w.put(uint32_t(overrides.size()));
    for (const auto& o : overrides) w.put(o);
    w.put(visible);
    w.put(meters);
    return w.b;
}
bool Settings::deserialize(const void* data, size_t size, Settings& out) {
    Reader r{static_cast<const uint8_t*>(data), size};
    if (!data || r.get<uint32_t>() != kMagic) return false;
    const auto version = r.get<uint32_t>();
    if (version < 2 || version > kVersion) return false;
    Settings s;
    fields(s, [&](auto& v) { v = r.get<std::remove_reference_t<decltype(v)>>(); });
    const auto np = r.get<uint32_t>(); if (!r.ok || np == 0 || np > 64) return false;
    for (uint32_t i = 0; i < np; ++i) { Preset p; if (!parsePreset(r.str(), p)) return false; s.presets.push_back(std::move(p)); }
    const auto no = r.get<uint32_t>(); if (!r.ok || no > 4096) return false;
    for (uint32_t i = 0; i < no; ++i) s.overrides.push_back(r.get<Override>());
    if (version >= 3) s.visible = r.get<uint32_t>() & 127;
    if (version >= 4) s.meters = r.get<MeterMode>();
    if (!r.ok) return false;
    if (s.meters > MeterMode::ChannelsAndTotal) s.meters = MeterMode::Channels;
    if (!s.visible) s.visible = 63;
    s.ledCount = std::clamp(s.ledCount, 8, 96);
    if (!(s.ledMaxDb > s.ledMinDb)) { s.ledMinDb = -50; s.ledMaxDb = 6; }
    out = std::move(s); return true;
}
}
