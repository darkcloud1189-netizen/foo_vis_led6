#pragma once
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>
namespace led6 {
// FFT radix-2 iterativa; tabelle precalcolate in prepare(), transform() non alloca.
class Fft {
    size_t n_ = 0;
    std::vector<std::complex<float>> tw_;
    std::vector<uint32_t> rev_;
public:
    void prepare(size_t n) {
        n_ = n; tw_.resize(n / 2); rev_.resize(n);
        for (size_t i = 0; i < n / 2; ++i) {
            const double a = -2.0 * std::numbers::pi * double(i) / double(n);
            tw_[i] = {float(std::cos(a)), float(std::sin(a))};
        }
        unsigned bits = 0; while ((size_t(1) << bits) < n) ++bits;
        for (size_t i = 0; i < n; ++i) {
            uint32_t r = 0;
            for (unsigned b = 0; b < bits; ++b) r |= uint32_t((i >> b) & 1) << (bits - 1 - b);
            rev_[i] = r;
        }
    }
    void transform(std::complex<float>* x) const {
        for (size_t i = 0; i < n_; ++i) if (i < rev_[i]) std::swap(x[i], x[rev_[i]]);
        for (size_t len = 2; len <= n_; len <<= 1) {
            const size_t half = len / 2, step = n_ / len;
            for (size_t i = 0; i < n_; i += len)
                for (size_t k = 0; k < half; ++k) {
                    const auto w = tw_[k * step]; const auto v = x[i + k + half];
                    const std::complex<float> t{v.real()*w.real() - v.imag()*w.imag(),
                                                v.real()*w.imag() + v.imag()*w.real()};
                    x[i + k + half] = x[i + k] - t; x[i + k] += t;
                }
        }
    }
};
}
