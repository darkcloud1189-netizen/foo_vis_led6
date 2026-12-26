#include "analyzer.h"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace led6 {
namespace {
size_t nextPow2(double v) { size_t n = 1; while (double(n) < v) n <<= 1; return n; }

// Risposta K (ITU-R BS.1770) calcolata dai biquad a 48 kHz; oltre 24 kHz resta il valore a 24 kHz.
float kWeightDb(double f) {
    const double w = 2 * std::numbers::pi * std::min(f, 24000.0) / 48000.0;
    const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
    const auto h1 = (1.53512485958697 - 2.69169618940638 * z1 + 1.19839281085285 * z2) /
                    (1.0 - 1.69065929318241 * z1 + 0.73248077421585 * z2);
    const auto h2 = (1.0 - 2.0 * z1 + z2) / (1.0 - 1.99004745483398 * z1 + 0.99007225036621 * z2);
    return float(20 * std::log10(std::max(1e-12, std::abs(h1 * h2))));
}
}

void Analyzer::setParams(const AnalyzerParams& p) {
    const bool newWin = p.window != p_.window;
    p_ = p; bands_ = makeBands(p); updateWeights(); reset();
    if (newWin && sr_) { const uint32_t s = sr_; sr_ = 0; configure(s); }
}
void Analyzer::updateWeights() {
    for (int b = 0; b < bands_.count; ++b)
        weight_[b] = p_.kWeighting ? kWeightDb(std::sqrt(double(bands_.lo[b]) * bands_.hi[b])) : 0.f;
}
void Analyzer::reset() {
    for (auto& h : hist_) std::fill(h.begin(), h.end(), 0.f);
    for (auto& r : res_) { r.since = 1e9f; for (auto& v : r.power) std::fill(v.begin(), v.end(), 0.f); }
    for (int c = 0; c < kChannels; ++c) {
        std::fill_n(level_[c], kMaxBands, kFloorDb); std::fill_n(peak_[c], kMaxBands, kFloorDb);
        std::fill_n(hold_[c], kMaxBands, 0.f); clip_[c] = 0;
        pending_[c] = 0; meterHold_[c] = 0; meter_[c] = meterPk_[c] = kFloorDb;
    }
}
void Analyzer::configure(uint32_t sr) {
    sr_ = sr;
    const size_t longN = nextPow2(sr / 1.5);   // risoluzione <= 1,5 Hz
    const size_t sizes[3] = {longN, longN / 4, longN / 16};
    for (int i = 0; i < 3; ++i) {
        Res& r = res_[i]; r.n = sizes[i]; r.fft.prepare(r.n); r.win.resize(r.n);
        double s1 = 0, s2 = 0;
        for (size_t k = 0; k < r.n; ++k) {
            const double a = 2 * std::numbers::pi * double(k) / double(r.n);
            const double w = p_.window == Window::Hann ? 0.5 - 0.5 * std::cos(a)
                : 0.35875 - 0.48829*std::cos(a) + 0.14128*std::cos(2*a) - 0.01168*std::cos(3*a);
            r.win[k] = float(w); s1 += w; s2 += w * w;
        }
        r.s1 = float(s1); r.s2 = float(s2);
        r.hop = std::max(1.f / 60.f, float(r.n) / 8.f / float(sr));
        for (auto& v : r.power) v.assign(r.n / 2 + 1, 0.f);
    }
    for (auto& h : hist_) h.assign(longN, 0.f);
    work_.resize(longN); pos_ = 0; reset();
}
void Analyzer::consume(const Block& b) {
    if (!b.sampleRate) return;
    if (b.sampleRate != sr_) configure(b.sampleRate);
    if (b.reset) reset();
    mask_ = b.activeMask;
    const size_t cap = hist_[0].size();
    const float clipLin = std::pow(10.f, p_.clipDb / 20.f);
    for (int c = 0; c < kChannels; ++c) {
        size_t q = pos_;
        const bool on = (mask_ >> c) & 1;
        for (uint32_t i = 0; i < b.frames; ++i) {
            const float v = on ? b.data[c][i] : 0.f;
            if (on && std::fabs(v) >= clipLin) clip_[c] = p_.clipHoldMs / 1000.f;
            pending_[c] = std::max(pending_[c], std::fabs(v));
            hist_[c][q] = v; q = (q + 1) & (cap - 1);
        }
    }
    pos_ = (pos_ + b.frames) & (cap - 1);
}
// Due canali reali per FFT complessa: 3 trasformate per 6 canali.
void Analyzer::computeSpectrum(Res& r) {
    const size_t cap = hist_[0].size(), start = (pos_ + cap - r.n) & (cap - 1);
    for (int c = 0; c < kChannels; c += 2) {
        if (!((mask_ >> c) & 3)) continue;
        for (size_t i = 0; i < r.n; ++i) {
            const size_t j = (start + i) & (cap - 1);
            work_[i] = {hist_[c][j] * r.win[i], hist_[c + 1][j] * r.win[i]};
        }
        r.fft.transform(work_.data());
        for (size_t k = 0; k <= r.n / 2; ++k) {
            const auto z = work_[k], m = std::conj(work_[(r.n - k) & (r.n - 1)]);
            r.power[c][k] = std::norm(z + m) * 0.25f;
            r.power[c + 1][k] = std::norm(z - m) * 0.25f;
        }
    }
}
// Ritorna una potenza normalizzata: sinusoide a fondo scala = 1,0 (0 dBFS).
float Analyzer::bandPower(const Res& r, int ch, float fLo, float fHi) const {
    const float df = float(sr_) / float(r.n), top = float(r.n / 2);
    const float lo = std::clamp(fLo / df, 0.5f, top), hi = std::clamp(fHi / df, lo, top);
    const float* P = r.power[ch].data();
    const float mainLobe = p_.window == Window::Hann ? 4.f : 8.f;
    if (hi - lo >= mainLobe) {          // banda larga: somma di potenza con pesi frazionari
        float sum = 0;
        for (int k = int(lo + 0.5f); k <= int(top) && k - 0.5f < hi; ++k)
            sum += P[k] * std::max(0.f, std::min(hi, k + 0.5f) - std::max(lo, k - 0.5f));
        return sum * 4.f / (float(r.n) * r.s2);
    }
    auto at = [&](float x) {            // banda stretta: ampiezza di picco
        const int k = std::min(int(x), int(top) - 1); const float t = x - float(k);
        return P[k] + (P[k + 1] - P[k]) * t;
    };
    float m = std::max(at(lo), at(hi));
    for (int k = int(std::ceil(lo)); k <= int(hi); ++k) m = std::max(m, P[k]);
    return m * 4.f / (r.s1 * r.s1);
}
void Analyzer::analyze(float dt, bool silent, Frame& out) {
    dt = std::clamp(dt, 0.f, 0.25f);
    if (sr_ && !silent)
        for (auto& r : res_) if ((r.since += dt) >= r.hop) { computeSpectrum(r); r.since = 0; }
    const float nyq = sr_ ? sr_ * 0.5f : 1e9f;
    const float attack = 1.f - std::exp(-dt / std::max(1e-4f, p_.attackMs / 1000.f));
    out.sampleRate = sr_; out.activeMask = mask_; out.bandCount = bands_.count; out.clipMask = 0;
    for (int b = 0; b < bands_.count; ++b) {
        const float lo = bands_.lo[b], hi = bands_.hi[b], fc = std::sqrt(lo * hi);
        const BandState st = lo >= nyq ? BandState::Unavailable
                           : hi > nyq ? BandState::Partial : BandState::Ok;
        out.fLo[b] = lo; out.fHi[b] = hi; out.state[b] = st;
        const Res& r = res_[fc < 250.f ? 0 : fc < 2000.f ? 1 : 2];
        for (int c = 0; c < kChannels; ++c) {
            float target = kFloorDb;
            if (!silent && sr_ && st != BandState::Unavailable && ((mask_ >> c) & 1)) {
                const float pw = bandPower(r, c, lo, hi);
                target = std::max(kFloorDb, 10.f * std::log10(pw + 1e-20f) + p_.calibrationDb + weight_[b]);
            }
            float& l = level_[c][b]; float& pk = peak_[c][b];
            l = target > l ? l + (target - l) * attack : std::max(target, l - p_.releaseDbPerS * dt);
            if (target >= pk) { pk = target; hold_[c][b] = p_.peakHoldMs / 1000.f; }
            else if (hold_[c][b] > 0) hold_[c][b] -= dt;
            else pk = std::max(kFloorDb, pk - p_.peakDecayDbPerS * dt);
            if (st == BandState::Unavailable) { l = pk = kFloorDb; }
            out.level[c][b] = l; out.peak[c][b] = pk;
        }
    }
    for (int c = 0; c < kChannels; ++c) {   // V-meter di canale: attacco istantaneo
        float t = kFloorDb;
        if (!silent && ((mask_ >> c) & 1))
            t = std::max(kFloorDb, 20.f * std::log10(pending_[c] + 1e-12f) + p_.calibrationDb);
        pending_[c] = 0;
        float& m = meter_[c]; float& pk = meterPk_[c];
        m = t >= m ? t : std::max(t, m - p_.releaseDbPerS * dt);
        if (t >= pk) { pk = t; meterHold_[c] = p_.peakHoldMs / 1000.f; }
        else if (meterHold_[c] > 0) meterHold_[c] -= dt;
        else pk = std::max(kFloorDb, pk - p_.peakDecayDbPerS * dt);
        out.meter[c] = m; out.meterPeak[c] = pk;
    }
    for (int c = 0; c < kChannels; ++c)
        if (clip_[c] > 0) { out.clipMask |= 1u << c; clip_[c] -= dt; }
}
}
