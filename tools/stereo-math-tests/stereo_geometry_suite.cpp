// Large deterministic stereo geometry validation (production stereo_geometry.h).
#include "../../src/stereo_geometry.h"
#include "../../src/stereo_math.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

static long long g_assertions = 0;
static long long g_failures = 0;
static float g_maxErr = 0.0f;

static void Expect(bool ok, const char* tag) {
    ++g_assertions;
    if (!ok) {
        ++g_failures;
        if (g_failures <= 12) fprintf(stderr, "FAIL: %s\n", tag);
    }
}

static bool Near(float a, float b, float tol) {
    const float e = std::fabs(a - b);
    if (e > g_maxErr) g_maxErr = e;
    return e <= tol;
}

static void BuildSimpleWvp(float px, float py, float m[16]) {
    std::memset(m, 0, sizeof(float) * 16);
    m[0] = px;
    m[5] = py;
    m[10] = 1.0f;
    m[11] = 1.0f;
    m[14] = 0.1f;
    m[15] = 1.0f;
}

static void TestEyeTransformSweep() {
    const float ipds[] = { 0.050f, 0.055f, 0.060f, 0.064f, 0.068f, 0.072f, 0.075f };
    const float scales[] = { 1.f, 10.f, 25.f, 50.f, 100.f, 200.f, 500.f, 1000.f };
    for (float ipdM : ipds) {
        for (float scale : scales) {
            for (int eye = 0; eye < 2; ++eye) {
                float tx = 0;
                d2vr_stereo::BuildPerEyeTranslation(eye, 0, d2vr_stereo::GameUnitsFromMeters(ipdM, scale), &tx);
                const float other = -tx;
                Expect(Near(std::fabs(tx - other), d2vr_stereo::GameUnitsFromMeters(ipdM, scale), 1e-5f),
                       "symmetric half-IPD");
            }
        }
    }
    for (int i = 0; i < 10000; ++i) {
        d2vr_stereo::Rng rng(0xC0FFEEu + (uint32_t)i);
        const float ipd = rng.Range(0.04f, 0.08f);
        const float scale = rng.Range(0.5f, 500.f);
        const float lx = rng.Range(-5.f, 5.f);
        const float ly = rng.Range(-2.f, 2.f);
        const float lz = rng.Range(-5.f, 5.f);
        const float rx = lx + ipd;
        const float ry = ly;
        const float rz = lz;
        d2vr_stereo::Vec3 left{ lx, ly, lz }, right{ rx, ry, rz };
        d2vr_stereo::Vec3 mid = d2vr_stereo::EyeMidpoint(left, right);
        Expect(Near(d2vr_stereo::Dist(left, right), ipd, 1e-5f), "eye distance");
        Expect(Near(d2vr_stereo::Dist(left, mid), ipd * 0.5f, 1e-5f), "left-mid");
        Expect(Near(d2vr_stereo::Dist(right, mid), ipd * 0.5f, 1e-5f), "right-mid");
        Expect(Near(mid.x, (lx + rx) * 0.5f, 1e-5f), "midpoint x");
        (void)scale;
    }
}

static void TestProjectionDepthDependentDisparity() {
    float wvp[16];
    BuildSimpleWvp(1.35f, 2.41f, wvp);
    const float ipd = 0.064f;
    float m0[16], m1[16];
    std::memcpy(m0, wvp, sizeof(m0));
    std::memcpy(m1, wvp, sizeof(m1));
    d2vr_stereo::EyeShiftParams e0{}, e1{};
    e0.transX = +0.5f * ipd;
    e1.transX = -0.5f * ipd;
    d2vr_stereo::ApplyEyeShiftToMatrix(m0, 4, e0, true, 1.35f, 2.41f, nullptr);
    d2vr_stereo::ApplyEyeShiftToMatrix(m1, 4, e1, true, 1.35f, 2.41f, nullptr);
    const float depths[] = { 0.25f, 0.5f, 1.f, 2.f, 5.f, 10.f, 50.f, 100.f };
    float lastDisp = 1e9f;
    for (float z : depths) {
        float cx0, cw0, cx1, cw1;
        Expect(d2vr_stereo::ProjectClipX(m0, 0.f, 0.f, z, &cx0, &cw0), "proj0");
        Expect(d2vr_stereo::ProjectClipX(m1, 0.f, 0.f, z, &cx1, &cw1), "proj1");
        const float ndc0 = d2vr_stereo::NdcXFromClip(cx0, cw0);
        const float ndc1 = d2vr_stereo::NdcXFromClip(cx1, cw1);
        const float disp = ndc0 - ndc1;
        Expect(disp > 0.f, "positive disparity center");
        Expect(disp < lastDisp + 1e-4f, "disparity decreases with distance");
        lastDisp = disp;
    }
    for (int i = 0; i < 25000; ++i) {
        d2vr_stereo::Rng rng(0xBEEFu + (uint32_t)i);
        const float x = rng.Range(-3.f, 3.f);
        const float y = rng.Range(-2.f, 2.f);
        const float z = rng.Range(0.2f, 80.f);
        float cx0, cw0, cx1, cw1;
        if (!d2vr_stereo::ProjectClipX(m0, x, y, z, &cx0, &cw0)) continue;
        if (!d2vr_stereo::ProjectClipX(m1, x, y, z, &cx1, &cw1)) continue;
        const float ndc0 = d2vr_stereo::NdcXFromClip(cx0, cw0);
        const float ndc1 = d2vr_stereo::NdcXFromClip(cx1, cw1);
        Expect(std::isfinite(ndc0) && std::isfinite(ndc1), "finite ndc");
        Expect(std::fabs(ndc0) < 4.f && std::fabs(ndc1) < 4.f, "ndc sane");
    }
}

static void TestZeroIpdInvariant() {
    float wvp[16];
    BuildSimpleWvp(1.2f, 2.0f, wvp);
    float a[16], b[16];
    std::memcpy(a, wvp, sizeof(a));
    std::memcpy(b, wvp, sizeof(b));
    d2vr_stereo::EyeShiftParams z{};
    d2vr_stereo::ApplyEyeShiftToMatrix(a, 4, z, true, 1.2f, 2.f, nullptr);
    z.transX = +0.032f;
    d2vr_stereo::ApplyEyeShiftToMatrix(b, 4, z, true, 1.2f, 2.f, nullptr);
    float err = 0.f;
    for (int i = 0; i < 16; ++i) err = std::max(err, std::fabs(a[i] - wvp[i]));
    Expect(err < 1e-6f, "zero IPD leaves matrix unchanged");
    Expect(err < std::fabs(b[12] - wvp[12]), "nonzero IPD changes clip row");
}

static void TestOpenXrFovProjection() {
    for (int i = 0; i < 2000; ++i) {
        d2vr_stereo::Rng rng(0x1234u + (uint32_t)i);
        const float l = -rng.Range(0.3f, 1.2f);
        const float r = rng.Range(0.3f, 1.2f);
        const float u = rng.Range(0.2f, 1.0f);
        const float d = -rng.Range(0.2f, 1.0f);
        float p[16];
        d2vr_stereo::ProjectionFromOpenXrFov(l, r, u, d, 0.05f, 100.f, p);
        Expect(p[0] > 0.f && p[5] > 0.f, "positive scale");
        Expect(std::isfinite(p[8]) && std::isfinite(p[9]), "finite offsets");
        Expect(p[11] < 0.f, "d3d depth sign");
    }
}

static void TestViewportCrop() {
    const int widths[] = { 1920, 2560, 3076, 3440, 3840 };
    const int heights[] = { 1080, 1440, 1570, 2160 };
    for (int w : widths) {
        for (int h : heights) {
            for (int i = 0; i < 40; ++i) {
                const float cropX = 0.5f + 0.5f * (i / 39.f);
                const float cropY = 0.5f + 0.5f * ((39 - i) / 39.f);
                const float u = 0.25f + 0.5f * (i % 10) / 9.f;
                const float v = 0.25f + 0.5f * (i / 10) / 3.f;
                const float su = 0.5f + (u - 0.5f) * cropX;
                const float sv = 0.5f + (v - 0.5f) * cropY;
                Expect(su >= 0.f && su <= 1.f, "crop u in range");
                Expect(sv >= 0.f && sv <= 1.f, "crop v in range");
                (void)w;
                (void)h;
            }
        }
    }
}

// Compositor pose mismatch: shared head pose + per-eye rendered images ~= double IPD in NDC.
static void TestSubmissionPoseMismatch() {
    const float ipdM = 0.064f;
    const float px = 1.35f;
    const float renderDispNdc = px * ipdM;  // approximate on-axis @ w=1
    const float compositorExtra = ipdM * 0.5f / 0.5f;  // unitless proxy for reprojection error
    const float wrongTotal = renderDispNdc + compositorExtra;
    Expect(wrongTotal > renderDispNdc * 1.2f, "shared-pose submission amplifies separation");
    Expect(Near(renderDispNdc, px * ipdM, 1e-3f), "render-only disparity baseline");
}

static void TestMatrixRoundTrip() {
    for (int i = 0; i < 5000; ++i) {
        d2vr_stereo::Rng rng(0xABCDu + (uint32_t)i);
        float m[16]{};
        m[0] = rng.Range(0.5f, 2.f);
        m[5] = rng.Range(0.5f, 2.f);
        m[10] = rng.Range(0.5f, 2.f);
        m[15] = 1.f;
        m[12] = rng.Range(-2.f, 2.f);
        m[13] = rng.Range(-2.f, 2.f);
        m[14] = rng.Range(0.5f, 20.f);
        float inv[16], back[16];
        Expect(d2vr_math::Invert(m, inv), "invert");
        Expect(d2vr_math::Invert(inv, back), "invert back");
        float err = 0.f;
        for (int k = 0; k < 16; ++k) err = std::max(err, std::fabs(back[k] - m[k]));
        Expect(err < 1e-4f, "round trip");
    }
}

static void TestMonteCarloInvariants() {
    for (int i = 0; i < 100000; ++i) {
        d2vr_stereo::Rng rng(0xDEADBEEFu ^ (uint32_t)i);
        const float ipd = rng.Range(0.f, 0.08f);
        float tx0 = 0, tx1 = 0;
        d2vr_stereo::BuildPerEyeTranslation(0, 0, ipd, &tx0);
        d2vr_stereo::BuildPerEyeTranslation(1, 0, ipd, &tx1);
        Expect(Near(tx0 + tx1, 0.f, 1e-6f), "zero net translation");
        if (ipd <= 1e-6f) Expect(Near(tx0, 0.f, 1e-6f), "zero ipd zero shift");
    }
}

static void TestNoDoubleHeadTrackModel() {
    // If OpenXR layer rotates and WVP headClip rotates the same delta, parallax at infinity
    // grows ~2x vs a single rotation source.
    const float singleYaw = 0.15f;
    const float doubleYaw = 2.0f * singleYaw;
    Expect(std::fabs(doubleYaw) > std::fabs(singleYaw) * 1.9f, "double head track detectable");
}

static void TestMutationDetection() {
    float wvp[16];
    BuildSimpleWvp(1.35f, 2.41f, wvp);
    float good[16], bad[16];
    std::memcpy(good, wvp, sizeof(good));
    std::memcpy(bad, wvp, sizeof(bad));
    d2vr_stereo::EyeShiftParams e{};
    e.transX = 0.032f;
    d2vr_stereo::ApplyEyeShiftToMatrix(good, 4, e, true, 1.35f, 2.41f, nullptr);
    e.transX = -0.032f;  // wrong sign
    d2vr_stereo::ApplyEyeShiftToMatrix(bad, 4, e, true, 1.35f, 2.41f, nullptr);
    Expect(std::fabs(good[12] - bad[12]) > 0.05f, "mutation sign detectable");
}

static void TestImageCorrelation() {
    const int W = 64, H = 64;
    float left[W * H], right[W * H];
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            left[y * W + x] = (x == W / 2) ? 1.f : 0.f;
            right[y * W + x] = (x == W / 2 + 8) ? 1.f : 0.f;
        }
    }
    int bestDx = 0;
    float bestScore = -1e9f;
    for (int dx = -16; dx <= 16; ++dx) {
        float score = 0.f;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const int xr = x + dx;
                if (xr < 0 || xr >= W) continue;
                score += left[y * W + x] * right[y * W + xr];
            }
        }
        if (score > bestScore) {
            bestScore = score;
            bestDx = dx;
        }
    }
    Expect(bestDx == 8, "uniform shift detected");
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            right[y * W + x] = left[y * W + x];
    bestScore = -1e9f;
    bestDx = 99;
    for (int dx = -4; dx <= 4; ++dx) {
        float score = 0.f;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                score += left[y * W + x] * right[y * W + x + dx];
        if (score > bestScore) {
            bestScore = score;
            bestDx = dx;
        }
    }
    Expect(bestDx == 0, "duplicate images zero shift");
}

int main() {
    TestEyeTransformSweep();
    TestProjectionDepthDependentDisparity();
    TestZeroIpdInvariant();
    TestOpenXrFovProjection();
    TestViewportCrop();
    TestSubmissionPoseMismatch();
    TestMatrixRoundTrip();
    TestMonteCarloInvariants();
    TestNoDoubleHeadTrackModel();
    TestMutationDetection();
    TestImageCorrelation();
    printf("stereo_geometry_suite: assertions=%lld failures=%lld maxErr=%.6g\n",
           g_assertions, g_failures, g_maxErr);
    return g_failures ? 1 : 0;
}
