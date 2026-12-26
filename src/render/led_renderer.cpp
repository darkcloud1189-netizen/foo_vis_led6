#include "led_renderer.h"
#include <commdlg.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace led6 {
namespace {
constexpr float kTop = 16.f, kFooter = 40.f, kGap = 4.f, kAxisW = 28.f;
constexpr uint32_t kBg = 0x0B0D10FF, kText = 0x9AA4AFFF;
constexpr uint32_t kChColor[kChannels] = {0xFF5252FF,0x448AFFFF,0xFFFFFFFF,0xFFAB40FF,0x69F0AEFF,0xE040FBFF};
}
namespace {
UINT_PTR CALLBACK colorHook(HWND h, UINT msg, WPARAM, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        const auto* cc = reinterpret_cast<const CHOOSECOLORW*>(lp);
        SetWindowTextW(h, reinterpret_cast<const wchar_t*>(cc->lCustData));
    }
    return 0;
}
}
bool pickColor(HWND owner, const wchar_t* title, uint32_t& rgba) {
    static COLORREF custom[16]{};
    CHOOSECOLORW cc{}; cc.lStructSize = sizeof cc; cc.hwndOwner = owner;
    cc.rgbResult = RGB(rgba >> 24, (rgba >> 16) & 255, (rgba >> 8) & 255);
    cc.lpCustColors = custom; cc.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ENABLEHOOK;
    cc.lpfnHook = colorHook; cc.lCustData = reinterpret_cast<LPARAM>(title);
    if (!ChooseColorW(&cc)) return false;
    rgba = uint32_t(GetRValue(cc.rgbResult)) << 24 | uint32_t(GetGValue(cc.rgbResult)) << 16 |
           uint32_t(GetBValue(cc.rgbResult)) << 8 | 255u;
    return true;
}
void LedRenderer::setSettings(const Settings& s) {
    s_ = s; luts_.resize(s_.presets.size());
    for (size_t i = 0; i < luts_.size(); ++i) luts_[i].build(s_.presets[i]);
    bands_ = 0; full_ = true;               // forza il nuovo layout
}
bool LedRenderer::ensureDevice(HWND wnd) {
    if (!factory_ && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()))) return false;
    if (!dwrite_ && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) return false;
    if (!format_) {
        if (FAILED(dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.f, L"it-IT", format_.GetAddressOf()))) return false;
        format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    auto make = [&](Microsoft::WRL::ComPtr<IDWriteTextFormat>& f, DWRITE_TEXT_ALIGNMENT align) {
        if (f) return true;
        if (FAILED(dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.f, L"it-IT", f.GetAddressOf()))) return false;
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetTextAlignment(align);
        return true;
    };
    if (!make(right_, DWRITE_TEXT_ALIGNMENT_TRAILING) || !make(center_, DWRITE_TEXT_ALIGNMENT_CENTER)) return false;
    if (!rt_) {
        RECT rc; GetClientRect(wnd, &rc);
        auto props = D2D1::RenderTargetProperties(); props.dpiX = props.dpiY = 96.f; // 1 unità = 1 pixel
        const auto hw = D2D1::HwndRenderTargetProperties(wnd, D2D1::SizeU(rc.right, rc.bottom),
            D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS);
        if (FAILED(factory_->CreateHwndRenderTarget(props, hw, rt_.GetAddressOf()))) return false;
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        if (FAILED(rt_->CreateSolidColorBrush(D2D1::ColorF(0), brush_.GetAddressOf()))) { discard(); return false; }
        full_ = true;
    }
    return true;
}
void LedRenderer::discard() { brush_.Reset(); rt_.Reset(); full_ = true; }
void LedRenderer::resize(UINT w, UINT h) {
    if (rt_ && FAILED(rt_->Resize(D2D1::SizeU(w, h)))) discard();
    full_ = true;
}
void LedRenderer::layout(const Frame& f) {
    const auto size = rt_->GetSize();
    panels_.clear();
    bands_ = f.bandCount; mask_ = f.activeMask; sr_ = f.sampleRate; fLo0_ = f.fLo[0];
    const float n7 = float(meterIds().size());       // larghezza in base al numero di V-meter
    const float wanted = n7 == 1 ? kAxisW + 56.f : std::clamp(size.width * 0.14f, 180.f, 280.f) * std::max(1.f, n7 / 6.f);
    const float strip = std::floor(std::min(wanted, size.width * 0.4f));
    const float areaW = size.width - strip - kGap;
    footerTop_ = std::max(kTop + 20, size.height - kFooter);
    meterArea_ = D2D1::RectF(std::floor(size.width - strip + kAxisW), kTop, size.width, footerTop_);
    std::vector<int> shown;
    if (s_.view == ViewMode::Overlay) {
        if (s_.visible & 63) shown.push_back(-1);
        if (s_.visible >> kChannels & 1) shown.push_back(kChannels);
    } else {
        for (int c = 0; c <= kChannels; ++c) if (s_.visible >> c & 1) shown.push_back(c);
    }
    const int n = int(shown.size());
    const int cols = s_.view == ViewMode::Grid && n > 1 ? 2 : 1;
    const int rows = (n + cols - 1) / cols;
    const float w = std::floor(areaW / cols), h = std::floor(footerTop_ / rows);
    for (int i = 0; i < n; ++i) {
        const float x = float(i % cols) * w, y = float(i / cols) * h;
        panels_.push_back({D2D1::RectF(x + kAxisW, y + kTop, x + w - kGap, y + h - 2), shown[i]});
    }
    grid_ = pickMarks(panels_[0].r, {0,-50,6,-20,-10,-30,-40,-6,3,-3,-15,-25,-35,-45}, 10.f);
    meterGrid_ = pickMarks(meterArea_, {0,-3,-5,-50,6,-10,-20,-30,-40,3,-15,-25,-35,-45}, 8.f);
    std::fill_n(meterKey_, kChannels + 1, 0xFFFFFFFFu); std::fill_n(meterText_, kChannels + 1, 1000000);
    cache_.assign(panels_.size() * size_t(bands_) * (kChannels + 1), 0xFFFFFFFFu);
    presetOf_.resize(size_t(kChannels + 1) * bands_);
    for (int c = 0; c <= kChannels; ++c)
        for (int b = 0; b < bands_; ++b)
            presetOf_[size_t(c) * bands_ + b] = uint8_t(s_.presetFor(c, std::sqrt(f.fLo[b] * f.fHi[b])));
}
D2D1_RECT_F LedRenderer::columnRect(const Panel& p, int band) const {
    const float w = (p.r.right - p.r.left) / float(bands_);
    return D2D1::RectF(std::floor(p.r.left + band * w), p.r.top,
                       std::floor(p.r.left + (band + 1) * w), p.r.bottom);
}
float LedRenderer::dbToY(const D2D1_RECT_F& r, float db) const {
    return std::floor(r.bottom - (db - s_.ledMinDb) / (s_.ledMaxDb - s_.ledMinDb) * (r.bottom - r.top));
}
D2D1_RECT_F LedRenderer::ledRect(const D2D1_RECT_F& r, int i) const {
    const float segH = (r.bottom - r.top) / float(s_.ledCount);
    const float y1 = std::floor(r.bottom - i * segH), y0 = std::floor(r.bottom - (i + 1) * segH);
    return D2D1::RectF(r.left, y0 + (segH > 2.5f ? 1.f : 0.f), r.right, y1);
}
std::vector<float> LedRenderer::pickMarks(const D2D1_RECT_F& r, std::initializer_list<float> byPriority, float gap) const {
    std::vector<float> out;               // in ordine di importanza, senza sovrapposizioni
    for (float db : byPriority) {
        if (db < s_.ledMinDb || db > s_.ledMaxDb) continue;
        bool free = true;
        for (float g : out) free &= std::fabs(dbToY(r, g) - dbToY(r, db)) >= gap;
        if (free) out.push_back(db);
    }
    return out;
}
void LedRenderer::drawGrid(const D2D1_RECT_F& r, const std::vector<float>& marks) {
    for (float db : marks) {
        const float y = std::min(dbToY(r, db), r.bottom - 1);
        fill(D2D1::RectF(r.left, y, r.right, y + 1), db == 0 ? 0xFFFFFF80 : 0xFFFFFF38);
    }
}
void LedRenderer::fill(const D2D1_RECT_F& r, uint32_t c, float alpha) {
    brush_->SetColor(D2D1::ColorF((c >> 24) / 255.f, (c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f,
                                  (c & 255) / 255.f * alpha));
    rt_->FillRectangle(r, brush_.Get());
}
void LedRenderer::text(const wchar_t* s, const D2D1_RECT_F& r, uint32_t c) {
    brush_->SetColor(D2D1::ColorF(c >> 8));
    rt_->DrawText(s, UINT32(wcslen(s)), format_.Get(), r, brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
int LedRenderer::segments(float db) const {
    const float t = (db - s_.ledMinDb) / (s_.ledMaxDb - s_.ledMinDb);
    return std::clamp(int(std::floor(t * s_.ledCount + 1e-3f)), 0, s_.ledCount);
}
void LedRenderer::bandData(const Frame& f, int ch, int band, bool& on, float& level, float& peak) const {
    on = false; level = peak = kFloorDb;
    for (int c = 0; c < kChannels; ++c) {
        if ((ch < kChannels && c != ch) || !(f.activeMask >> c & 1)) continue;
        on = true; level = std::max(level, f.level[c][band]); peak = std::max(peak, f.peak[c][band]);
    }
}
bool LedRenderer::inPanel(const Panel& p, int ch) const {
    if (p.channel >= 0) return ch == p.channel;
    return ch < kChannels && (s_.visible >> ch & 1);
}
uint32_t LedRenderer::columnKey(int ch, int band, const Frame& f) const {
    bool on; float level, peak;
    bandData(f, ch, band, on, level, peak);
    return on ? uint32_t(segments(level)) | uint32_t(segments(peak)) << 16 : 0u;
}
void LedRenderer::drawDbAxis(const D2D1_RECT_F& r, const std::vector<float>& marks) {
    wchar_t buf[16];
    for (float db : marks) {
        const float y = dbToY(r, db);
        swprintf(buf, 16, db > 0 ? L"+%d" : L"%d", int(db));
        brush_->SetColor(D2D1::ColorF(kText >> 8));
        rt_->DrawText(buf, UINT32(wcslen(buf)), right_.Get(),
            D2D1::RectF(r.left - kAxisW, y - 7, r.left - 3, y + 7), brush_.Get());
    }
}
void LedRenderer::drawFreqAxis(const D2D1_RECT_F& plot, const Frame& f) {
    static const float kMain[] = {10,20,50,100,200,500,1000,2000,5000,10000,20000,30000};
    static const float kAll[] = {12.5f,16,25,31.5f,40,63,80,125,160,250,315,400,630,800,1250,1600,2500,3150,
        4000,6300,8000,12500,16000,25000,14,18,22.4f,28,36,45,56,71,90,112,140,180,224,280,355,450,560,710,
        900,1120,1400,1800,2240,2800,3550,4500,5600,7100,9000,11200,14000,18000,22400,28000};
    std::vector<float> used;
    const float y = footerTop_ + 2;
    auto put = [&](float hz) {
        const float t = std::log(hz / f.fLo[0]) / std::log(f.fHi[bands_ - 1] / f.fLo[0]);
        if (t < -0.001f || t > 1.001f) return;
        const float x = std::floor(plot.left + std::clamp(t, 0.f, 1.f) * (plot.right - plot.left));
        const float tx = std::clamp(x, plot.left + 6, plot.right - 6);
        for (float u : used) if (std::fabs(u - tx) < 11.f) return;
        used.push_back(tx);
        fill(D2D1::RectF(x, footerTop_, x + 1, y + 2), kText);
        wchar_t buf[16];
        swprintf(buf, 16, hz >= 1000 ? L"%gk" : L"%g", hz >= 1000 ? hz / 1000 : hz);
        const D2D1_POINT_2F o = D2D1::Point2F(tx, y + 3);     // testo ruotato di 90 gradi
        rt_->SetTransform(D2D1::Matrix3x2F::Rotation(-90.f, o));
        brush_->SetColor(D2D1::ColorF(kText >> 8));
        rt_->DrawText(buf, UINT32(wcslen(buf)), right_.Get(),
            D2D1::RectF(o.x - 34, o.y - 7, o.x, o.y + 7), brush_.Get());
        rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    };
    for (float hz : kMain) put(hz);
    for (float hz : kAll) put(hz);
}
std::vector<int> LedRenderer::meterIds() const {
    std::vector<int> ids;
    if (s_.meters != MeterMode::Total) for (int c = 0; c < kChannels; ++c) ids.push_back(c);
    if (s_.meters != MeterMode::Channels) ids.push_back(kChannels);
    return ids;
}
void LedRenderer::meterData(const Frame& f, int id, bool& on, float& level, float& peak) const {
    on = false; level = peak = kFloorDb;
    for (int c = 0; c < kChannels; ++c) {
        if ((id < kChannels && c != id) || !(f.activeMask >> c & 1)) continue;
        on = true; level = std::max(level, f.meter[c]); peak = std::max(peak, f.meterPeak[c]);
    }
}
void LedRenderer::drawStatic(const Frame& f) {
    rt_->Clear(D2D1::ColorF(kBg >> 8));
    wchar_t buf[64];
    const size_t cols = s_.view == ViewMode::Grid ? 2 : 1;
    for (size_t i = 0; i < panels_.size(); ++i) {
        const Panel& p = panels_[i];
        const int c = p.channel;
        if (c < 0) swprintf(buf, 64, L"Sovrapposti");
        else if (c == kChannels) swprintf(buf, 64, L"TOT (tutti i canali insieme)");
        else swprintf(buf, 64, L"%hs%ls", kChannelNames[c], (f.activeMask >> c & 1) ? L"" : L" (assente)");
        text(buf, D2D1::RectF(p.r.left + 2, p.r.top - kTop, p.r.right - 60, p.r.top), kText);
        drawDbAxis(p.r, grid_);
        if (i + cols >= panels_.size()) drawFreqAxis(p.r, f);   // solo l'ultima riga
    }
}
void LedRenderer::drawMeters(const Frame& f, bool full) {
    const D2D1_RECT_F& a = meterArea_;
    const std::vector<int> ids = meterIds();
    const float slot = std::floor((a.right - a.left) / float(ids.size()));
    const ColorLut& lut = luts_[std::clamp(s_.globalPreset, 0, int(luts_.size()) - 1)];
    const float dbPerSeg = (s_.ledMaxDb - s_.ledMinDb) / s_.ledCount;
    if (full) drawDbAxis(a, meterGrid_);
    for (int m = 0; m < int(ids.size()); ++m) {
        const int c = ids[m];
        const D2D1_RECT_F bar = D2D1::RectF(a.left + m * slot + 3, a.top, a.left + (m + 1) * slot - 3, a.bottom);
        bool on; float level, peak;
        meterData(f, c, on, level, peak);
        const int lit = on ? segments(level) : 0, pk = on ? segments(peak) : 0;
        const uint32_t key = uint32_t(lit) | uint32_t(pk) << 16;
        const int value = !on || peak < -99 ? -100000 : int(std::lround(peak * 10));
        if (full) {
            wchar_t name[16]; swprintf(name, 16, L"%hs", c < kChannels ? kChannelNames[c] : "TOT");
            brush_->SetColor(D2D1::ColorF(kText >> 8));
            rt_->DrawText(name, UINT32(wcslen(name)), center_.Get(),
                D2D1::RectF(bar.left - 3, a.top - kTop, bar.right + 3, a.top), brush_.Get());
        }
        if (full || key != meterKey_[c]) {
            meterKey_[c] = key;
            fill(D2D1::RectF(bar.left - 3, a.top, bar.right + 3, a.bottom), kBg);
            for (int i = 0; i < s_.ledCount; ++i) fill(ledRect(bar, i), 0x1A1F26FF);
            for (int i = 0; i < lit; ++i) fill(ledRect(bar, i), lut.at(s_.ledMinDb + i * dbPerSeg));
            if (pk > 0) fill(ledRect(bar, pk - 1), lut.at(s_.ledMinDb + (pk - 1) * dbPerSeg));
            drawGrid(D2D1::RectF(bar.left - 3, bar.top, bar.right + 3, bar.bottom), meterGrid_);
        }
        if (full || value != meterText_[c]) {
            meterText_[c] = value;
            const D2D1_RECT_F r = D2D1::RectF(bar.left - 3, a.bottom + 3, bar.right + 3, a.bottom + 18);
            fill(r, kBg);
            wchar_t buf[16];
            if (value == -100000) swprintf(buf, 16, L"--");
            else swprintf(buf, 16, L"%.1f", value / 10.0);
            brush_->SetColor(D2D1::ColorF(0xE6EDF3));
            rt_->DrawText(buf, UINT32(wcslen(buf)), center_.Get(), r, brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
    }
    if (full) text(L"dB (picco)", D2D1::RectF(a.left, a.bottom + 20, a.right, a.bottom + 34), kText);
}
void LedRenderer::drawColumn(int pi, int b, const Frame& f) {
    const Panel& p = panels_[pi];
    D2D1_RECT_F col = columnRect(p, b);
    fill(col, kBg);
    const D2D1_RECT_F whole = col;
    if (col.right - col.left > 2) col.right -= 1;
    const bool dead = f.state[b] == BandState::Unavailable;
    auto segRect = [&](int i) { return ledRect(col, i); };
    if (dead) {                              // tratteggio: non disponibile, non "silenzio"
        for (int i = 0; i < s_.ledCount; i += 2) fill(segRect(i), 0x4A2F55FF);
        drawGrid(whole, grid_);
        return;
    }
    for (int i = 0; i < s_.ledCount; ++i) fill(segRect(i), 0x1A1F26FF);
    const float dbPerSeg = (s_.ledMaxDb - s_.ledMinDb) / s_.ledCount;
    for (int c = 0; c <= kChannels; ++c) {
        if (!inPanel(p, c)) continue;
        bool on; float level, peak;
        bandData(f, c, b, on, level, peak);
        if (!on) continue;
        const ColorLut& lut = luts_[presetOf_[size_t(c) * bands_ + b]];
        const int lit = segments(level), pk = segments(peak);
        const float alpha = p.channel < 0 ? 0.45f : 1.f;
        for (int i = 0; i < lit; ++i) fill(segRect(i), lut.at(s_.ledMinDb + i * dbPerSeg), alpha);
        if (pk > 0) fill(segRect(pk - 1), p.channel < 0 ? kChColor[c] : lut.at(s_.ledMinDb + (pk - 1) * dbPerSeg));
    }
    drawGrid(whole, grid_);
    if (f.state[b] == BandState::Partial)    // banda troncata a Nyquist
        fill(D2D1::RectF(col.left, col.top, col.right, col.top + 2), 0xFFB300FF);
}
void LedRenderer::drawClip(int pi, const Frame& f) {
    const Panel& p = panels_[pi];
    const D2D1_RECT_F r = D2D1::RectF(p.r.right - 58, p.r.top - kTop + 1, p.r.right - 2, p.r.top - 2);
    const bool on = p.channel < 0 ? (f.clipMask & s_.visible) != 0
                  : p.channel == kChannels ? f.clipMask != 0 : (f.clipMask >> p.channel & 1) != 0;
    fill(r, on ? 0xD50000FF : kBg);
    if (on) text(L"  CLIP", r, 0xFFFFFFFF);
}
void LedRenderer::render(HWND wnd, const Frame& f) {
    if (f.bandCount <= 0 || luts_.empty() || !ensureDevice(wnd)) return;
    if (f.bandCount != bands_ || f.activeMask != mask_ || f.sampleRate != sr_ || f.fLo[0] != fLo0_) full_ = true;
    const bool full = full_;
    if (full) layout(f);
    bool drawing = false;
    auto begin = [&] { if (!drawing) { rt_->BeginDraw(); drawing = true; } };
    if (full) { begin(); drawStatic(f); }
    for (int p = 0; p < int(panels_.size()); ++p) {
        for (int b = 0; b < bands_; ++b) {
            bool dirty = full;
            for (int c = 0; c <= kChannels; ++c) {
                if (!inPanel(panels_[p], c)) continue;
                const uint32_t key = columnKey(c, b, f);
                uint32_t& old = cache_[(size_t(p) * bands_ + b) * (kChannels + 1) + c];
                if (key != old) { old = key; dirty = true; }
            }
            if (dirty) { begin(); drawColumn(p, b, f); }
        }
        if (full || f.clipMask != clip_) { begin(); drawClip(p, f); }
    }
    bool meters = full;
    for (int c : meterIds()) {
        bool on; float level, peak;
        meterData(f, c, on, level, peak);
        const uint32_t key = on ? uint32_t(segments(level)) | uint32_t(segments(peak)) << 16 : 0;
        const int value = !on || peak < -99 ? -100000 : int(std::lround(peak * 10));
        meters |= key != meterKey_[c] || value != meterText_[c];
    }
    if (meters) { begin(); drawMeters(f, full); }
    clip_ = f.clipMask; full_ = false;
    if (drawing && rt_->EndDraw() == D2DERR_RECREATE_TARGET) discard();
}
bool LedRenderer::hitTest(POINT pt, int& channel, int& band) const {
    for (const auto& p : panels_)
        if (pt.x >= p.r.left && pt.x < p.r.right && pt.y >= p.r.top && pt.y < p.r.bottom && bands_) {
            channel = p.channel;
            band = std::clamp(int((pt.x - p.r.left) / (p.r.right - p.r.left) * bands_), 0, bands_ - 1);
            return true;
        }
    return false;
}
}
