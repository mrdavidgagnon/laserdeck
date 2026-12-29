#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <vector>

// Fog for the audience view. It changes the picture on screen only, never the beams.
struct Fog {
    float density = .5f, irregular = .3f;                       // both 0..1
    static float sq(float v) { return v * v * (3 - 2 * v); }

    // Smooth noise from a small repeating table: cheap enough to look up for every piece of every beam.
    static float noise(float x, float y, float z) {
        static const std::vector<float> t = [] { std::vector<float> v(32 * 32 * 32); std::mt19937 r(7); std::uniform_real_distribution<float> u(0, 1); for (auto& f : v) f = u(r); return v; }();
        const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z), a = sq(x - fx), b = sq(y - fy), c = sq(z - fz); const int X = (int)fx, Y = (int)fy, Z = (int)fz;
        auto at = [&](int i, int j, int k) { return t[(size_t)(((X + i) & 31) + ((Y + j) & 31) * 32 + ((Z + k) & 31) * 1024)]; }; auto mix = [](float p, float q, float s) { return p + (q - p) * s; };
        return mix(mix(mix(at(0, 0, 0), at(1, 0, 0), a), mix(at(0, 1, 0), at(1, 1, 0), a), b), mix(mix(at(0, 0, 1), at(1, 0, 1), a), mix(at(0, 1, 1), at(1, 1, 1), a), b), c);
    }
    // Fog at a place in the room, in metres: about 1 on average, 0 in a clear gap, up to 2.4 in a thick bank.
    float here(float x, float y, float z, float t) const {
        if (irregular < .005f) return 1;
        // Everything rides the same breeze, so banks cross the room whole. A slow swirl bends them on the way,
        // and the finer wisps slide through the big ones and rise a little, so the shapes keep changing.
        x -= t * .75f; z -= t * .22f;
        const float a = noise(x * .2f + 3, y * .3f + t * .05f, z * .2f + 7) - .5f, b = noise(x * .2f + 17, y * .3f - t * .045f, z * .2f + 23) - .5f;
        x += a * 3.6f; y += b * 2.2f; z += b * 3.f;
        const float n = .64f * noise(x * .4f, y * .62f - t * .03f, z * .4f + t * .06f) + .36f * noise(x * .95f - t * .1f + 9, y * 1.3f - t * .14f, z * .95f + 5);
        return 1 + (2.4f * sq(std::min(1.f, std::max(0.f, (n - .3f) / .5f))) - 1) * irregular;
    }
    float glow() const { return 1.9f * density; }                // light sent toward the audience
    float loss() const { return .03f + .13f * density; }        // light lost per metre: thick fog swallows the far end

    static constexpr int N = 22; static constexpr float R[N] = {0, .4f, .8f, 1.25f, 1.7f, 2.2f, 2.75f, 3.3f, 3.9f, 4.55f, 5.2f, 5.9f, 6.7f, 7.5f, 8.4f, 9.3f, 10.3f, 11.3f, 12.4f, 13.5f, 14.7f, 16};
    // Brightness at each distance R along one ray.
    template <class V> std::array<float, N> along(const V& o, const V& d, float t) const {
        std::array<float, N> out; float dark = 0, was = 0; for (int i = 0; i < N; i++) { const float h = here(o.x + d.x * R[i], o.y + d.y * R[i], o.z + d.z * R[i], t); if (i) dark += (h + was) * .5f * (R[i] - R[i - 1]) * loss(); was = h; out[i] = glow() * h * std::exp(-dark); } return out;
    }
};
