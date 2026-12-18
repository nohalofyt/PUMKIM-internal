#pragma once
#include <Windows.h>
#include <d3d11.h>
#include <cstdint>
#include <functional>

namespace pumkim::hooks {

using PresentFn = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT);
using ResizeBuffersFn = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using WndProcFn = LRESULT(CALLBACK*)(HWND, UINT, WPARAM, LPARAM);

bool Init();
void Shutdown();

HWND GetGameWindow();
ID3D11Device* GetDevice();
ID3D11DeviceContext* GetContext();

} // namespace pumkim::hooks
