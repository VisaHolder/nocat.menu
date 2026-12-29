// carview_render.cpp: the renderer's car_render.cpp and car_preview's pause, compiled unchanged, with d3d11.dll and
// dxgi.dll looked up when the window first opens instead of linked: the menu's link line stays as it is, and a
// system without them gives a plain "no device" (the stock picture) instead of a plugin that doesn't load.
// Needs -I to render\renderer\src.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>

namespace {
HMODULE systemDll(const wchar_t* name) { return LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); }
HRESULT WINAPI cvD3D11CreateDevice(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE s, UINT f, const D3D_FEATURE_LEVEL* l, UINT n, UINT v, ID3D11Device** d, D3D_FEATURE_LEVEL* got, ID3D11DeviceContext** c) {
    using Fn = HRESULT(WINAPI*)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT, ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
    static const Fn fn = [] { const HMODULE m = systemDll(L"d3d11.dll"); return m ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m, "D3D11CreateDevice"))) : nullptr; }();
    return fn ? fn(a, t, s, f, l, n, v, d, got, c) : E_NOINTERFACE;
}
HRESULT WINAPI cvCreateDXGIFactory1(REFIID id, void** out) {
    using Fn = HRESULT(WINAPI*)(REFIID, void**);
    static const Fn fn = [] { const HMODULE m = systemDll(L"dxgi.dll"); return m ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m, "CreateDXGIFactory1"))) : nullptr; }();
    return fn ? fn(id, out) : E_NOINTERFACE;
}
}  // namespace
#define D3D11CreateDevice cvD3D11CreateDevice
#define CreateDXGIFactory1 cvCreateDXGIFactory1
#include "car_render.cpp"
