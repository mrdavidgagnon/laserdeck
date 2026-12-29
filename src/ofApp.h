#pragma once
#include "Fog.h"
#include "ofMain.h"
#include "Apc40.h"
#include "Library.h"
#include "MidiPort.h"
#include "Output.h"
#include "Touch.h"

class ofApp : public ofBaseApp {
public:
    void setup() override; void update() override; void draw() override; void exit() override;
    void keyPressed(int k) override; void keyReleased(int k) override;
    void mouseMoved(int x, int y) override; void mouseDragged(int x, int y, int b) override;
    void mousePressed(int x, int y, int b) override; void mouseReleased(int x, int y, int b) override;
    void mouseScrolled(int x, int y, float sx, float sy) override; void dragEvent(ofDragInfo d) override;
    std::string scriptPath; bool startFullscreen = false;

private:
    deck::Show show; deck::Apc40 apc{show}; MidiPort midi; deck::Output out; deck::Library lib; TouchInput touchIn;
    double lastT = 0;

    // Widgets live in a fixed 1600 x 900 space scaled to the window. Every finger
    // is its own pointer, and each pointer can hold a different control.
    struct Ptr { int id = -1; float x = 0, y = 0, px = 0, py = 0, sx = 0, sy = 0; bool down = false, pressed = false, released = false, right = false; std::string hot; };
    std::vector<Ptr> ptrs; float hx = -1, hy = -1;                          // hx, hy: mouse hover
    void pDown(int id, float x, float y, bool right = false); void pMove(int id, float x, float y); void pUp(int id);
    Ptr* hit(ofRectangle r, bool right = false); Ptr* held(const std::string& id); bool hover(ofRectangle r) const { return r.inside(hx, hy); }
    float S = 1, fontS = 0; std::map<int, ofTrueTypeFont> fonts; std::map<int, int> keyPad; std::map<std::string, double> lastTapAt;
    void text(const std::string& s, float x, float y, int size, ofColor c, int align = 0, float maxW = 0);
    bool button(ofRectangle r, const std::string& label, bool on, ofColor onCol, int size = 12);
    bool slider(const std::string& id, ofRectangle r, float& v, ofColor c, bool vertical = false, bool relative = false);
    void knob(const std::string& id, ofRectangle r, const std::string& label, float& v, float def, ofColor c, bool bipolar);

    Fog fog;
    ofFbo ui, room; double uiAt = -1; float uiCost = .01f; bool uiDrawn = false;  // the interface redraws slower than the lasers update
    void drawUi(); void topBar(); void clipGrid(); void knobs(); void faders(); void view3d(ofRectangle v); void laserPanel(); void clipPanel(); void filePanel(); void setupPages(); void pageDacs(); void pagePlace(); void pageZones(); void pageGalvo(); void fxPanel(); void laserPicker(float x, float y, float w); ofRectangle roomRect() const; void keyboard();
    void field(int L, ofRectangle f, float grab); void drawFrame(const deck::Frame& f, float cx, float cy, float w, float h, float bright);
    int tab = 0, editClip = 0, editFx = deck::FX_VWAVE, bigPage = 0; enum { PG_DACS, PG_PLACE, PG_ZONES, PG_GALVO }; bool big = false; deck::Clip clipboard; bool setupMode = false, typing = false;
    float yaw = 0, pitch = 4, dist = 15; struct Drag { int laser, zone, part; }; std::map<int, Drag> drags; std::map<int, int> padHeld;
    float fileScroll = 0; double quitAt = -10; int nextFree(int from) const; std::map<std::string, int> assignTo; void addFile(const deck::Library::Item& it, int pad); int imported = 0, failed = 0; std::string lastFail;

    bool dirty = false; float dirtyAt = 0; void touch() { dirty = true; dirtyAt = ofGetElapsedTimef(); }
    void save(); void load(); std::string stateSig() const; std::string lastSig;

    struct Step { double t; std::string cmd; }; std::vector<Step> script; size_t scriptAt = 0; int clickPending = 0; void runScript(); double maxGap = 0; int frames = 0; bool noUi = false;
};
