#include "led_renderer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace led6 {
namespace {
constexpr float kTop = 16.f, kBottom = 14.f, kGap = 4.f;
constexpr uint32_t kBg = 0x0B0D10FF, kText = 0x9AA4AFFF;
constexpr uint32_t kChColor[kChannels] = {0xFF5252FF,0x448AFFFF,0xFFFFFFFF,0xFFAB40FF,0x69F0AEFF,0xE040FBFF};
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
    if (s_.view == ViewMode::Overlay) panels_.push_back({D2D1::RectF(0, 0, size.width, size.height), -1});
    else {
        const int cols = s_.view == ViewMode::Grid ? 2 : 1, rows = kChannels / cols;
        const float w = std::floor(size.width / cols), h = std::floor(size.height / rows);
        for (int c = 0; c < kChannels; ++c) {
            const float x = float(c % cols) * w, y = float(c / cols) * h;
            panels_.push_back({D2D1::RectF(x, y, x + w - kGap, y + h - kGap), c});
        }
    }
    cache_.assign(panels_.size() * size_t(bands_) * kChannels, 0xFFFFFFFFu);
    presetOf_.resize(size_t(kChannels) * bands_);
    for (int c = 0; c < kChannels; ++c)
        for (int b = 0; b < bands_; ++b)
            presetOf_[size_t(c) * bands_ + b] = uint8_t(s_.presetFor(c, std::sqrt(f.fLo[b] * f.fHi[b])));
}
D2D1_RECT_F LedRenderer::columnRect(const Panel& p, int band) const {
    const float w = (p.r.right - p.r.left) / float(bands_);
    return D2D1::RectF(std::floor(p.r.left + band * w), p.r.top + kTop,
                       std::floor(p.r.left + (band + 1) * w), p.r.bottom - kBottom);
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
uint32_t LedRenderer::columnKey(int ch, int band, const Frame& f) const {
    return uint32_t(segments(f.level[ch][band])) | uint32_t(segments(f.peak[ch][band])) << 16;
}
void LedRenderer::drawStatic(const Frame& f) {
    rt_->Clear(D2D1::ColorF(kBg >> 8));
    wchar_t buf[64];
    for (size_t i = 0; i < panels_.size(); ++i) {
        const Panel& p = panels_[i];
        const int c = p.channel;
        if (c < 0) swprintf(buf, 64, L"Sovrapposti");
        else swprintf(buf, 64, L"%hs%ls", kChannelNames[c], (f.activeMask >> c & 1) ? L"" : L" (assente)");
        text(buf, D2D1::RectF(p.r.left + 2, p.r.top, p.r.right - 60, p.r.top + kTop), kText);
        float lastX = -100;
        for (float hz : {10.f,20.f,50.f,100.f,200.f,500.f,1000.f,2000.f,5000.f,10000.f,20000.f}) {
            const float x = p.r.left + (p.r.right - p.r.left) * std::log(hz / f.fLo[0]) /
                            std::log(f.fHi[bands_ - 1] / f.fLo[0]);
            if (x < p.r.left || x > p.r.right - 14 || x - lastX < 28) continue;
            swprintf(buf, 64, hz >= 1000 ? L"%gk" : L"%g", hz >= 1000 ? hz / 1000 : hz);
            text(buf, D2D1::RectF(x, p.r.bottom - kBottom, x + 30, p.r.bottom), kText); lastX = x;
        }
    }
}
void LedRenderer::drawColumn(int pi, int b, const Frame& f) {
    const Panel& p = panels_[pi];
    D2D1_RECT_F col = columnRect(p, b);
    fill(col, kBg);
    const float segH = (col.bottom - col.top) / float(s_.ledCount);
    if (col.right - col.left > 2) col.right -= 1;
    const bool dead = f.state[b] == BandState::Unavailable;
    auto segRect = [&](int i) {
        const float y1 = std::floor(col.bottom - i * segH), y0 = std::floor(col.bottom - (i + 1) * segH);
        return D2D1::RectF(col.left, y0 + (segH > 2.5f ? 1.f : 0.f), col.right, y1);
    };
    if (dead) {                              // tratteggio: non disponibile, non "silenzio"
        for (int i = 0; i < s_.ledCount; i += 2) fill(segRect(i), 0x4A2F55FF);
        return;
    }
    for (int i = 0; i < s_.ledCount; ++i) fill(segRect(i), 0x1A1F26FF);
    const float dbPerSeg = (s_.ledMaxDb - s_.ledMinDb) / s_.ledCount;
    for (int c = 0; c < kChannels; ++c) {
        if (p.channel >= 0 && c != p.channel) continue;
        if (!(f.activeMask >> c & 1)) continue;
        const ColorLut& lut = luts_[presetOf_[size_t(c) * bands_ + b]];
        const int lit = segments(f.level[c][b]), pk = segments(f.peak[c][b]);
        const float alpha = p.channel < 0 ? 0.45f : 1.f;
        for (int i = 0; i < lit; ++i) fill(segRect(i), lut.at(s_.ledMinDb + i * dbPerSeg), alpha);
        if (pk > 0) fill(segRect(pk - 1), p.channel < 0 ? kChColor[c] : lut.at(s_.ledMinDb + (pk - 1) * dbPerSeg));
    }
    if (f.state[b] == BandState::Partial)    // banda troncata a Nyquist
        fill(D2D1::RectF(col.left, col.top, col.right, col.top + 2), 0xFFB300FF);
}
void LedRenderer::drawClip(int pi, const Frame& f) {
    const Panel& p = panels_[pi];
    const D2D1_RECT_F r = D2D1::RectF(p.r.right - 58, p.r.top + 1, p.r.right - 2, p.r.top + kTop - 2);
    const bool on = p.channel < 0 ? f.clipMask != 0 : (f.clipMask >> p.channel & 1) != 0;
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
            for (int c = 0; c < kChannels; ++c) {
                if (panels_[p].channel >= 0 && c != panels_[p].channel) continue;
                const uint32_t key = columnKey(c, b, f);
                uint32_t& old = cache_[(size_t(p) * bands_ + b) * kChannels + c];
                if (key != old) { old = key; dirty = true; }
            }
            if (dirty) { begin(); drawColumn(p, b, f); }
        }
        if (full || f.clipMask != clip_) { begin(); drawClip(p, f); }
    }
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
