// The FX bank. An FX is a type plus settings; eight of them sit on the faders.
#pragma once
#include "Core.h"

namespace deck {
constexpr int SLOTS = 8, BANK = 40;
enum FxType { FX_STROBE, FX_CHASE, FX_BEATFADE, FX_DIM, FX_SPIN, FX_ROCK, FX_VWAVE, FX_HWAVE, FX_RIPPLE, FX_PULSE, FX_BREATHE, FX_SCALE, FX_WANDER, FX_JUMP, FX_SHAKE,
              FX_SWAY, FX_BOUNCE, FX_CIRCLE, FX_SQUASH, FX_TURN, FX_RAINBOW, FX_HUESTEP, FX_WHITEHIT, FX_CHOP, FX_MIRROR,
              FX_UPDOWN, FX_SCROLLV, FX_SCROLLH, FX_ZOOM, FX_LEVELS, FX_COMET, FX_HUECYCLE, FX_TYPES };
struct FxInfo { const char* name; const char* help; bool rate, detail; };
inline const FxInfo& fxInfo(int t) {
    static const FxInfo n[] = {
        {"Strobe", "Flashes. Higher fader = faster", true, false}, {"Chase", "Brightness runs from zone to zone", true, false}, {"Beat fade", "Bright on the beat, then fades", true, false}, {"Dim", "Turns the light down", false, false},
        {"Spin", "Keeps rotating. Higher fader = faster", true, false}, {"Rock", "Rotates back and forth", true, false}, {"V wave", "Bends the picture up and down", true, true}, {"H wave", "Bends the picture side to side", true, true},
        {"Ripple", "Rings travel out from the middle", true, true}, {"Pulse", "Snaps small on the beat, then grows", true, false}, {"Breathe", "Slowly shrinks and grows", true, false}, {"Scale", "Shrinks the picture and holds it", false, false},
        {"Wander", "Drifts about at random", true, false}, {"Jump", "Jumps to a random place on the beat", true, false}, {"Shake", "Small fast random movement", true, false}, {"Sway", "Moves left and right", true, false},
        {"Bounce", "Bounces upward", true, false}, {"Circle", "Moves around in a circle", true, false}, {"Squash", "Squeezes the width", true, false}, {"Turn", "Turns around like a sign on a pole", true, false},
        {"Rainbow", "Colours run across the picture", true, true}, {"Hue step", "Changes colour on the beat", true, false}, {"White hit", "Flashes white on the beat", true, false}, {"Chop", "Cuts lines into moving dashes", true, true}, {"Mirror", "Adds a mirrored copy", false, false},
        {"Up down", "Moves up and down", true, false}, {"Scroll up", "Keeps scrolling. Higher = faster", true, false}, {"Scroll side", "Keeps scrolling. Higher = faster", true, false}, {"Zoom", "Keeps flying outward. Higher = faster", true, false},
        {"Levels", "Heights dance across the picture", true, true}, {"Comet", "Light runs along each line", true, false}, {"Hue cycle", "Colours keep changing. Higher = faster", true, false}};
    return n[t < 0 || t >= FX_TYPES ? 0 : t];
}
// These keep going for as long as the fader is up, and the fader sets how fast.
inline bool fxRuns(int t) { return t == FX_SPIN || t == FX_SCROLLV || t == FX_SCROLLH || t == FX_ZOOM || t == FX_HUECYCLE; }
struct FxDef {
    int type = 0; std::string name;
    float rate = 1;         // cycles per beat
    float depth = 1;        // what the fader reaches at the top
    float offset = 0;       // how far each zone lags the one before it, in cycles
    float detail = 1.5f;    // waves, dashes or colour bands across the picture
    bool reverse = false;
};
inline const float* fxRates() { static const float r[] = {.0625f, .125f, .25f, .5f, 1, 2, 4}; return r; }
inline const char* fxRateName(int i) { static const char* n[] = {"16 beats", "8 beats", "4 beats", "2 beats", "1 beat", "1/2 beat", "1/4 beat"}; return n[i]; }
inline int fxRateIndex(float r) { int b = 0; for (int i = 0; i < 7; i++) if (std::fabs(fxRates()[i] - r) < std::fabs(fxRates()[b] - r)) b = i; return b; }
inline FxDef mkFx(int type, float rate, float depth = 1, float offset = 0, float detail = 1.5f, bool rev = false, const char* name = nullptr) { FxDef f; f.type = type; f.name = name ? name : fxInfo(type).name; f.rate = rate; f.depth = depth; f.offset = offset; f.detail = detail; f.reverse = rev; return f; }
inline std::vector<FxDef> factoryFx() {
    return {mkFx(FX_STROBE, 1), mkFx(FX_CHASE, .5f), mkFx(FX_BEATFADE, 1), mkFx(FX_DIM, 1), mkFx(FX_SPIN, .25f), mkFx(FX_ROCK, .25f, .5f), mkFx(FX_VWAVE, .5f), mkFx(FX_HWAVE, .5f),
            mkFx(FX_RIPPLE, .5f), mkFx(FX_PULSE, 1), mkFx(FX_BREATHE, .25f), mkFx(FX_SCALE, 1), mkFx(FX_WANDER, .5f, 1, .37f), mkFx(FX_JUMP, 1, 1, .37f), mkFx(FX_SHAKE, 1, 1, .37f), mkFx(FX_SWAY, .25f),
            mkFx(FX_BOUNCE, 1), mkFx(FX_CIRCLE, .25f), mkFx(FX_SQUASH, .5f), mkFx(FX_TURN, .25f), mkFx(FX_RAINBOW, .25f, 1, 0, .5f), mkFx(FX_HUESTEP, 1), mkFx(FX_WHITEHIT, 1), mkFx(FX_CHOP, .5f, 1, 0, 6),
            mkFx(FX_MIRROR, 1), mkFx(FX_SPIN, .25f, 1, 0, 1, true, "Spin back"), mkFx(FX_VWAVE, .5f, 1, .25f, 1, false, "Wave roll"), mkFx(FX_VWAVE, 2, .4f, 0, 4, false, "Shiver"), mkFx(FX_CIRCLE, .5f, .5f, .25f, 1, false, "Orbit"), mkFx(FX_BREATHE, .25f, 1, .25f, 1, false, "Breathe roll"),
            mkFx(FX_CHASE, 1, 1, 0, 1, true, "Chase back"), mkFx(FX_SWAY, .125f, .6f, .5f, 1, false, "Cross sway"),
            mkFx(FX_UPDOWN, .25f), mkFx(FX_SCROLLV, .25f), mkFx(FX_SCROLLH, .25f), mkFx(FX_ZOOM, .25f), mkFx(FX_ZOOM, .25f, 1, 0, 1, true, "Zoom in"), mkFx(FX_LEVELS, .5f), mkFx(FX_COMET, .5f), mkFx(FX_HUECYCLE, .125f)};
}
constexpr int FACTORY_SLOTS[SLOTS] = {0, 4, 32, 6, 33, 12, 11, 20};      // strobe, spin, up down, V wave, scroll up, wander, scale, rainbow
inline float noise1(float t, int seed) { int i = (int)std::floor(t); float f = t - i; f = f * f * (3 - 2 * f); return lerpf(hash1(i * 7 + seed * 131), hash1((i + 1) * 7 + seed * 131), f) * 2 - 1; }
} // namespace deck
