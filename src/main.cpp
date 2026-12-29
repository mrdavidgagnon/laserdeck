#include "ofApp.h"
int main(int argc, char** argv) {
    ofGLFWWindowSettings s; s.setSize(1600, 900); s.title = "LaserDeck"; s.numSamples = 0;
    auto w = ofCreateWindow(s); auto app = std::make_shared<ofApp>();
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; if (a == "--script" && i + 1 < argc) app->scriptPath = argv[++i]; if (a == "--fullscreen") app->startFullscreen = true; }
    ofRunApp(w, app); return ofRunMainLoop();
}
