#include "view.h"
#include "store.h"
#include "../core/channel_map.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
namespace led6 {
static_assert(chf::FL == audio_chunk::channel_front_left && chf::LFE == audio_chunk::channel_lfe &&
              chf::BL == audio_chunk::channel_back_left && chf::SL == audio_chunk::channel_side_left &&
              chf::SR == audio_chunk::channel_side_right);

struct Engine {
    SpscQueue<Block, 128> queue;
    TripleBuffer<AnalyzerParams> params;
    TripleBuffer<Frame> frames;
    std::atomic<uint32_t> signal{0};
    Analyzer analyzer;                        // usato solo dal worker
    void wake() { signal.fetch_add(1, std::memory_order_release); signal.notify_one(); }
};

SpectrumView::SpectrumView() = default;
SpectrumView::~SpectrumView() { detach(); }

void SpectrumView::workerMain(std::stop_token st, Engine& e) {
    while (!st.stop_requested()) {
        const auto seen = e.signal.load(std::memory_order_acquire);
        if (e.params.update()) e.analyzer.setParams(e.params.read());
        while (Block* b = e.queue.front()) {
            if (b->tick) { e.analyzer.analyze(b->dt, b->silent, e.frames.writeSlot()); e.frames.publish(); }
            else e.analyzer.consume(*b);
            e.queue.pop();
        }
        if (!st.stop_requested()) e.signal.wait(seen, std::memory_order_acquire);
    }
}
void SpectrumView::attach(HWND wnd) {
    wnd_ = wnd;
    engine_ = std::make_unique<Engine>();     // diversi MB: heap, una sola volta
    applySettings();
    worker_ = std::jthread(&SpectrumView::workerMain, std::ref(*engine_));
    try {
        visualisation_manager::get()->create_stream(stream_, visualisation_manager::KStreamFlagNewFFT);
    } catch (std::exception const& ex) { console::print(ex.what()); }
    QueryPerformanceFrequency(&qpf_); QueryPerformanceCounter(&lastTick_);
    SetTimer(wnd_, 1, 15, nullptr);           // ~64 Hz: la risoluzione di WM_TIMER non è garantita
}
void SpectrumView::detach() {
    if (!engine_) return;
    if (wnd_) KillTimer(wnd_, 1);
    worker_.request_stop(); engine_->wake();
    if (worker_.joinable()) worker_.join();
    stream_.release(); engine_.reset(); wnd_ = nullptr;
}
void SpectrumView::applySettings() {
    const Settings& s = currentSettings();
    revision_ = settingsRevision();
    engine_->params.writeSlot() = s.dsp; engine_->params.publish(); engine_->wake();
    renderer_.setSettings(s);
}
void SpectrumView::pushChunk(const audio_chunk& chunk, bool reset) {
    const unsigned n = chunk.get_channel_count();
    const size_t total = chunk.get_sample_count();
    if (!n || !total) return;
    unsigned cfg = chunk.get_channel_config();
    if (unsigned(std::popcount(cfg)) != n) cfg = audio_chunk::g_guess_channel_config(n);
    const ChannelMap map = mapChannels(cfg, n);
    const audio_sample* src = chunk.get_data(); // 64 bit su x64
    for (size_t off = 0; off < total; off += kBlockFrames) {
        Block* b = engine_->queue.beginPush();
        if (!b) return;                        // worker in ritardo: si scarta, mai si attende
        b->tick = false; b->reset = reset && off == 0;
        b->sampleRate = chunk.get_sample_rate(); b->activeMask = map.activeMask;
        b->frames = uint32_t(std::min<size_t>(kBlockFrames, total - off));
        for (int c = 0; c < kChannels; ++c) {
            const int s = map.source[c];
            if (s < 0) continue;
            for (uint32_t i = 0; i < b->frames; ++i) b->data[c][i] = float(src[(off + i) * n + s]);
        }
        engine_->queue.endPush();
    }
}
void SpectrumView::pushTick(float dt, bool silent) {
    if (Block* b = engine_->queue.beginPush()) {
        b->tick = true; b->dt = dt; b->silent = silent; b->frames = 0;
        engine_->queue.endPush();
    }
    engine_->wake();
}
void SpectrumView::tick() {
    if (revision_ != settingsRevision()) applySettings();
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    const double dt = double(t.QuadPart - lastTick_.QuadPart) / double(qpf_.QuadPart);
    lastTick_ = t;
    if (!IsWindowVisible(wnd_) || IsIconic(GetAncestor(wnd_, GA_ROOT))) { lastTime_ = -1; return; }

    bool got = false; double now = 0;
    if (stream_.is_valid() && stream_->get_absolute_time(now)) {
        const bool reset = lastTime_ < 0 || now < lastTime_ || now - lastTime_ > 0.25;
        if (reset) lastTime_ = std::max(0.0, now - 1.0 / 60);
        const double len = now - lastTime_;
        if (len > 0.001 && stream_->get_chunk_absolute(chunk_, lastTime_, len)) {
            pushChunk(chunk_, reset); lastTime_ = now; got = true;
        }
    }
    stalled_ = got ? 0 : stalled_ + dt;        // pausa/stop: dopo 100 ms i LED decadono
    pushTick(float(dt), stalled_ > 0.1);
    engine_->frames.update();                  // ultimo frame completo (ritardo max 1 tick)
    renderer_.render(wnd_, engine_->frames.read());
}
void SpectrumView::contextMenu(POINT screen) {
    Settings s = currentSettings();
    POINT client = screen; ScreenToClient(wnd_, &client);
    int ch = -1, band = 0;
    const bool onBand = renderer_.hitTest(client, ch, band);
    engine_->frames.update();
    const Frame& f = engine_->frames.read();
    const float lo = f.fLo[band], hi = f.fHi[band];

    HMENU m = CreatePopupMenu();
    auto sub = [&](const wchar_t* title) { HMENU h = CreatePopupMenu(); AppendMenuW(m, MF_POPUP, UINT_PTR(h), title); return h; };
    auto item = [](HMENU h, UINT id, const wchar_t* t, bool on = false) { AppendMenuW(h, MF_STRING | (on ? MF_CHECKED : 0), id, t); };
    auto wide = [](const std::string& u) { return std::wstring(pfc::stringcvt::string_wide_from_utf8(u.c_str())); };

    HMENU h = sub(L"Preset globale");
    for (int i = 0; i < int(s.presets.size()); ++i) item(h, 100 + i, wide(s.presets[i].name).c_str(), i == s.globalPreset);
    if (onBand && f.bandCount) {
        wchar_t title[80];
        swprintf(title, 80, L"Override %.0f-%.0f Hz (%hs)", lo, hi, ch < 0 ? "tutti" : ch < kChannels ? kChannelNames[ch] : "TOT");
        HMENU o = sub(title), all = CreatePopupMenu();
        for (int i = 0; i < int(s.presets.size()); ++i) {
            item(o, 200 + i, wide(s.presets[i].name).c_str());
            item(all, 300 + i, wide(s.presets[i].name).c_str());
        }
        AppendMenuW(o, MF_POPUP, UINT_PTR(all), L"Questa banda, tutti i canali");
    }
    h = sub(L"Canali nello spettro");
    for (int c = 0; c < kChannels; ++c) {
        wchar_t t[16]; swprintf(t, 16, L"%hs", kChannelNames[c]);
        item(h, 60 + c, t, (s.visible >> c & 1) != 0);
    }
    item(h, 66, L"Tutti i 6 canali", (s.visible & 63) == 63);
    AppendMenuW(h, MF_SEPARATOR, 0, nullptr);
    item(h, 67, L"TOT (tutti insieme in un unico spettro)", (s.visible >> 6 & 1) != 0);
    item(h, 68, L"Solo TOT", s.visible == 64);
    h = sub(L"V-meter a destra");
    item(h, 70, L"6 canali", s.meters == MeterMode::Channels);
    item(h, 71, L"Solo generale (TOT)", s.meters == MeterMode::Total);
    item(h, 72, L"6 canali + generale", s.meters == MeterMode::ChannelsAndTotal);
    h = sub(L"Colori dei V-meter");
    item(h, 50, L"1 colore..."); item(h, 51, L"2 sfumature..."); item(h, 52, L"3 sfumature...");
    item(m, 1, L"Rimuovi tutti gli override");
    item(m, 2, L"Copia preset globale negli appunti");
    item(m, 3, L"Importa preset dagli appunti");
    h = sub(L"Numero di barre");
    constexpr int kBars[] = {36, 72, 144, 288};
    for (int i = 0; i < 4; ++i) {
        wchar_t t[16]; swprintf(t, 16, L"%d barre", kBars[i]);
        item(h, 10 + i, t, s.dsp.octaveFraction == 0 && s.dsp.customBands == kBars[i]);
    }
    h = sub(L"Vista");
    item(h, 20, L"In righe", s.view == ViewMode::Stacked);
    item(h, 21, L"Affiancata (griglia)", s.view == ViewMode::Grid);
    item(h, 22, L"Sovrapposta", s.view == ViewMode::Overlay);
    h = sub(L"Balistica (attack / release)");
    item(h, 30, L"Veloce: 3 ms / 60 dB/s"); item(h, 31, L"Media: 8 ms / 30 dB/s"); item(h, 32, L"Lenta: 50 ms / 12 dB/s");
    item(m, 40, L"Finestra Blackman-Harris", s.dsp.window == Window::BlackmanHarris);
    item(m, 41, L"Ponderazione K", s.dsp.kWeighting);

    const UINT id = UINT(TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, wnd_, nullptr));
    DestroyMenu(m);
    if (!id) return;
    if (id >= 300) s.overrides.push_back({127u, lo, hi, int(id - 300)});
    else if (id >= 200) s.overrides.push_back({ch < 0 ? 63u : 1u << ch, lo, hi, int(id - 200)});
    else if (id >= 100) s.globalPreset = int(id - 100);
    else if (id == 1) s.overrides.clear();
    else if (id == 2) uSetClipboardString(formatPreset(s.presets[s.globalPreset]).c_str());
    else if (id == 3) {
        pfc::string8 text; Preset p;
        if (!uGetClipboardString(text) || !parsePreset(text.get_ptr(), p) || s.presets.size() >= 64) { MessageBeep(MB_ICONWARNING); return; }
        s.presets.push_back(p); s.globalPreset = int(s.presets.size()) - 1;
    }
    else if (id >= 10 && id <= 13) { s.dsp.octaveFraction = 0; s.dsp.customBands = 36 << (id - 10); }
    else if (id >= 50 && id <= 52) {
        const int n = int(id) - 49;
        uint32_t col[3] = {0x00C853FF, 0xFFD600FF, 0xFF1744FF};
        const wchar_t* titles[3] = {L"Colore dei volumi bassi", L"Colore dei volumi medi", L"Colore dei volumi alti"};
        const int which[3][3] = {{0, 0, 0}, {0, 2, 0}, {0, 1, 2}};
        const float db[3][3] = {{-50, 0, 0}, {-50, 0, 0}, {-50, -15, 0}};
        Preset p{"Personalizzato", true, {}};
        for (int i = 0; i < n; ++i) {
            const int k = which[n - 1][i];
            uint32_t c = col[k];
            if (!pickColor(wnd_, n == 1 ? L"Colore dei V-meter" : titles[k], c)) return;
            p.stops.push_back({db[n - 1][i], c});
        }
        size_t i = 0;
        while (i < s.presets.size() && s.presets[i].name != p.name) ++i;
        if (i == s.presets.size()) s.presets.push_back(p); else s.presets[i] = p;
        s.globalPreset = int(i); s.overrides.clear();   // vale per tutti i V-meter
    }
    else if (id >= 60 && id <= 65) {
        const uint32_t next = s.visible ^ (1u << (id - 60));
        if (!next) { MessageBeep(MB_ICONWARNING); return; }   // almeno un canale
        s.visible = next;
    }
    else if (id == 66) s.visible |= 63;
    else if (id == 67) { const uint32_t next = s.visible ^ 64u; if (!next) return; s.visible = next; }
    else if (id == 68) s.visible = 64;
    else if (id >= 70 && id <= 72) s.meters = MeterMode(id - 70);
    else if (id >= 20 && id <= 22) s.view = ViewMode(id - 20);
    else if (id == 30) { s.dsp.attackMs = 3; s.dsp.releaseDbPerS = 60; }
    else if (id == 31) { s.dsp.attackMs = 8; s.dsp.releaseDbPerS = 30; }
    else if (id == 32) { s.dsp.attackMs = 50; s.dsp.releaseDbPerS = 12; }
    else if (id == 40) s.dsp.window = s.dsp.window == Window::Hann ? Window::BlackmanHarris : Window::Hann;
    else if (id == 41) s.dsp.kWeighting = !s.dsp.kWeighting;
    commitSettings(s);
}
bool SpectrumView::handle(HWND wnd, UINT msg, WPARAM wp, LPARAM lp, LRESULT& r) {
    r = 0;
    switch (msg) {
    case WM_CREATE: attach(wnd); return true;
    case WM_DESTROY: detach(); return true;
    case WM_TIMER: if (wp == 1 && engine_) tick(); return true;
    case WM_SIZE: renderer_.resize(LOWORD(lp), HIWORD(lp)); return true;
    case WM_ERASEBKGND: r = 1; return true;
    case WM_PAINT:
        ValidateRect(wnd, nullptr);
        if (engine_) { renderer_.invalidate(); renderer_.render(wnd, engine_->frames.read()); }
        return true;
    case WM_CONTEXTMENU: {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (p.x == -1 && p.y == -1) { p = {8, 8}; ClientToScreen(wnd, &p); }
        if (engine_) contextMenu(p);
        return true;
    }
    }
    return false;
}
}
