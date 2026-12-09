#pragma once
#include <algorithm>
#include <cmath>

// v5.5 motor physics, deliberately independent of the acoustic tables.
// A and C are the empirical constant-friction and quadratic-drag fit.
// The extra low-speed drag is a listening-guided correction, not a measured
// bearing-friction law. Keep it parameterized for reproducible A/B tests.
namespace motor_profile {
constexpr double A = 0.84864;
constexpr double C = 0.00011982;
constexpr double BRAKE_HZ_PER_S = 375.0;
constexpr double BOOST_START = 0.20;
constexpr double BOOST_MAX = 0.65;
constexpr double BOOST_SHAPE = 3.0;

inline double boost(double f, double top) {
    if (f >= top * BOOST_START || top <= 0.) return 0.;
    const double x = std::max(0., std::min(1., 1. - f / (top * BOOST_START)));
    return BOOST_MAX * std::expm1(BOOST_SHAPE * x) / std::expm1(BOOST_SHAPE);
}
inline double drag(double f, double top, bool brake) {
    // Scale passive drag only; the active brake retains its own constant torque.
    return (A + C*f*f) * (1. + boost(f, top)) + (brake ? BRAKE_HZ_PER_S : 0.);
}
inline double coast(double f, double top, double dt, bool brake, double stop) {
    if (f <= stop) return 0.;
    // Midpoint integration at the existing 1 ms control rate. Unlike the
    // old closed-form linear/quadratic law, this handles the variable boost
    // without a root finder. Two evaluations per control step, not per sample.
    const double mid = std::max(0., f - .5*dt*drag(f, top, brake));
    const double next = f - dt*drag(mid, top, brake);
    return next <= stop ? 0. : next;
}
}
