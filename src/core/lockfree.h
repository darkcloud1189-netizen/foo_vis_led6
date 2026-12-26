#pragma once
#include <atomic>
#include <cstddef>
namespace led6 {
// Coda SPSC: un solo produttore, un solo consumatore, nessun lock, nessuna allocazione.
template<class T, size_t N> class SpscQueue {
    static_assert((N & (N - 1)) == 0, "N potenza di 2");
    alignas(64) std::atomic<size_t> head_{0};
    alignas(64) std::atomic<size_t> tail_{0};
    T slot_[N];
public:
    T* beginPush() {
        const size_t h = head_.load(std::memory_order_relaxed);
        if (h - tail_.load(std::memory_order_acquire) >= N) return nullptr; // piena: scarta
        return &slot_[h & (N - 1)];
    }
    void endPush() { head_.store(head_.load(std::memory_order_relaxed) + 1, std::memory_order_release); }
    T* front() {
        const size_t t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire)) return nullptr;
        return &slot_[t & (N - 1)];
    }
    void pop() { tail_.store(tail_.load(std::memory_order_relaxed) + 1, std::memory_order_release); }
};

// Triple buffer "ultimo valore vince" (SPSC, wait-free).
template<class T> class TripleBuffer {
    static constexpr unsigned kDirty = 4;
    T buf_[3]{};
    std::atomic<unsigned> middle_{1};
    unsigned w_ = 0, r_ = 2;
public:
    T& writeSlot() { return buf_[w_]; }
    void publish() { w_ = middle_.exchange(w_ | kDirty, std::memory_order_acq_rel) & 3; }
    bool update() {
        if (!(middle_.load(std::memory_order_relaxed) & kDirty)) return false;
        r_ = middle_.exchange(r_, std::memory_order_acq_rel) & 3;
        return true;
    }
    const T& read() const { return buf_[r_]; }
};
}
