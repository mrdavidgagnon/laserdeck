// Finds the APC40 on USB, reconnects by itself, never throws.
#pragma once
#include "ofMain.h"
#include "../libs/rtmidi/RtMidi.h"

class MidiPort {
public:
    std::string status = "APC40 not connected";
    bool connected = false;
    std::function<void()> onConnect = [] {}, onDisconnect = [] {};

    void update(std::function<void(const std::vector<unsigned char>&)> handler) {
        const float t = ofGetElapsedTimef();
        if (t - lastScan > 1.5f) { lastScan = t; scan(); }
        if (!connected) return;
        try { std::vector<unsigned char> m; for (int i = 0; i < 2000; i++) { in->getMessage(&m); if (m.empty()) break; handler(m); } }
        catch (RtMidiError&) { drop(); }
    }
    void send(const std::vector<unsigned char>& m) {
        if (!connected) return;
        try { out->sendMessage(&m); } catch (RtMidiError&) { drop(); }
    }
    void close() { drop(); }

private:
    std::unique_ptr<RtMidiIn> in; std::unique_ptr<RtMidiOut> out; float lastScan = -10;
    static void quiet(RtMidiError::Type, const std::string&, void*) {}
    static int find(RtMidi& m, bool& mk2) {
        for (unsigned i = 0; i < m.getPortCount(); i++) {
            std::string n = ofToLower(m.getPortName(i));
            if (!ofIsStringInString(n, "apc40")) continue;
            if (ofIsStringInString(n, "mk")) { mk2 = true; continue; }
            return (int)i;
        }
        return -1;
    }
    void scan() {
        bool mk2 = false;
        try {
            RtMidiIn probeIn(RtMidi::UNSPECIFIED, "LaserDeck scan"); RtMidiOut probeOut(RtMidi::UNSPECIFIED, "LaserDeck scan");
            probeIn.setErrorCallback(quiet); probeOut.setErrorCallback(quiet);
            int i = find(probeIn, mk2), o = find(probeOut, mk2);
            if (connected && (i < 0 || o < 0)) drop();
            if (!connected && i >= 0 && o >= 0) {
                in = std::make_unique<RtMidiIn>(RtMidi::UNSPECIFIED, "LaserDeck", 1024); out = std::make_unique<RtMidiOut>(RtMidi::UNSPECIFIED, "LaserDeck");
                in->openPort(i, "LaserDeck in"); out->openPort(o, "LaserDeck out"); in->ignoreTypes(true, true, true);
                connected = true; status = "APC40 connected"; onConnect();
            } else if (!connected) status = mk2 ? "APC40 mkII found: this build is for the original" : "APC40 not connected";
        } catch (RtMidiError& e) { if (connected) drop(); status = "MIDI unavailable"; }
    }
    void drop() { bool was = connected; connected = false; in.reset(); out.reset(); status = "APC40 not connected"; if (was) onDisconnect(); }
};
