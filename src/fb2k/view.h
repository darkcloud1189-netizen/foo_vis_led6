#pragma once
#include "sdk.h"
#include "../core/analyzer.h"
#include "../core/lockfree.h"
#include "../render/led_renderer.h"
#include <memory>
#include <thread>
namespace led6 {
// Logica comune a Default UI e Columns UI. Tutti i metodi: thread principale.
class SpectrumView {
public:
    SpectrumView();    // definiti nel .cpp: Engine è incompleto qui
    ~SpectrumView();
    bool handle(HWND wnd, UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);
private:
    void attach(HWND wnd);
    void detach();
    void tick();
    void pushChunk(const audio_chunk& chunk, bool reset);
    void pushTick(float dt, bool silent);
    void applySettings();
    void contextMenu(POINT screen);
    static void workerMain(std::stop_token st, struct Engine& e);

    HWND wnd_ = nullptr;
    std::unique_ptr<struct Engine> engine_;
    std::jthread worker_;
    service_ptr_t<visualisation_stream> stream_;
    audio_chunk_impl chunk_;                  // riusato: alloca solo se deve crescere
    LedRenderer renderer_;
    unsigned revision_ = 0;
    double lastTime_ = -1, stalled_ = 0;
    LARGE_INTEGER qpf_{}, lastTick_{};
};
}
