#include "analyzer.h"
#include "channel_map.h"
#include "lockfree.h"
#include "settings.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <thread>
using namespace led6;
static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL riga %d: %s\n", __LINE__, #x); ++fails; } } while (0)

static float tone(double hz, uint32_t sr, int fraction, Window w, int probeCh = 0, bool* unavailable = nullptr) {
    auto a = std::make_unique<Analyzer>(); auto f = std::make_unique<Frame>(); auto b = std::make_unique<Block>();
    AnalyzerParams p; p.octaveFraction = fraction; p.window = w; p.attackMs = 0.1f; a->setParams(p);
    b->sampleRate = sr; b->activeMask = 1; b->frames = kBlockFrames;
    double ph = 0;
    for (uint32_t done = 0; done < sr * 2; done += kBlockFrames) {
        for (int i = 0; i < kBlockFrames; ++i, ph += 2 * std::numbers::pi * hz / sr) b->data[0][i] = float(0.5 * std::sin(ph));
        a->consume(*b); a->analyze(float(kBlockFrames) / sr, false, *f);
    }
    float best = kFloorDb;
    for (int i = 0; i < f->bandCount; ++i) best = std::max(best, f->level[probeCh][i]);
    if (unavailable) *unavailable = f->state[f->bandCount - 1] == BandState::Unavailable;
    return best;
}
int main() {
    for (uint32_t sr : {44100u, 48000u, 96000u, 192000u})
        for (double hz : {12.0, 50.0, 1000.0, 8000.0})
            for (int fr : {3, 12})
                for (Window w : {Window::Hann, Window::BlackmanHarris}) {
                    const float db = tone(hz, sr, fr, w);
                    if (std::fabs(db + 6.02f) > 1.7f) { std::printf("sr=%u hz=%g 1/%d w=%d: %.2f dB\n", sr, hz, fr, int(w), db); ++fails; }
                }
    CHECK(tone(1000, 48000, 3, Window::Hann, 1) <= kFloorDb + 0.1f);   // nessun crosstalk L->R
    bool na = false; tone(1000, 44100, 3, Window::Hann, 0, &na); CHECK(na);
    tone(1000, 96000, 3, Window::Hann, 0, &na); CHECK(!na);

    auto m = mapChannels(chf::FL|chf::FR|chf::FC|chf::LFE|chf::SL|chf::SR, 6); CHECK(m.activeMask == 63 && m.source[5] == 5);
    m = mapChannels(chf::FL|chf::FR, 2); CHECK(m.activeMask == 3);
    m = mapChannels(chf::FC, 1); CHECK(m.activeMask == 4);
    m = mapChannels(chf::FL|chf::FR|chf::FC|chf::LFE|chf::BL|chf::BR|chf::SL|chf::SR, 8); CHECK(m.source[4] == 6);

    Settings s = Settings::defaults(); s.overrides.push_back({1u << 3, 10, 120, 2});
    CHECK(s.presetFor(3, 50) == 2 && s.presetFor(0, 50) == 0);
    auto bytes = s.serialize(); Settings t;
    CHECK(Settings::deserialize(bytes.data(), bytes.size(), t) && t.serialize() == bytes);
    for (size_t n = 0; n < bytes.size(); ++n) CHECK(!Settings::deserialize(bytes.data(), n, t));
    ColorLut l; l.build(s.presets[0]); CHECK(l.at(-13) == s.presets[0].stops[1].rgba && l.at(2) == s.presets[0].stops[5].rgba);

    auto q = std::make_unique<SpscQueue<int, 8>>();
    std::thread prod([&] { for (int i = 0; i < 100000;) if (int* x = q->beginPush()) { *x = i++; q->endPush(); } else std::this_thread::yield(); });
    for (int i = 0; i < 100000;) if (int* x = q->front()) { CHECK(*x == i); ++i; q->pop(); } else std::this_thread::yield();
    prod.join();
    std::printf(fails ? "%d errori\n" : "Tutti i test superati\n", fails);
    return fails != 0;
}
