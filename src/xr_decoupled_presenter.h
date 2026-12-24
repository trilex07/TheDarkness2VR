#pragma once
// High-priority decoupled D3D11 OpenXR presenter device + shared fence + 3-slot stereo eye ring
// for Darkness2VR (RaptureVR / Crisol pattern).
// Zero GPU head-of-line blocking between the game's D3D9->D3D11 + DLAA context and 90 Hz OpenXR / TXRFG.
// Zero ABBA deadlock: `xrMultithread` belongs exclusively to `xrDevice` and is NEVER acquired across
// xrWaitFrame / xrBeginFrame / xrEndFrame / xrWaitSwapchainImage.

#include <Windows.h>
#include <d3d11.h>
#include <d3d11_4.h>
#include <dxgi.h>
#include <openxr/openxr.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>

namespace d2vr_xr {

using Microsoft::WRL::ComPtr;

// Pure state-machine tracking per ring slot (host-testable offline without D3D11).
struct SlotMetaState {
  std::uint64_t serial = 0;
  std::uint64_t fenceValue = 0;
  bool pending = false;
  bool reading = false;
};

template <std::size_t N>
inline int SelectWriteSlot(std::array<SlotMetaState, N>& ring) noexcept {
  int chosen = -1;
  std::uint64_t oldestSerial = UINT64_MAX;
  for (std::size_t i = 0; i < N; ++i) {
    const auto& s = ring[i];
    if (s.reading) continue;
    if (!s.pending) {
      chosen = static_cast<int>(i);
      break;
    }
    if (s.serial < oldestSerial) {
      oldestSerial = s.serial;
      chosen = static_cast<int>(i);
    }
  }
  if (chosen >= 0) {
    ring[static_cast<std::size_t>(chosen)].pending = false;
  }
  return chosen;
}

template <std::size_t N>
inline void ScanReadySlots(std::array<SlotMetaState, N>& ring, std::uint64_t completedFence,
                           std::uint64_t waitAfterSerial, int& bestReady, std::uint64_t& waitFenceVal) noexcept {
  bestReady = -1;
  waitFenceVal = UINT64_MAX;
  std::uint64_t bestSerial = 0;
  std::uint64_t earliestPendingSerial = UINT64_MAX;
  for (std::size_t i = 0; i < N; ++i) {
    const auto& s = ring[i];
    if (!s.pending || s.reading) continue;
    if (completedFence != UINT64_MAX && completedFence >= s.fenceValue) {
      if (s.serial >= bestSerial) {
        bestSerial = s.serial;
        bestReady = static_cast<int>(i);
      }
    } else if (s.serial > waitAfterSerial && s.serial < earliestPendingSerial) {
      earliestPendingSerial = s.serial;
      waitFenceVal = s.fenceValue;
    }
  }
  if (bestReady >= 0) {
    ring[static_cast<std::size_t>(bestReady)].reading = true;
    for (auto& s : ring) {
      if (s.serial <= bestSerial) s.pending = false;
    }
  }
}

// The layers kept for gap slots may only come from a frame whose eye images reached the swapchains.
// A fallback submission repeats the previous layers and must leave them untouched.
constexpr bool KeepsSubmittedLayers(bool endOk, bool copyOk, std::uint32_t layerCount) noexcept {
  return endOk && copyOk && layerCount > 0;
}

struct DecoupledSlot {
  ComPtr<ID3D11Texture2D> gameTex[2];
  ComPtr<ID3D11Texture2D> xrTex[2];
  SlotMetaState meta{};

  bool copyOk = false;
  bool cinema = false;
  bool in3DGameplay = false;
  bool txfgEligible = false;
  bool shouldRender = true;
  bool haveViews = false;
  bool renderTrackingValid = false;

  XrCompositionLayerProjectionView projViews[2]{};
  XrCompositionLayerQuad cinemaEyes[2]{};
  uint32_t cinemaCount = 0;
  XrCompositionLayerQuad extraQuads[6]{};
  uint32_t extraQuadCount = 0;
  bool hasSettingsQuad = false;
  std::uint64_t frameId = 0;
  LARGE_INTEGER entryQpc{};
};

struct DecoupledDevice {
  static constexpr std::size_t kSlots = 3;

  bool active = false;
  int gpuPriority = 0;
  HRESULT priorityHr = E_FAIL;

  ComPtr<ID3D11Device> gameDevice;
  ComPtr<ID3D11Device5> gameDev5;
  ComPtr<ID3D11DeviceContext> gameContext;
  ComPtr<ID3D11DeviceContext4> gameCtx4;

  ComPtr<ID3D11Device> xrDevice;
  ComPtr<ID3D11Device5> xrDev5;
  ComPtr<ID3D11DeviceContext> xrContext;
  ComPtr<ID3D11DeviceContext4> xrCtx4;
  ComPtr<ID3D11Multithread> xrMultithread;
  ComPtr<ID3DDeviceContextState> xrTxfgContextState;

  ComPtr<ID3D11Fence> gameFence;
  ComPtr<ID3D11Fence> xrFence;
  HANDLE fenceEvent = nullptr;
  HANDLE gameWaitEvent = nullptr;
  HANDLE presenterWake = nullptr;

  std::uint64_t nextFence = 0;
  std::uint64_t nextSerial = 0;
  UINT width = 0, height = 0;
  std::array<DecoupledSlot, kSlots> ring{};
  SRWLOCK lock = SRWLOCK_INIT;

  SRWLOCK frameLock = SRWLOCK_INIT;
  XrFrameState latestFrame{XR_TYPE_FRAME_STATE};
  bool haveLatestFrame = false;

  void Reset() noexcept {
    AcquireSRWLockExclusive(&lock);
    active = false;
    gpuPriority = 0;
    priorityHr = E_FAIL;
    for (auto& s : ring) s = DecoupledSlot{};
    width = height = 0;
    nextFence = nextSerial = 0;
    xrFence.Reset();
    gameFence.Reset();
    xrTxfgContextState.Reset();
    xrMultithread.Reset();
    xrCtx4.Reset();
    xrContext.Reset();
    xrDev5.Reset();
    xrDevice.Reset();
    gameCtx4.Reset();
    gameContext.Reset();
    gameDev5.Reset();
    gameDevice.Reset();
    if (fenceEvent) { CloseHandle(fenceEvent); fenceEvent = nullptr; }
    if (gameWaitEvent) { CloseHandle(gameWaitEvent); gameWaitEvent = nullptr; }
    if (presenterWake) { CloseHandle(presenterWake); presenterWake = nullptr; }
    ReleaseSRWLockExclusive(&lock);

    AcquireSRWLockExclusive(&frameLock);
    latestFrame = {XR_TYPE_FRAME_STATE};
    haveLatestFrame = false;
    ReleaseSRWLockExclusive(&frameLock);
  }

  bool Init(ID3D11Device* inGameDevice) noexcept {
    Reset();
    if (!inGameDevice) return false;
    gameDevice = inGameDevice;
    inGameDevice->GetImmediateContext(&gameContext);
    if (!gameContext) { Reset(); return false; }

    ComPtr<IDXGIDevice> gameDxgi;
    ComPtr<IDXGIAdapter> adapter;
    if (FAILED(gameDevice->QueryInterface(IID_PPV_ARGS(&gameDxgi))) ||
        FAILED(gameDxgi->GetAdapter(&adapter)) || !adapter) {
      Reset();
      return false;
    }
    const D3D_FEATURE_LEVEL fl = gameDevice->GetFeatureLevel();
    const HRESULT cr = D3D11CreateDevice(
        adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        &fl, 1, D3D11_SDK_VERSION, &xrDevice, nullptr, &xrContext);
    if (FAILED(cr) || !xrDevice || !xrContext) {
      Reset();
      return false;
    }
    ComPtr<IDXGIDevice> xrDxgi;
    if (SUCCEEDED(xrDevice->QueryInterface(IID_PPV_ARGS(&xrDxgi))) && xrDxgi) {
      priorityHr = xrDxgi->SetGPUThreadPriority(7);
      if (FAILED(xrDxgi->GetGPUThreadPriority(&gpuPriority))) gpuPriority = 0;
    }
    if (SUCCEEDED(xrDevice.As(&xrMultithread)) && xrMultithread) {
      xrMultithread->SetMultithreadProtected(TRUE);
    }
    ComPtr<ID3D11Device1> xrDev1;
    if (SUCCEEDED(xrDevice.As(&xrDev1)) && xrDev1) {
      (void)xrDev1->CreateDeviceContextState(0, &fl, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr,
                                             &xrTxfgContextState);
    }
    if (FAILED(gameDevice.As(&gameDev5)) || FAILED(gameContext.As(&gameCtx4)) ||
        FAILED(xrDevice.As(&xrDev5)) || FAILED(xrContext.As(&xrCtx4))) {
      Reset();
      return false;
    }
    if (FAILED(gameDev5->CreateFence(0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(&gameFence)))) {
      Reset();
      return false;
    }
    HANDLE hFence = nullptr;
    if (FAILED(gameFence->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &hFence)) || !hFence) {
      Reset();
      return false;
    }
    const HRESULT openHr = xrDev5->OpenSharedFence(hFence, IID_PPV_ARGS(&xrFence));
    CloseHandle(hFence);
    if (FAILED(openHr) || !xrFence) {
      Reset();
      return false;
    }
    fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    gameWaitEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    presenterWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!fenceEvent || !gameWaitEvent || !presenterWake) {
      Reset();
      return false;
    }
    active = true;
    return true;
  }

  bool EnsureRing(UINT w, UINT h) noexcept {
    if (!active || !w || !h || !gameDevice || !xrDevice) return false;
    if (width == w && height == h && ring[0].gameTex[0] && ring[0].xrTex[0]) return true;
    AcquireSRWLockExclusive(&lock);
    for (auto& s : ring) s = DecoupledSlot{};
    width = height = 0;
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w;
    d.Height = h;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    d.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
    bool ok = true;
    for (auto& s : ring) {
      for (int e = 0; e < 2 && ok; ++e) {
        if (FAILED(gameDevice->CreateTexture2D(&d, nullptr, &s.gameTex[e])) || !s.gameTex[e]) {
          ok = false;
          break;
        }
        ComPtr<IDXGIResource> res;
        HANDLE hShared = nullptr;
        if (FAILED(s.gameTex[e].As(&res)) || FAILED(res->GetSharedHandle(&hShared)) || !hShared ||
            FAILED(xrDevice->OpenSharedResource(hShared, IID_PPV_ARGS(&s.xrTex[e]))) || !s.xrTex[e]) {
          ok = false;
          break;
        }
      }
    }
    if (!ok) {
      for (auto& s : ring) s = DecoupledSlot{};
      ReleaseSRWLockExclusive(&lock);
      return false;
    }
    width = w;
    height = h;
    ReleaseSRWLockExclusive(&lock);
    return true;
  }

  void SetLatestFrame(const XrFrameState& fs) noexcept {
    AcquireSRWLockExclusive(&frameLock);
    latestFrame = fs;
    haveLatestFrame = true;
    ReleaseSRWLockExclusive(&frameLock);
  }

  bool LatestFrame(XrFrameState& out) noexcept {
    AcquireSRWLockShared(&frameLock);
    const bool ok = haveLatestFrame;
    if (ok) {
      out = latestFrame;
      if (out.predictedDisplayPeriod > 0) {
        out.predictedDisplayTime += out.predictedDisplayPeriod;
      }
    }
    ReleaseSRWLockShared(&frameLock);
    return ok;
  }

  // Limits game queue to <= 1 frame ahead of completion and returns a writable slot.
  int AcquireWriteSlot() noexcept {
    if (!active) return -1;
    if (nextFence >= 2 && gameFence && gameWaitEvent) {
      const std::uint64_t target = nextFence - 1;
      const std::uint64_t done = gameFence->GetCompletedValue();
      if (done != UINT64_MAX && done < target) {
        ResetEvent(gameWaitEvent);
        if (SUCCEEDED(gameFence->SetEventOnCompletion(target, gameWaitEvent))) {
          (void)WaitForSingleObject(gameWaitEvent, 30);
        }
      }
    }
    std::array<SlotMetaState, kSlots> metaCopy{};
    AcquireSRWLockExclusive(&lock);
    for (std::size_t i = 0; i < kSlots; ++i) metaCopy[i] = ring[i].meta;
    const int chosen = SelectWriteSlot(metaCopy);
    if (chosen >= 0) ring[static_cast<std::size_t>(chosen)].meta = metaCopy[static_cast<std::size_t>(chosen)];
    ReleaseSRWLockExclusive(&lock);
    return chosen;
  }

  std::uint64_t SignalGameAndFlush() noexcept {
    if (!active || !gameCtx4 || !gameFence) return 0;
    const std::uint64_t val = ++nextFence;
    if (FAILED(gameCtx4->Signal(gameFence.Get(), val))) return 0;
    gameContext->Flush();
    return val;
  }

  void PublishSlot(int idx, std::uint64_t fenceVal) noexcept {
    if (idx < 0 || idx >= static_cast<int>(kSlots)) return;
    AcquireSRWLockExclusive(&lock);
    auto& m = ring[static_cast<std::size_t>(idx)].meta;
    m.serial = ++nextSerial;
    m.fenceValue = fenceVal;
    m.pending = true;
    ReleaseSRWLockExclusive(&lock);
    if (presenterWake) SetEvent(presenterWake);
  }

  int PromoteReadySlot(std::uint64_t waitAfterSerial, DWORD waitMs) noexcept {
    if (!active || !xrFence) return -1;
    auto scan = [&](int& bestReady, std::uint64_t& waitFenceVal) {
      const std::uint64_t completed = xrFence->GetCompletedValue();
      std::array<SlotMetaState, kSlots> metaCopy{};
      AcquireSRWLockExclusive(&lock);
      for (std::size_t i = 0; i < kSlots; ++i) metaCopy[i] = ring[i].meta;
      ScanReadySlots(metaCopy, completed, waitAfterSerial, bestReady, waitFenceVal);
      for (std::size_t i = 0; i < kSlots; ++i) ring[i].meta = metaCopy[i];
      ReleaseSRWLockExclusive(&lock);
    };

    int bestReady = -1;
    std::uint64_t waitFenceVal = UINT64_MAX;
    scan(bestReady, waitFenceVal);
    if (bestReady < 0 && waitMs > 0 && waitFenceVal != UINT64_MAX && fenceEvent) {
      ResetEvent(fenceEvent);
      if (SUCCEEDED(xrFence->SetEventOnCompletion(waitFenceVal, fenceEvent))) {
        (void)WaitForSingleObject(fenceEvent, waitMs);
      }
      scan(bestReady, waitFenceVal);
    }
    return bestReady;
  }

  void FinishReadingSlot(int idx) noexcept {
    if (idx < 0 || idx >= static_cast<int>(kSlots)) return;
    AcquireSRWLockExclusive(&lock);
    ring[static_cast<std::size_t>(idx)].meta.reading = false;
    ReleaseSRWLockExclusive(&lock);
  }
};

}  // namespace d2vr_xr
