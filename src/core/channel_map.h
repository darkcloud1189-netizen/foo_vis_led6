#pragma once
#include "types.h"
#include <bit>
namespace led6 {
// Bit identici a audio_chunk::channel_* (verificati con static_assert in view.cpp).
namespace chf {
inline constexpr unsigned FL=1u<<0, FR=1u<<1, FC=1u<<2, LFE=1u<<3, BL=1u<<4, BR=1u<<5, SL=1u<<9, SR=1u<<10;
}
struct ChannelMap {
    int source[kChannels];  // indice nel flusso interleaved, -1 = assente
    uint32_t activeMask;
};
// config deve essere coerente con count (in caso contrario il chiamante la ricava dal conteggio).
// Nel 7.1 si preferiscono i Side; i Back sono ignorati (non si sommano, per non alterare i dB).
inline ChannelMap mapChannels(unsigned config, unsigned count) {
    ChannelMap m{}; 
    auto idx = [&](unsigned flag) -> int {
        if (!(config & flag)) return -1;
        const int i = std::popcount(config & (flag - 1));
        return i < int(count) ? i : -1;
    };
    m.source[0] = idx(chf::FL); m.source[1] = idx(chf::FR);
    m.source[2] = idx(chf::FC); m.source[3] = idx(chf::LFE);
    m.source[4] = idx(chf::SL); if (m.source[4] < 0) m.source[4] = idx(chf::BL);
    m.source[5] = idx(chf::SR); if (m.source[5] < 0) m.source[5] = idx(chf::BR);
    for (int c = 0; c < kChannels; ++c) if (m.source[c] >= 0) m.activeMask |= 1u << c;
    return m;
}
}
