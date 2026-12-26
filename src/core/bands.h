#pragma once
#include "types.h"
#include <algorithm>
#include <cmath>
namespace led6 {
struct Bands { int count = 0; float lo[kMaxBands], hi[kMaxBands]; };

inline Bands makeBands(const AnalyzerParams& p) {
    Bands b;
    const double fmin = std::max(1.f, p.fMin), fmax = std::max(double(p.fMax), fmin * 2);
    if (p.octaveFraction > 0) {                       // centri ancorati a 1 kHz (base 2)
        const double n = p.octaveFraction;
        const int k0 = int(std::floor(n * std::log2(fmin / 1000.0)));
        for (int k = k0; b.count < kMaxBands; ++k) {
            const double fc = 1000.0 * std::pow(2.0, k / n);
            const double lo = std::max(fmin, fc * std::pow(2.0, -0.5 / n));
            const double hi = std::min(fmax, fc * std::pow(2.0, 0.5 / n));
            if (lo >= fmax) break;
            if (hi <= lo * 1.02) continue;            // scarta fette residue ai bordi
            b.lo[b.count] = float(lo); b.hi[b.count] = float(hi); ++b.count;
        }
    } else {
        b.count = std::clamp(p.customBands, 4, kMaxBands);
        for (int i = 0; i < b.count; ++i) {
            b.lo[i] = float(fmin * std::pow(fmax / fmin, double(i) / b.count));
            b.hi[i] = float(fmin * std::pow(fmax / fmin, double(i + 1) / b.count));
        }
    }
    return b;
}
}
