// The metal saucer around "Fly a UFO" (ported_flight_saucer.inl), and the lab's checks of the Flying Car's and the UFO's flights, flown by
// a script and judged by the numbers the game gives: those are flightmath.h, extras_vehicle.cpp and extras_fun.cpp. Credits: licenses/ported/flight.txt.
#define WIDL_EXPLICIT_AGGREGATE_RETURNS  // as Microsoft's compiler returns a struct from a COM method
#include "kerosene.h"
#include "seh.h"
#include "ported_flight.h"
#include "flightmath.h"
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
extern HMODULE g_module;  // main.cpp
namespace nocat::ported_snow { bool isOn(); namespace snow_render { bool idle() noexcept; } }
namespace nocat::ported_flight {
#include "ported_flight_saucer.inl"
void install() { util::onPluginUnload(&saucerLetGo); }
void tick(double now) { if (now - g_asked < 6.0 || !saucer_render::idle()) saucerTick(now); }
void off() { g_asked = -100; saucer_render::set_shown(false); }  // Turn Everything Off: the UFO itself goes, and this with it; the hooks a moment later
bool pictureIdle() { return saucer_render::idle(); }  // Real Snow waits for it (ported_snow.cpp)
}  // namespace nocat::ported_flight
