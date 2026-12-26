#pragma once
#include "types.h"
#include "bands.h"
#include "fft.h"
#include <vector>
namespace led6 {
// Vive interamente nel thread worker. Alloca solo al cambio di sample rate.
class Analyzer {
public:
    void setParams(const AnalyzerParams& p);
    void consume(const Block& b);             // accumula campioni
    void analyze(float dt, bool silent, Frame& out);
    void reset();
private:
    struct Res {
        size_t n = 0; float s1 = 0, s2 = 0, hop = 0, since = 0;
        Fft fft; std::vector<float> win;
        std::vector<float> power[kChannels];  // |X[k]|^2, k = 0..n/2
    };
    void configure(uint32_t sr);
    void computeSpectrum(Res& r);
    float bandPower(const Res& r, int ch, float fLo, float fHi) const;

    AnalyzerParams p_{}; Bands bands_{};
    uint32_t sr_ = 0, mask_ = 0;
    Res res_[3];                              // [0] bassi, [1] medi, [2] acuti
    std::vector<float> hist_[kChannels];
    std::vector<std::complex<float>> work_;
    size_t pos_ = 0;
    float level_[kChannels][kMaxBands]{}, peak_[kChannels][kMaxBands]{}, hold_[kChannels][kMaxBands]{};
    float clip_[kChannels]{};
    float pending_[kChannels]{}, meter_[kChannels]{}, meterPk_[kChannels]{}, meterHold_[kChannels]{};
    float weight_[kMaxBands]{};
    void updateWeights();
};
}
