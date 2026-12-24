#include "../src/xr_decoupled_presenter.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {

int g_checks = 0;

void Check(bool ok, const char* what) {
  ++g_checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    std::exit(1);
  }
}

}  // namespace

int main() {
  using d2vr_xr::SlotMetaState;
  using d2vr_xr::SelectWriteSlot;
  using d2vr_xr::ScanReadySlots;

  std::array<SlotMetaState, 3> ring{};
  Check(SelectWriteSlot(ring) == 0, "fresh slot 0");
  ring[0] = {1, 10, true, false};
  Check(SelectWriteSlot(ring) == 1, "fresh slot 1");
  ring[1] = {2, 20, true, false};
  Check(SelectWriteSlot(ring) == 2, "fresh slot 2");
  ring[2] = {3, 30, true, false};

  // Full ring without reading overwrites oldest pending (slot 0, serial 1).
  Check(SelectWriteSlot(ring) == 0, "overwrites oldest pending");
  ring[0] = {4, 40, true, false};

  // Before GPU fence reaches 20, nothing is promoted; earliest pending wait fence is 20.
  int ready = -1;
  std::uint64_t waitFence = UINT64_MAX;
  ScanReadySlots(ring, /*completedFence=*/10, /*waitAfterSerial=*/0, ready, waitFence);
  Check(ready == -1 && waitFence == 20, "waits on earliest in-flight fence");

  // Once fence reaches 30, promote newest completed slot (serial 3 in slot 2).
  ScanReadySlots(ring, /*completedFence=*/30, /*waitAfterSerial=*/0, ready, waitFence);
  Check(ready == 2 && ring[2].reading && !ring[2].pending, "promotes newest completed slot");
  Check(!ring[1].pending, "clears older pending serial <= promoted");
  Check(ring[0].pending && ring[0].serial == 4, "keeps newer in-flight pending");

  // While slot 2 is reading, write never overwrites slot 2.
  ring[1] = {5, 50, true, false};
  const int w = SelectWriteSlot(ring);
  Check(w == 0 || w == 1, "write skips reading slot");

  // Layers kept for gap slots: a swapchain wait timeout submits the fallback and must not replace them.
  using d2vr_xr::KeepsSubmittedLayers;
  Check(KeepsSubmittedLayers(true, true, 1), "keeps a completed native frame");
  Check(!KeepsSubmittedLayers(true, false, 1), "fallback leaves the last native layers");
  Check(!KeepsSubmittedLayers(false, true, 1), "rejected xrEndFrame leaves the last native layers");
  Check(!KeepsSubmittedLayers(true, true, 0), "empty submission leaves the last native layers");

  // Host latest-frame storage helper test (without D3D11 device).
  d2vr_xr::DecoupledDevice dev;
  XrFrameState fs{XR_TYPE_FRAME_STATE};
  Check(!dev.LatestFrame(fs), "LatestFrame false before SetLatestFrame");
  fs.predictedDisplayTime = 100'000'000;
  fs.predictedDisplayPeriod = 11'111'111;
  fs.shouldRender = XR_TRUE;
  dev.SetLatestFrame(fs);
  XrFrameState out{XR_TYPE_FRAME_STATE};
  Check(dev.LatestFrame(out), "LatestFrame succeeds after SetLatestFrame");
  Check(out.predictedDisplayTime == 111'111'111 && out.shouldRender == XR_TRUE,
        "LatestFrame advances display time by 1 period");

  std::printf("PASS test_xr_decoupled_presenter checks=%d\n", g_checks);
  return 0;
}
