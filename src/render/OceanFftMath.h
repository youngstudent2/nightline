#pragma once
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace ww::ocean {
inline constexpr unsigned Resolution = 256;
inline constexpr double Tau = 2 * std::numbers::pi;
inline constexpr std::array Lengths{256., 64., 14.};
inline constexpr std::array BandEdges{Tau / 256., Tau / 9., Tau / 1.6, Tau * 128. / 14.};

// Natural-order input and output. Each pass interleaves one more frequency bit.
using Line = std::array<std::complex<float>, Resolution>;
inline Line InverseStockham(Line input) {
    Line output;
    for (unsigned span = 1; span < Resolution; span *= 2) {
        for (unsigned lane = 0; lane < Resolution; ++lane) {
            const unsigned j = lane % span;
            const unsigned base = lane / (2 * span) * span + j;
            const auto twiddle = std::polar(1.f, std::numbers::pi_v<float> * j / span);
            const auto odd = input[base + Resolution / 2] * twiddle;
            output[lane] = input[base] + ((lane & span) ? -odd : odd);
        }
        input.swap(output);
    }
    for (auto& value : input) value /= Resolution;
    return input;
}

inline double Jonswap(double omega, double wind, double fetch = 60000.) {
    if (omega <= 0 || wind <= 0 || fetch <= 0) return 0;
    constexpr double g = 9.81;
    const double peak = 22. * std::cbrt(g * g / (wind * fetch));
    const double alpha = .076 * std::pow(wind * wind / (fetch * g), .22);
    const double sigma = omega < peak ? .07 : .09;
    const double delta = (omega - peak) / (sigma * peak);
    return alpha * g * g / std::pow(omega, 5.) * std::exp(-1.25 * std::pow(peak / omega, 4.))
           * std::pow(3.3, std::exp(-.5 * delta * delta));
}
}
