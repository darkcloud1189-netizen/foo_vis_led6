#pragma once
#include <cstdint>
namespace led6 {
inline constexpr int kChannels = 6;          // FL FR FC LFE SL SR
inline constexpr int kMaxBands = 288;
inline constexpr int kBlockFrames = 1024;
inline constexpr float kFloorDb = -120.f;
inline constexpr const char* kChannelNames[kChannels] = {"FL","FR","FC","LFE","SL/BL","SR/BR"};

enum class BandState : uint8_t { Ok, Partial /*troncata a Nyquist*/, Unavailable /*sopra Nyquist*/ };
enum class Window : uint8_t { Hann, BlackmanHarris };

// POD: viaggia UI -> worker tramite triple buffer.
struct AnalyzerParams {
    float fMin = 10.f, fMax = 30000.f;
    int octaveFraction = 0;      // 0 = numero di bande custom
    int customBands = 36;
    Window window = Window::Hann;
    bool kWeighting = false;
    float attackMs = 8.f, releaseDbPerS = 30.f;
    float peakHoldMs = 1200.f, peakDecayDbPerS = 18.f;
    float clipDb = 0.f, clipHoldMs = 2000.f;
    float calibrationDb = 0.f;
};

struct Block {                   // UI/producer -> worker
    uint32_t sampleRate = 0, frames = 0, activeMask = 0;
    bool tick = false;           // fine frame: analizza e pubblica
    bool silent = false, reset = false;
    float dt = 0.f;
    float data[kChannels][kBlockFrames];
};

struct Frame {                   // worker -> UI
    uint32_t sampleRate = 0, activeMask = 0, clipMask = 0;
    int bandCount = 0;
    float fLo[kMaxBands]{}, fHi[kMaxBands]{};
    BandState state[kMaxBands]{};
    float level[kChannels][kMaxBands]{}, peak[kChannels][kMaxBands]{};
    float meter[kChannels]{}, meterPeak[kChannels]{};  // picco campione per canale, dBFS
};
}
