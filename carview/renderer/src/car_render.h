// Draws a car from a .glb on a turntable, off screen, into a picture with a transparent background.
// It has a Direct3D 11 device of its own: nothing is shared with the game's device, queue or frame, so nothing here can
// break them. Use one CarRender from one thread (a worker, not the game's).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct CarLight {  // the game's look: a sun and a sky. The same in the menu and in the calibration view
    // The game's midday light, fitted to its own pictures of the saved cars (cal/ref_fit_env.txt: the stanced cars in their real surroundings; the sun's direction from
    // the cars' shadows, test/sunfit.py; strengths and colours by CIELAB delta E, test/refs.py): on stage B only the
    // backdrop and the floor are ours, the light on the car is the game's.
    float sunAzimuth = 35.4f, sunElevation = 62.4f;  // degrees; azimuth 0 is behind the camera, 90 to its right (as the sun in the surroundings)
    float sun = 3.28f, sky = 1.56f;               // strengths (sky: of the surroundings' picture)
    float sunColour[3] = {1.10f, 0.98f, 0.72f};   // midday in the game: warm
    float skyTint[3] = {1.15f, 0.99f, 0.94f};     // the day's colour (fitted to the game's pictures by CIELAB delta E)
    float exposure = 0.77f;
    float ground[3] = {0.035f, 0.03f, 0.05f};     // the stage's floor, linear (dark, a little purple): the car sees it below the horizon and is lit by it from below
    float reflectGround[3] = {0.26f, 0.26f, 0.25f};  // the ground as reflections see it (neutral, as bright as the game's); negative: `ground`
    float metalGround[3] = {-1, -1, -1};          // what metal sees below the horizon, if not that (negative)
    float floorShadow = 0.7f;                     // how dark the sun's shadow is on the floor
    float aureole = 0, aureoleSharpness = 16, aureoleFrom = 0.15f, aureoleFull = 0.45f;  // the bright sky round the sun in rough reflections (the place's picture clips it): strength, sharpness, roughness where it starts and is full
    float glint = 0.3f;                            // how much of the sun's highlight glows (the game blooms its glints); 0: none
    float stageStrip = 0.6f;                      // on the stage: a soft neutral strip round the horizon in the reflections (linear brightness)
    float rim = 0;                                // a soft light from high behind the car: not in the game, so off
    float reflections = 1.23f;                    // how bright the surroundings are in reflections
};

struct CarRenderOptions {
    int width = 1280, height = 720;
    bool software = false;              // draw on the CPU (WARP) instead of the graphics card
    bool lightTurnsWithCar = true;      // on the stage: the sun and the surroundings turn with the car (the camera walks round it)
    bool measure = false;               // N.V, N.H, N.L as the picture's colours (test/flipramp.py)
    bool floorOnly = false;             // the floor and the car's shadow on it, no car (to find the sun of a game picture)
    int passes = 4;                     // 4, 2 or 1: how many times the car is drawn for one picture (16, 8 or 4 edge samples)
    int bakeBite = 8;                   // the shadowing's directions (256) between waits for the card: 4 lets the game's frames in between
                                        // (each wait can last a game frame: about 64 of them); 32 or 256 when the game doesn't draw (8 or 1 waits)
    const void* adapterLuid = nullptr;  // LUID* of the card to use (the game's), else the fastest one
    // Reflections and the sky's light from a real place: "game" (built in: the game's surroundings at midday, environment.inl),
    // a cube file of test/envcube.py ("ENV1", face size, 6 faces of RGBA16F, +x -x +y -y +z -z in the world's frame), or
    // empty: the made-up sky. Its brightness times light.sky and skyTint
    std::string environment = "game";
    CarLight light;
    // A camera of the game's instead of the turntable's: world to camera, row by row, in the .glb's own frame (camera
    // looking down -z), and the focal length in pixels at `width`. The car stands still in it.
    float view[16] = {};
    float focal = 0;
    float floorAt = 0.80f;  // the turntable's middle, as a part of the picture's height from the top
};

class CarRender {
public:
    CarRender();
    ~CarRender();
    bool start(const CarRenderOptions& options);                                   // the device, shaders and studio, once
    bool load(const std::string& glbPath, const std::string& materialsPath = "");  // replaces the car; materials: see MATERIALS.md
    // One picture: TURN is 0..1 of a full turn, OUT takes width * height premultiplied BGRA pixels, the layout
    // createTextureFromPixels and setTexturePixels take. False when the device was lost: start again.
    bool draw(float turn, uint32_t* out);
    void setPasses(int passes);          // from the next picture on
    bool resize(int width, int height);  // the same shape as before, for a lighter picture
    void rest();                         // gives back the car's and the picture's memory; resize() and load() bring them back
    float gpuMs() const;         // the graphics card's time for the last picture
    float videoMb() const;       // video memory this process holds on that card (the game's too, inside the game)
    const std::string& error() const;
    const std::string& info() const;  // sizes and times of the last load
    // The baked shadowing (what each vertex and the floor see of the studio) kept with the car's file: shadowing() after a load
    // gives it as bytes, useShadowing() before the next load of the same car takes them instead of baking (bytes that don't fit: bake).
    bool shadowing(std::vector<uint8_t>* out);
    void useShadowing(std::vector<uint8_t> saved);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

void carPause(double ms);  // a sleep that is right to about half a millisecond, where Sleep(1) can take 15
