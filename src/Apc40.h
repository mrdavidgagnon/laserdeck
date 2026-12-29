// Original Akai APC40 (2009). Note / CC numbers and LED values are from Akai's
// "APC40 Communications Protocol rev 1". Not the mkII: that one has RGB pads
// and different numbers.
#pragma once
#include "Show.h"
#include <functional>
#include <map>

namespace deck {
class Apc40 {
public:
    using Msg = std::vector<unsigned char>;
    Show& show;
    std::function<void(const Msg&)> send = [](const Msg&) {};
    std::function<void()> onArm = [] {}, onStop = [] {}, onLineup = [] {};
    std::function<bool()> isArmed = [] { return false; }, isLineup = [] { return false; };
    bool shift = false, masterCaught = false;
    double now = 0;

    explicit Apc40(Show& s) : show(s) {}

    void connect() {     // "Alternate Ableton Live Mode": the host owns every LED, all buttons are momentary
        cache.clear(); masterCaught = false; shift = false; heldFlash.clear();
        for (auto& f : show.fxFlash) f = false;
        send({0xF0, 0x47, 0x7F, 0x73, 0x60, 0x00, 0x04, 0x42, 1, 0, 0, 0xF7});
        for (int i = 0; i < 8; i++) { cc(0, 0x18 + i, ringType(i)); cc(0, 0x38 + i, 2); }
    }
    // Unplugged mid-press: let go of anything that was being held.
    void disconnect() { for (auto& f : show.fxFlash) f = false; for (int i : heldFlash) show.release(i, true); heldFlash.clear(); shift = false; }

    void receive(const Msg& m) {
        if (m.size() < 3) return;
        const int type = m[0] & 0xF0, ch = m[0] & 0x0F, d1 = m[1], d2 = m[2];
        if (type == 0x90 && d2 > 0) button(ch, d1, true);
        else if (type == 0x80 || type == 0x90) button(ch, d1, false);
        else if (type == 0xB0) control(ch, d1, d2);
    }

    void refresh() {     // send only what changed
        for (int c = 0; c < COLS; c++) {
            for (int r = 0; r < ROWS; r++) {
                int i = Show::idx(show.page, r, c), v = 0;
                if (show.clips[i].used) v = show.pads[i].queued ? 2 : show.playing(i) ? 1 : show.pads[i].level > 0 ? 6 : 5;  // green blink / green / yellow blink / yellow
                led(c, 0x35 + r, v);
            }
            bool any = false; for (size_t i = c; i < show.pads.size(); i += COLS) any |= show.playing((int)i);
            led(c, 0x34, any);
            led(c, 0x32, show.fxOn[c]); led(c, 0x31, show.fxFlash[c]); led(c, 0x30, show.fxDouble[c]);
            led(c, 0x33, c < 4 ? show.laserOn[c] : show.laserMode == c - 4);
        }
        for (int i = 0; i < 5; i++) led(0, 0x52 + i, show.palette == i ? 1 : show.palette == i + 5 ? 2 : 0);
        led(0, 0x57, show.launch == LAUNCH_LAYER); led(0, 0x58, show.launch == LAUNCH_SOLO); led(0, 0x59, show.launch == LAUNCH_FLASH); led(0, 0x5A, show.quantize);
        led(0, 0x50, isLineup()); led(0, 0x3A, show.zoneMode != ZM_CLIP); led(0, 0x41, show.lock);
        for (int i = 0; i < 8; i++) {
            cc(0, 0x10 + i, (int)std::lround(show.tweak[i] * 127));
            cc(0, 0x30 + i, (int)std::lround((i < 4 ? show.laserLevel[i] : show.spread[i - 4]) * 127));
        }
    }

private:
    std::map<int, int> cache; std::vector<int> heldFlash;
    static int ringType(int i) { return i == TW_HUE ? 1 : (i == TW_WHITE || i == TW_WIDTH) ? 2 : 3; }
    void led(int ch, int note, int v) { int& c = cache.emplace(ch << 8 | note, -1).first->second; if (c != v) { c = v; send({(unsigned char)(0x90 | ch), (unsigned char)note, (unsigned char)v}); } }
    void cc(int ch, int n, int v) { int& c = cache.emplace(0x10000 | ch << 8 | n, -1).first->second; if (c != v) { c = v; send({(unsigned char)(0xB0 | ch), (unsigned char)n, (unsigned char)v}); } }

    void button(int ch, int n, bool on) {
        if (n == 0x62) { shift = on; return; }
        if (ch < 8 && n >= 0x35 && n <= 0x39) {
            int i = Show::idx(show.page, n - 0x35, ch);
            if (on) { bool fl = shift || show.launch == LAUNCH_FLASH; if (fl && show.clips[i].used) heldFlash.push_back(i); show.press(i, fl); }
            else for (size_t k = 0; k < heldFlash.size(); ) {  // also right if the page changed while holding
                if (heldFlash[k] % (ROWS * COLS) == i % (ROWS * COLS)) { show.release(heldFlash[k], true); heldFlash.erase(heldFlash.begin() + k); } else k++; }
            return;
        }
        if (ch < 8 && n == 0x31) { show.fxFlash[ch] = on; return; }
        if (!on) return;
        if (ch < 8) switch (n) {
            case 0x34: show.stopColumn(ch); return;
            case 0x32: show.fxOn[ch] = !show.fxOn[ch]; return;
            case 0x30: show.fxDouble[ch] = !show.fxDouble[ch]; return;
            case 0x33: if (ch < 4) show.laserOn[ch] = !show.laserOn[ch]; else show.laserMode = ch - 4; return;
        }
        if (n >= 0x52 && n <= 0x56) { show.palette = n - 0x52 + (shift ? 5 : 0); return; }
        switch (n) {
            case 0x51: show.stopAll(); break;
            case 0x57: show.launch = LAUNCH_LAYER; break;
            case 0x58: show.launch = LAUNCH_SOLO; break;
            case 0x59: show.launch = LAUNCH_FLASH; break;
            case 0x5A: show.quantize = !show.quantize; break;
            case 0x5B: show.blackout = !show.blackout; break;          // PLAY = blackout toggle
            case 0x5C: onStop(); break;                                // STOP = disarm, always, no shift
            case 0x5D: if (shift) onArm(); break;                      // SHIFT + RECORD = arm
            case 0x50: if (shift || isLineup()) onLineup(); break;     // SHIFT + MASTER = line-up
            case 0x5E: show.page = std::max(0, show.page - 1); break;
            case 0x5F: show.page = std::min(PAGES - 1, show.page + 1); break;
            case 0x61: show.setBpm(show.bpm / 2 >= 40 ? show.bpm / 2 : show.bpm); break;
            case 0x60: show.setBpm(show.bpm * 2 <= 220 ? show.bpm * 2 : show.bpm); break;
            case 0x63: if (shift) show.resync(); else show.tap(now); break;
            case 0x64: show.setBpm(show.bpm + 1); break;
            case 0x65: show.setBpm(show.bpm - 1); break;
            case 0x3A: show.zoneMode = (show.zoneMode + 1) % 3; break;  // CLIP/TRACK = each zone / across
            case 0x41: show.lock = !show.lock; break;                  // METRONOME = tempo lock
            case 0x3E: show.resetTweaks(); break;                      // DETAIL VIEW = reset knobs
        }
    }
    void control(int ch, int n, int v) {
        const float f = v / 127.f;
        if (n == 0x07 && ch < 8) show.fx[ch] = f;
        else if (n == 0x0E) {   // the master must first be brought to where the software is, so it can never jump up
            if (!masterCaught && f <= show.master + .04f) masterCaught = true;
            if (masterCaught) show.master = f;
        }
        else if (n == 0x0F) show.fade = f;
        else if (n >= 0x10 && n <= 0x17) { show.tweak[n - 0x10] = ringType(n - 0x10) == 3 && std::abs(v - 64) <= 2 ? .5f : f; }
        else if (n >= 0x30 && n <= 0x33) show.laserLevel[n - 0x30] = f;
        else if (n >= 0x34 && n <= 0x37) show.spread[n - 0x34] = f;
        else if (n == 0x2F) show.setBpm(show.bpm + .5f * (v < 0x40 ? v : v - 128));
        else if (n == 0x40 && v > 0) show.blackout = !show.blackout;   // footswitch 1
    }
};
} // namespace deck
