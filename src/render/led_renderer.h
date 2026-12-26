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
// Finestra colori di Windows; rgba = 0xRRGGBBAA. false se annullata.
bool pickColor(HWND owner, const wchar_t* title, uint32_t& rgba);
// Disegna solo le colonne cambiate (contenuto trattenuto nel render target).
class LedRenderer {
public:
    void setSettings(const Settings& s);
    void invalidate() { full_ = true; }
    void resize(UINT w, UINT h);
    void render(HWND wnd, const Frame& f);
    bool hitTest(POINT pt, int& channel, int& band) const;
private:
    struct Panel { D2D1_RECT_F r; int channel; }; // r = area barre; channel -1 = overlay
    bool ensureDevice(HWND wnd);
    void discard();
    void layout(const Frame& f);
    void drawStatic(const Frame& f);
    void drawDbAxis(const D2D1_RECT_F& plot, const std::vector<float>& marks);
    void drawFreqAxis(const D2D1_RECT_F& plot, const Frame& f);
    void drawGrid(const D2D1_RECT_F& r, const std::vector<float>& marks);
    std::vector<float> pickMarks(const D2D1_RECT_F& r, std::initializer_list<float> byPriority, float gap) const;
    void drawMeters(const Frame& f, bool full);
    D2D1_RECT_F ledRect(const D2D1_RECT_F& r, int i) const;
    float dbToY(const D2D1_RECT_F& r, float db) const;
    void drawColumn(int panel, int band, const Frame& f);
    void drawClip(int panel, const Frame& f);
    uint32_t columnKey(int ch, int band, const Frame& f) const;
    // ch 0..5 = canale, 6 = TOT (per banda, il valore piu alto tra i canali)
    void bandData(const Frame& f, int ch, int band, bool& on, float& level, float& peak) const;
    bool inPanel(const Panel& p, int ch) const;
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
    Microsoft::WRL::ComPtr<IDWriteTextFormat> right_, center_;
    D2D1_RECT_F meterArea_{};
    float footerTop_ = 0;
    std::vector<float> grid_, meterGrid_;                // dB con riga ed etichetta
    uint32_t meterKey_[kChannels + 1]{}; int meterText_[kChannels + 1]{};
    // id 0..5 = canale, 6 = generale (il picco piu alto tra tutti i canali)
    std::vector<int> meterIds() const;
    void meterData(const Frame& f, int id, bool& on, float& level, float& peak) const;
    int bands_ = 0; uint32_t mask_ = 0, sr_ = 0, clip_ = 0; float fLo0_ = 0;
};
}
