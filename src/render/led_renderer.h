#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <vector>
#include "../core/settings.h"
namespace led6 {
// Disegna solo le colonne cambiate (contenuto trattenuto nel render target).
class LedRenderer {
public:
    void setSettings(const Settings& s);
    void invalidate() { full_ = true; }
    void resize(UINT w, UINT h);
    void render(HWND wnd, const Frame& f);
    bool hitTest(POINT pt, int& channel, int& band) const;
private:
    struct Panel { D2D1_RECT_F r; int channel; }; // channel -1 = overlay
    bool ensureDevice(HWND wnd);
    void discard();
    void layout(const Frame& f);
    void drawStatic(const Frame& f);
    void drawColumn(int panel, int band, const Frame& f);
    void drawClip(int panel, const Frame& f);
    uint32_t columnKey(int ch, int band, const Frame& f) const;
    D2D1_RECT_F columnRect(const Panel& p, int band) const;
    void fill(const D2D1_RECT_F& r, uint32_t rgba, float alpha = 1.f);
    void text(const wchar_t* s, const D2D1_RECT_F& r, uint32_t rgba);
    int segments(float db) const;

    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> rt_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Settings s_;
    std::vector<ColorLut> luts_;
    std::vector<uint8_t> presetOf_;          // [canale][banda], calcolato fuori dal disegno
    std::vector<Panel> panels_;
    std::vector<uint32_t> cache_;            // [pannello][banda][canale]
    bool full_ = true;
    int bands_ = 0; uint32_t mask_ = 0, sr_ = 0, clip_ = 0; float fLo0_ = 0;
};
}
