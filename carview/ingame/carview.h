// carview.h: the player's own saved car, turning in 3D in the My Garage window. Our own code (nocat.menu).
//
// How it works: one worker thread of ours (never the game's) builds the car's .ncar from the saved line and the player's
// own game files once (carbuild.h, low priority, kept in a cache folder), then draws it 30 times a second on a Direct3D 11
// device of its own (render\renderer: CarRender) and hands each picture to ViceHook with setTexturePixels. show() only
// draws that texture with drawImage, in ViceHook's overlay, the same layer as the rest of the menu: above the stage
// picture, under nothing, never in the game's back buffer, so frame generation never sees it and presentRegister isn't
// used. Every call below returns at once; none waits on the worker, the graphics card or a file.
//
//   carview::show(line, x, y, w, h, now)  every frame the window is open. x, y, w, h as drawImage takes them (0..1 of the
//                                         game window). True: the car was drawn this frame. False: draw the stock picture.
//   carview::hide()                       the window is shut: the device, the car and the thread go at once
//   carview::shutdown(ms)                 the menu unloads (unload handler: 2000; DllMain: 0): the worker stops
// A window that is not shown for half a second counts as shut, so a missing hide() never keeps the card busy.
// Nothing of ours runs or stays in video memory while the window is shut (a prepare() builds a file, nothing drawn).
#pragma once
#include <cstdint>
#include <string>

namespace carview {
// Paint: carview_paint.cpp (render\paint\cpp's carpaint.h when built with -DCARVIEW_WITH_PAINT). It colours the car's
// materials before its file is written and keeps what an .ncar has no room for (clearcoat, flake, glass, the underglow
// and rim lights) beside it as <file>.ncar.json. A <name>.materials.json beside a "file:" car is read too.
struct Setup {
    std::wstring gameFolder;   // holds game_scarlett_master.exe, levels.rpf and packs.rpf; empty: found from the game's module
    std::wstring cacheFolder;  // where the .ncar files are kept (made if missing), e.g. nocat\garage_cars
    std::wstring dataFolder;   // the menu's data folder: sticker_layouts.bin there gives the cars their window stickers (none without it)
    std::string materials;     // optional materials.json for every car (render\renderer\MATERIALS.md rules), UTF-8 path
    uint64_t cacheBytes = 256ull << 20;  // the folder is kept under this, the cars not shown for longest go first
};
void setup(const Setup& s);  // once, before the first show(); any thread

// The window. LINE: a saved line (vehicles_saved.ini's value, "slot.N=" may stay on), or "file:<path>" of a .ncar or
// .glb to draw as it is (tests). WINW, WINH: the game window's size in pixels, so the picture is made at the size it is
// seen (sharp at 1080p, 1440p, 4K and any menu size). OPACITY: the menu's fade.
bool show(const std::string& line, float x, float y, float w, float h, double now, float winW, float winH, float opacity = 1.f);
void prepare(const std::string& line);  // make that car's file now, nothing drawn (a car just saved); any thread
void hide();
void setSpin(bool on);  // turning, or (as it starts) one still picture a car: drawn once, then nothing until something changes

// WAITMS: how long to wait for the worker to end (never from DllMain: 0 there). The plugin's unload handler gives it
// 2000, so the DLL is unmapped by ViceHook as usual; a worker that outlives the wait holds the DLL until it ends.
void shutdown(int waitMs = 0);
std::string status();  // one line: what it does, sizes, graphics card time, video memory (for the log)

// ViceHook's calls, looked up in ViceHook.dll by default. A test sets its own.
struct Host {
    int (*createTextureFromPixels)(const uint32_t* bgra, int w, int h) = nullptr;
    int (*setTexturePixels)(int texture, const uint32_t* bgra, int w, int h) = nullptr;  // BOOL
    void (*drawImage)(int texture, float x, float y, float w, float h, float opacity) = nullptr;
    void (*logLine)(const char* utf8) = nullptr;
};
void setHost(const Host& h);

// Measured by the worker, for tests and the log.
struct Stats {
    int state = 0;          // 0 closed, 1 building/loading, 2 turning, 3 failed
    int width = 0, height = 0, passes = 0, fps = 0;
    float gpuMs = 0, drawMs = 0, handMs = 0;  // card time a picture; worker time for draw+readback; setTexturePixels
    float buildMs = 0, loadMs = 0;            // last .ncar build (0: from the cache) and upload+shadowing
    float ownVideoMb = 0;                     // what our device holds, counted from its resources
    uint64_t pictures = 0;
    const char* phase = "";  // what the worker is doing
    bool threadAlive = false;
};
Stats stats();
}  // namespace carview
