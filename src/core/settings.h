#pragma once
#include "types.h"
#include <string>
#include <vector>
namespace led6 {
struct Stop { float db; uint32_t rgba; };     // 0xRRGGBBAA
struct Preset { std::string name; bool gradient = false; std::vector<Stop> stops; };
struct Override { uint32_t channelMask; float fLo, fHi; int preset; }; // in Hz: sopravvive al cambio bande
enum class MeterMode : uint8_t { Channels, Total, ChannelsAndTotal };
enum class ViewMode : uint8_t { Stacked, Grid, Overlay };

struct Settings {
    AnalyzerParams dsp;
    ViewMode view = ViewMode::Stacked;
    MeterMode meters = MeterMode::Channels;
    uint32_t visible = 63;            // canali mostrati nello spettro (bit 0..5)
    float ledMinDb = -50.f, ledMaxDb = 6.f;
    int ledCount = 28, globalPreset = 0;
    std::vector<Preset> presets;
    std::vector<Override> overrides;

    static Settings defaults();
    int presetFor(int channel, float fc) const;
    std::vector<uint8_t> serialize() const;
    static bool deserialize(const void* data, size_t size, Settings& out);
};

// LUT dB -> colore, passo 0,25 dB da -90 a +6 dBFS.
struct ColorLut {
    static constexpr float kMin = -90.f, kStep = 0.25f;
    static constexpr int kSize = 385;
    uint32_t c[kSize]{};
    void build(const Preset& p);
    uint32_t at(float db) const {
        const int i = int((db - kMin) / kStep + 0.5f);
        return c[i < 0 ? 0 : i >= kSize ? kSize - 1 : i];
    }
};
// Formato testo: "Nome;step|grad;-60:#00B050FF;-12:#FFD000FF;..."
std::string formatPreset(const Preset& p);
bool parsePreset(const std::string& text, Preset& out);
}
