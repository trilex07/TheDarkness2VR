// stereo_replay.inl - Darkness2VR true same-frame stereo core
//
// Architecture (evidence-based, see HANDOFF.md v0.5):
//   Evolution Engine (DarknessII.exe) uploads a per-object row-major
//   WorldViewProjection at c0..c3 (LitInstance struct, count=12/17) and a
//   ScreenTextureProjection matrix (c8..c11 or c20..c23, shader dependent).
//   Position transform (verified from HelixMod HLSL dumps):
//       mul r0, c1, v0.y / mad r0, v0.x, c0, r0 / mad r0, v0.z, c2, r0
//       add o0, r0, c3        =>  clip = x*c0 + y*c1 + z*c2 + c3
//   i.e. clip.x constant term lives in c3.x (flat element 12 of the block).
//
// Stereo: per-eye shear  clip.x += sep*(clip.w - conv)  folded into the matrix:
//       c_i.x += sep * c_i.w   (i = 0..3)
//       c3.x  -= sep * conv
//   Depth (clip.z, clip.w) untouched => deferred lighting reconstruction,
//   decals and shadows stay coherent (unlike the old row-3 camera translation).
//
// Same-frame dual eye: the whole device call stream of the frame is recorded
// (state + draws) and re-executed once per eye. Eye 0 = live pass, eye 1 =
// replay pass. No AFR, no DIBR (both rejected by user with evidence).
//
#pragma once

#include "stereo_math.h"
#include "frame_resource_refs.h"
#include "stereo_geometry.h"
#include "material_sampling.h"
#include "replay_constant_batch.h"
#include "replay_state_cache.h"
#include "replay_constant_window.h"
#include "replay_constant_reuse.h"
#include "record_payload_storage.h"
#include "projection_history.h"
#include "projection_estimate_window.h"
#include "pixel_shader_metadata.h"
#include "vertex_shader_metadata.h"
#include "up_geometry_capture.h"
#include "shader_register_history.h"
#include "reflection_eye.h"
#include "material_eye_allowlist.h"
#include "screen_projection_input.h"
#include "lit_mask_projection.h"

namespace d2vr_replay {

// ------------------------------------------------------------- VS bytecode analysis
enum : uint32_t {
    SI_NOP = 0, SI_MOV = 1, SI_ADD = 2, SI_SUB = 3, SI_MAD = 4, SI_MUL = 5,
    SI_RCP = 6, SI_RSQ = 7, SI_DP3 = 8, SI_DP4 = 9, SI_MIN = 10, SI_MAX = 11,
    SI_SLT = 12, SI_SGE = 13, SI_EXP = 14, SI_LOG = 15, SI_LIT = 16, SI_DST = 17,
    SI_LRP = 18, SI_FRC = 19, SI_M4x4 = 20, SI_M4x3 = 21, SI_M3x4 = 22,
    SI_M3x3 = 23, SI_M3x2 = 24, SI_CALL = 25, SI_CALLNZ = 26, SI_LOOP = 27,
    SI_RET = 28, SI_ENDLOOP = 29, SI_LABEL = 30, SI_DCL = 31, SI_POW = 32,
    SI_CRS = 33, SI_SGN = 34, SI_ABS = 35, SI_NRM = 36, SI_SINCOS = 37,
    SI_REP = 38, SI_ENDREP = 39, SI_IF = 40, SI_IFC = 41, SI_ELSE = 42,
    SI_ENDIF = 43, SI_BREAK = 44, SI_BREAKC = 45, SI_MOVA = 46, SI_DEFB = 47,
    SI_DEFI = 48, SI_TEXCOORD = 64, SI_TEXKILL = 65, SI_TEX = 66, SI_DEF = 81,
    SI_CMP = 88, SI_SETP = 94, SI_TEXLDL = 95,
    SI_COMMENT = 0xFFFE, SI_END = 0xFFFF
};

struct VsInfo {
    uint32_t hash = 0;
    bool reflectionEye=false;
    bool worldSpecularEye=false;
    bool skinnedSpecularEye=false;
    bool auditedMaterialEye=false;
    bool videoClip=false;
    bool tentacleGlow=false; // complete native sprite VS, c0..c3 -> o0
    std::vector<DWORD> bytecode; // exact identity when a released COM address is reused
    int wvpBase = -1;      // const base of the 4x4 that writes o0 (clip pos)
    int stpBase = -1;      // const base of a 4x4 that writes another output (screen texture proj)
    bool depthOnly = false;
    bool hasBones = false;
    bool analyzed = false;
    bool namedConstants = false;
    bool reflected = false;
    int reflectedWvp = -1, reflectedStp = -1;
    int reflectedPreviousWvp = -1;
    // Last uploaded WorldViewProjection: the ScreenTextureProjection identity check needs
    // the matching WVP even when the two matrices arrive in separate records.
    d2vr_projection_history::History wvpHistory;
};

// D3DX CTAB offsets are relative to the header following the CTAB FourCC.
// Read only bounded FLOAT4 matrix entries; never infer a screen projection
// merely because a matrix happens to feed a texture-coordinate output.
static int FindNamedRegister(const DWORD* fn, size_t words, const char* name, bool* foundTable,
                             WORD wantCount) {
    if (foundTable) *foundTable = false;
    for (size_t i = 1; i < words;) {
        DWORD op = fn[i] & 0xffff;
        if (op == SI_END) break;
        size_t n = op == SI_COMMENT ? (fn[i] >> 16) & 0x7fff : (fn[i] >> 24) & 15;
        if (n > words - i - 1) break;
        if (op == SI_COMMENT && n >= 8 && fn[i+1] == 0x42415443) {
            const unsigned char* data = reinterpret_cast<const unsigned char*>(fn + i + 2);
            size_t bytes = (n - 1) * 4;
            auto u32 = [&](size_t off) { DWORD v = 0; memcpy(&v, data + off, 4); return v; };
            DWORD count = u32(12), offset = u32(16);
            if (offset > bytes || count > (bytes-offset)/20) return -1;
            if (foundTable) *foundTable = true;
            for (DWORD j = 0; j < count; ++j) {
                size_t entry = offset + j * 20;
                DWORD nameOff = u32(entry), registers = u32(entry+4);
                WORD registerCount = 0; memcpy(&registerCount, data+entry+8, 2);
                size_t length = strlen(name);
                if (nameOff >= bytes || length >= bytes-nameOff) continue;
                if ((registers & 0xffff) == 2 && registerCount == wantCount &&
                    memcmp(data+nameOff, name, length+1) == 0) return registers >> 16;
            }
        }
        i += n + 1;
    }
    return -1;
}
static int FindNamedMatrix(const DWORD* fn, size_t words, const char* name, bool* foundTable) {
    return FindNamedRegister(fn, words, name, foundTable, 4);
}

static inline uint32_t RegKey(uint32_t tok) {
    uint32_t type = ((tok & 0x70000000u) >> 28) | ((tok & 0x1800u) >> 8);
    return (type << 11) | (tok & 0x7FFu);
}
static inline int RegNum(uint32_t tok) { return (int)(tok & 0x7FFu); }
static inline int RegType(uint32_t tok) {
    return (int)(((tok & 0x70000000u) >> 28) | ((tok & 0x1800u) >> 8));
}
// output register classes: RASTOUT(4)=oPos/oFog/oPts, ATTROUT(5)=oD#, OUTPUT/TEXCRDOUT(6)=o#
static inline bool IsClipPosOut(uint32_t tok) {
    int t = RegType(tok), n = RegNum(tok);
    return (t == 4 && n == 0) || (t == 6 && n == 0);
}
static inline bool IsAnyOutput(uint32_t tok) {
    int t = RegType(tok);
    return t == 4 || t == 5 || t == 6 || t == 8 || t == 9;
}

static uint32_t HashBytes(const void* p, size_t n) {
    const uint8_t* b = (const uint8_t*)p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 16777619u; }
    return h;
}

// Detects row-vector 4x4 matrix chains that write output registers:
//   mul rA, cN+1, v?.y ; mad rA, v?.x, cN, rA ; mad rA, v?.z, cN+2, rA ; add dst, rA, cN+3
//   m4x4 dst, src, cN
//   dp4 dst.x, src, cN ; dp4 dst.y, src, cN+1 ; ...
static void AnalyzeVsTokenStreamInner(const DWORD* fn, VsInfo& out) {
    if (!fn) return;
    // count tokens
    size_t nwords = 1; // token zero is the shader version, not an instruction
    while (nwords < 8192) {
        uint32_t tok = fn[nwords];
        if ((tok & 0xFFFF) == SI_END) { nwords++; break; }
        if ((tok & 0xFFFF) == SI_COMMENT) { nwords += 1 + ((tok >> 16) & 0x7FFF); continue; }
        nwords += 1 + ((tok >> 24) & 0xF);
    }

    struct Tag { int base; int rows; };
    struct RegTag { uint32_t key; Tag tag; };
    RegTag tags[64];
    int ntags = 0;
    auto setTag = [&](uint32_t key, Tag t) {
        for (int i = 0; i < ntags; ++i) if (tags[i].key == key) { tags[i].tag = t; return; }
        if (ntags < 64) tags[ntags++] = { key, t };
    };
    auto getTag = [&](uint32_t key, Tag* t) -> bool {
        for (int i = 0; i < ntags; ++i) if (tags[i].key == key) { *t = tags[i].tag; return true; }
        return false;
    };

    // per-op scratch: remember last mad/mul chain base per temp register
    struct Chain { uint32_t key; int base; int stage; };
    Chain chains[64];
    int nchains = 0;
    auto setChain = [&](uint32_t key, int base, int stage) {
        for (int i = 0; i < nchains; ++i)
            if (chains[i].key == key) { chains[i].base = base; chains[i].stage = stage; return; }
        if (nchains < 64) chains[nchains++] = { key, base, stage };
    };
    auto getChain = [&](uint32_t key, int* base, int* stage) -> bool {
        for (int i = 0; i < nchains; ++i)
            if (chains[i].key == key) { *base = chains[i].base; *stage = chains[i].stage; return true; }
        return false;
    };

    size_t i = 1;
    while (i < nwords) {
        uint32_t tok = fn[i];
        uint32_t op = tok & 0xFFFF;
        if (op == SI_END) break;
        if (op == SI_COMMENT) { i += 1 + ((tok >> 16) & 0x7FFF); continue; }
        uint32_t len = (tok >> 24) & 0xF;
        const DWORD* a = fn + i + 1;

        if (op == SI_M4x4 && len >= 3) {
            Tag t{ RegNum(a[2]), 4 };
            setTag(RegKey(a[0]), t);
        } else if (op == SI_M4x3 && len >= 3) {
            setTag(RegKey(a[0]), { RegNum(a[2]), 3 });
        } else if (op == SI_M3x4 && len >= 3) {
            setTag(RegKey(a[0]), { RegNum(a[2]), 3 });
        } else if (op == SI_MUL && len >= 3) {
            // mul rA, cN+1, v?.y  -> chain stage 1
            if (RegType(a[1]) == 2 && RegType(a[2]) == 1) {
                setChain(RegKey(a[0]), RegNum(a[1]) - 1, 1);
            }
        } else if (op == SI_MAD && len >= 4) {
            // mad rA, v?.x, cN, rA -> chain stage 2 ;  mad rA, v?.z, cN+2, rA -> stage 3
            if (RegType(a[1]) == 1 && RegType(a[2]) == 2) {
                int base = 0, stage = 0;
                if (getChain(RegKey(a[3]), &base, &stage)) {
                    if (RegNum(a[2]) == base && stage == 1) setChain(RegKey(a[0]), base, 2);
                    else if (RegNum(a[2]) == base + 2 && stage == 2) setChain(RegKey(a[0]), base, 3);
                }
            }
        } else if (op == SI_ADD && len >= 3) {
            // add dst, rChain, cN+3  -> matrix complete (rows=4)
            int base = 0, stage = 0;
            if (RegType(a[2]) == 2 && getChain(RegKey(a[1]), &base, &stage) &&
                stage == 3 && RegNum(a[2]) == base + 3) {
                setTag(RegKey(a[0]), { base, 4 });
            }
        } else if (op == SI_MOV && len >= 2) {
            Tag t;
            if (getTag(RegKey(a[1]), &t)) setTag(RegKey(a[0]), t);
        }

        // output write?
        if (len >= 1 && IsAnyOutput(a[0]) && op != SI_DCL && op != SI_DEF) {
            Tag t;
            if (getTag(RegKey(a[0]), &t)) {
                if (IsClipPosOut(a[0]) && out.wvpBase < 0) out.wvpBase = t.base;
                else if (!IsClipPosOut(a[0]) && out.stpBase < 0) out.stpBase = t.base;
            }
            if (IsClipPosOut(a[0]) && op == SI_DP4 && len >= 3 && RegType(a[2]) == 2) {                // dp4 o0.x, v0, cN  => scan forward for the y/z/w companions
                int base = RegNum(a[2]);
                size_t j = i + 1 + len;
                int comps = 1;
                while (j < nwords && comps < 4) {
                    uint32_t t2 = fn[j];
                    uint32_t op2 = t2 & 0xFFFF;
                    if (op2 == SI_COMMENT) { j += 1 + ((t2 >> 16) & 0x7FFF); continue; }
                    uint32_t l2 = (t2 >> 24) & 0xF;
                    const DWORD* a2 = fn + j + 1;
                    if (op2 == SI_DP4 && l2 >= 3 && RegKey(a2[0]) == RegKey(a[0]) &&
                        RegType(a2[2]) == 2 && RegNum(a2[2]) == base + comps) comps++;
                    else break;
                    j += 1 + l2;
                }
                if (comps == 4 && out.wvpBase < 0) out.wvpBase = base;
            }
            if (!IsClipPosOut(a[0])) out.depthOnly = false;   // color/aux output -> not a depth-only pass
        }
        if (op == SI_M3x4 || op == SI_M3x3 || op == SI_M4x3) {
            // skinning palette likely
            if (RegNum(a[2]) >= 32) out.hasBones = true;
        }
        i += 1 + len;
    }
    out.analyzed = true;
}

// SEH-guarded entry: shader bytecode must never crash the game
static void AnalyzeVsTokenStream(const DWORD* fn, VsInfo& out) {
    if (!fn) return;
    __try {
        AnalyzeVsTokenStreamInner(fn, out);
    } __except (1 /* EXCEPTION_EXECUTE_HANDLER */) {
        out.wvpBase = -1;
        out.stpBase = -1;
        out.analyzed = true;
    }
}

static size_t SafeShaderTokenCount(const DWORD* fn) {
    size_t n = 1;
    __try {
        if (!fn || ((fn[0] >> 16) != 0xFFFE && (fn[0] >> 16) != 0xFFFF) ||
            ((fn[0] >> 8) & 0xFF) < 2) return 0;
        while (n < 8192) {
            const DWORD token = fn[n];
            if ((token & 0xFFFF) == SI_END) return n;
            const size_t length = (token & 0xFFFF) == SI_COMMENT
                ? ((token >> 16) & 0x7FFF) : ((token >> 24) & 0xF);
            if (length >= 8192 - n) return 0;
            n += 1 + length;
        }
    } __except (1) {
        return 0;
    }
    return 0;
}

// ------------------------------------------------------------- stereo constant injection
struct StereoParams {
    float separation = 0.0f;   // shear coefficient (screen-space, per eye sign applied)
    float convergence = 2.0f;  // in clip-w units (world-ish distance of zero disparity)
    int mode = 0;              // 0 = translation (clip.x += Px*dx, VR-correct), 1 = shear sep*(w-conv)
    float transX = 0.0f;       // translation mode: eye offset along view X in world units (IPD/2)
    float transY = 0.0f;
    float fovScaleX = 1.0f;    // <1 widens the rendered horizontal FOV (clip.x *= fovScaleX)
    float fovScaleY = 1.0f;
    // Replay must use the camera knowledge present at this exact live upload,
    // rather than the final inverse projection observed later in the frame.
    bool projectionSnapshot = false;
    float projectionPx = 0, projectionPy = 0;
    bool headGeometry = false; // opt-in render diagnostic; native culling not yet hooked
    float headClip[16]{}, inverseHeadClip[16]{};
    float jitterAx = 0.0f;
    float jitterAy = 0.0f;
};
static bool g_cameraProjectionKnown = false;
static float g_cameraPx = 1, g_cameraPy = 1;
static float g_cameraInverseProjection[16]{};

// Projection estimates feed the OpenXR submission FOV, so a single bogus matrix (an
// un-analyzed shader's parameter block, a skinned object with non-uniform scale) must not
// win: publish through a small median window. The InverseProjection observer writes
// g_cameraPx/g_cameraPy directly - those are exact.
static d2vr_projection_estimate::Window s_estWindow;
static void PublishProjectionEstimate(float px, float py) {
    if(!s_estWindow.Push(px,py,g_estPx,g_estPy))return;
    InterlockedExchange(&g_estValid, 1);
}

static void ObserveInverseProjection(const float* src, UINT start, UINT count, int base) {
    if (!src || base < 0 || start > (UINT)base || start + count < (UINT)base + 4) return;
    const float* p = src + (base-start)*4;
    // Observed perspective inverse is diagonal in x/y; row2.w != 0. World-space
    // reconstruction matrices (height fog) fail this test and must not overwrite the
    // camera coefficients.
    if (!d2vr_math::IsViewInverseProjection(p)) return;
    g_cameraPx = 1.f/p[0]; g_cameraPy = 1.f/p[5]; g_cameraProjectionKnown = true;
    memcpy(g_cameraInverseProjection,p,sizeof(g_cameraInverseProjection));
#ifdef D2VR_MATCHED_CAPTURE
    NativeViewProjectionObserved(p);
#endif
    g_estPx = g_cameraPx; g_estPy = g_cameraPy; InterlockedExchange(&g_estValid, 1);
}

// Runtime projection estimates (Px=1/tan(halfFovX)) live in the enclosing namespace
// (g_estPx/g_estPy/g_estValid declared before this include).

// Folds the per-eye transform into a row-major 4x4 matrix block (4 registers).
// Row-vector convention (verified from engine HLSL): clip = x*c0 + y*c1 + z*c2 + c3
#include "replay_prepare_worker.h"
static thread_local d2vr_prepare::Job* g_prepareCurrent=nullptr;
static thread_local size_t g_prepareRecord=0;
static uint64_t g_prepareHits=0,g_prepareMisses=0;
static void ApplyEyeShiftToMatrix(float* p, int n, const StereoParams& sp, bool estimate = true) {
    if (n < 4) return;
    const bool cameraKnown = sp.projectionSnapshot
        ? sp.projectionPx > 0 && sp.projectionPy > 0 : g_cameraProjectionKnown;
    const float cameraPx = sp.projectionSnapshot ? sp.projectionPx : g_cameraPx;
    const float cameraPy = sp.projectionSnapshot ? sp.projectionPy : g_cameraPy;
    float px = 0, py = 0;
    d2vr_stereo::EstimatePxPy(p, cameraKnown, cameraPx, cameraPy, &px, &py);
    if (estimate) PublishProjectionEstimate(px, py);
    d2vr_stereo::EyeShiftParams ep{};
    ep.separation = sp.separation;
    ep.convergence = sp.convergence;
    ep.mode = sp.mode;
    ep.transX = sp.transX;
    ep.transY = sp.transY;
    ep.fovScaleX = sp.fovScaleX;
    ep.fovScaleY = sp.fovScaleY;
    ep.headGeometry = sp.headGeometry;
    ep.jitterAx = sp.jitterAx;
    ep.jitterAy = sp.jitterAy;
    memcpy(ep.headClip,sp.headClip,sizeof(ep.headClip));
    if(g_prepareCurrent) {
        if(n==4 && g_prepareCurrent->Try(g_prepareRecord,p,ep,cameraKnown,cameraPx,cameraPy)) {++g_prepareHits;return;}
        ++g_prepareMisses;
    }
    d2vr_stereo::ApplyEyeShiftToMatrix(p, n, ep, cameraKnown, cameraPx, cameraPy,
                                       sp.headGeometry ? sp.headClip : nullptr);
}

// ------------------------------------------------------------- frame recording
enum RecOp : uint16_t {
    OP_END = 0,
    OP_SetRenderTarget, OP_SetDepthStencilSurface, OP_BeginScene, OP_EndScene,
    OP_Clear, OP_SetTransform, OP_SetViewport, OP_SetRenderState, OP_SetTexture,
    OP_SetTextureStageState, OP_SetSamplerState, OP_SetScissorRect,
    OP_DrawPrimitive, OP_DrawIndexedPrimitive, OP_DrawPrimitiveUP, OP_DrawIndexedPrimitiveUP,
    OP_SetVertexDeclaration, OP_SetFVF, OP_SetVertexShader,
    OP_SetVSConstF, OP_SetVSConstI, OP_SetVSConstB,
    OP_SetStreamSource, OP_SetStreamSourceFreq, OP_SetIndices,
    OP_SetPixelShader, OP_SetPSConstF, OP_SetPSConstI, OP_SetPSConstB,
    OP_StretchRect, OP_ColorFill, OP_UpdateSurface, OP_UpdateTexture,
    OP_SetClipStatus, OP_PresentMarker, OP_ApplyStateBlock, OP_SetClipPlane, OP_BufferWrite
};

struct Rec {
    uint32_t op;
    uint32_t n;      // generic arg count / data length
    uint32_t a[6];
};

// State blocks can bind multiple states at once. A zero VS histogram was also
// caused by Hook_SetVertexShader failing to emit its record, not proof of their use.
typedef HRESULT(STDMETHODCALLTYPE* PFN_SBApply)(IDirect3DStateBlock9*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SBCapture)(IDirect3DStateBlock9*);
static PFN_SBApply g_origSBApply = nullptr;
static PFN_SBCapture g_origSBCapture = nullptr;
static int g_sbHooked = 0;

static std::vector<Rec> g_rec;
static d2vr_record_payload::Storage g_recData;
static std::atomic<bool> g_recActive{false};
static std::atomic<bool> g_recOverflow{false};
static uint64_t g_recCounts[40] = { 0 };
static uint64_t g_unhookedStateBlock = 0;
#ifdef D2VR_MATCHED_CAPTURE
struct ConstantUploadWindow {
    d2vr_replay_batch::UploadCounts counts;
    uint64_t reused[2]{};
    uint64_t streams = 0, batched = 0, windowed = 0, bindWindowed = 0, captureBypass = 0, otherEyes = 0;
    void Report(uint64_t frame, long long beginQpc, long long endQpc, long long frequency) {
        if (!streams) return;
        Log("[ReplayUploads] endPair=%llu beginQpc=%lld endQpc=%lld frequency=%lld streams=%llu eye=1 otherEyes=%llu batchStreams=%llu windowStreams=%llu bindWindowStreams=%llu captureBypass=%llu VSrecords=%llu VScalls=%llu VSvectors=%llu VSfailed=%llu PSrecords=%llu PScalls=%llu PSvectors=%llu PSfailed=%llu exceptions=%llu; recorded float setters only (scope setters excluded)",
            frame,beginQpc,endQpc,frequency,streams,otherEyes,batched,windowed,bindWindowed,captureBypass,
            counts.records[0],counts.calls[0],counts.vectors[0],counts.failures[0],
            counts.records[1],counts.calls[1],counts.vectors[1],counts.failures[1],counts.exceptions);
        if(g_replayConstantReuse)Log("[ReplayConstantReuse] VSskipped=%llu PSskipped=%llu; exact final-eye packets; driver call counts remain in ReplayUploads",reused[0],reused[1]);
        const auto& native=d2vr_native_constants::counts;
        Log("[NativeOwnedConstantCopy] tid=%lu enabled=%d admitted=%d attempts=%llu proved=%llu copies=%llu bytes=%llu faults=%llu materialEnabled=%d materialProved=%llu materialCopies=%llu activeStackProved=%llu activeStackCopies=%llu nestedProved=%llu nestedCopies=%llu; cumulative on reporting thread",
            GetCurrentThreadId(),int(d2vr_native_constants::enabled.load()),int(d2vr_native_constants::admitted.load()),
            native.attempts,native.proved,native.copies,native.bytes,native.faults,
            int(d2vr_native_constants::materialEnabled.load()),native.materialProved,native.materialCopies,
            native.activeStackProved,native.activeStackCopies,native.nestedProved,native.nestedCopies);
        *this = {};
    }
};
static ConstantUploadWindow g_constantUploadWindow;
#endif

#define HOOK_MARK(n) (g_lastHookId = (n))

// The engine can issue device calls from more than one thread - guard the record stream.
static auto& g_recLock=d2vr_record_sync::held;
struct RecLockGuard {
    RecLockGuard(){d2vr_record_sync::Acquire();}
    ~RecLockGuard(){d2vr_record_sync::Release();}
};
// Commands below are owned before forwarding the live call. A rejected live
// write must not become a successful right-eye operation. Preserve the native
// HRESULT and keep failure sticky until the next independent recording.
static inline HRESULT RecordLiveResult(HRESULT result) {
    if(FAILED(result))d2vr_submission::Invalidate();
    if(FAILED(result) && g_recActive) {
        RecLockGuard lock;
        if(g_recActive)g_recOverflow=true;
    }
    return result;
}

// D3D state blocks exclude render targets and depth surfaces. Keep those explicitly.
static bool SyncActiveShader(IDirect3DDevice9* dev);
struct DeviceSnapshot {
    IDirect3DDevice9* owner = nullptr;
    IDirect3DStateBlock9* state = nullptr;
    IDirect3DSurface9* targets[4] = {};
    IDirect3DSurface9* depth = nullptr;
    DWORD targetCount = 0;
    UINT vertexFloatLimit = 0, pixelFloatLimit = 0;
    ~DeviceSnapshot() { Release(); }
    void Release(bool keepState=false) {
        if (!keepState) {
            if (state) { state->Release(); state = nullptr; }
            owner=nullptr;
        }
        for (auto& t : targets) if (t) { t->Release(); t = nullptr; }
        if (depth) { depth->Release(); depth = nullptr; }
    }
    bool Capture(IDirect3DDevice9* dev,bool reuse=false) {
        Release(reuse && owner==dev);
        if(state && FAILED(state->Capture())) Release();
        if(!state) {
        D3DCAPS9 caps{};
        if (FAILED(dev->GetDeviceCaps(&caps))) return false;
        targetCount = std::min<DWORD>(4, caps.NumSimultaneousRTs);
        vertexFloatLimit = caps.MaxVertexShaderConst;
        pixelFloatLimit = D3DSHADER_VERSION_MAJOR(caps.PixelShaderVersion)>=3 ? 224 : 32;
        d2vr_submission::InternalStateBlockCreation ownSnapshot;
        if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &state)) || !state) {Release();return false;}
        owner=dev;
        }
        for (DWORD i = 0; i < targetCount; ++i) {
            const HRESULT result=dev->GetRenderTarget(i, &targets[i]);
            if(FAILED(result) && !(i && result==D3DERR_NOTFOUND && !targets[i])) {
                Release();return false;
            }
        }
        const HRESULT depthResult=dev->GetDepthStencilSurface(&depth);
        if(FAILED(depthResult) && !(depthResult==D3DERR_NOTFOUND && !depth)) {Release();return false;}
        if(!targets[0]) {Release();return false;}
        return true;
    }
    bool Apply(IDirect3DDevice9* dev,IDirect3DSurface9* replace=nullptr,IDirect3DSurface9* with=nullptr) {
        if (!state || owner!=dev || !targets[0]) return false;
        bool complete=true;
        // Drain the whole restore even after failure; never short-circuit the
        // remaining targets, depth or state block during live-state recovery.
        for (DWORD i = 0; i < targetCount; ++i)
            if(FAILED(dev->SetRenderTarget(i, replace && targets[i]==replace?with:targets[i])))complete=false;
        if(FAILED(dev->SetDepthStencilSurface(depth)))complete=false;
        // Apply state AFTER RTs because SetRenderTarget resets the viewport.
        if(FAILED(g_origSBApply ? g_origSBApply(state):state->Apply()))complete=false;
        if(!SyncActiveShader(dev))complete=false;
        return complete;
    }
};
static DeviceSnapshot g_frameStart;
static uint64_t g_wvpHistoryGeneration=0;
static d2vr_shader_registers::History g_vsConstantHistory;
static d2vr_shader_registers::EyeHistory g_psEyeHistory;
static FrameResourceRefs<IUnknown,d2vr_record_sync::DriverScope,
    d2vr_record_sync::RetainDriverScope> g_recordRefs;
static bool DeferredBufferWritesPending();
static void FinishBufferRecording();
static void BeginBufferRecording();
static bool ReleaseRecordingLocked(bool keepSnapshot=false) {
    if(d2vr_record_sync::Busy()){g_recOverflow=true;g_recActive=false;return false;}
    d2vr_submission::InvalidateBindings(); // invalidate identities BEFORE ledger Release callbacks
    g_recActive = false;
    FinishBufferRecording();
    g_rec.clear();
    g_recData.clear();
    g_recordRefs.Clear();
    {d2vr_record_sync::DriverScope native;g_frameStart.Release(keepSnapshot);}
    return true;
}

static void ReleaseRecording(bool keepSnapshot=false) {
    RecLockGuard guard;ReleaseRecordingLocked(keepSnapshot);
}

static void RecBeginFrame(IDirect3DDevice9* dev) {
    RecLockGuard lock;
    g_hadWorldDrawThisFrame=false;
    if(!ReleaseRecordingLocked(g_reuseStateSnapshots))return;
    if(DeferredBufferWritesPending()){g_recOverflow=true;return;}
    d2vr_record_sync::conflict=false;
    g_recordRefs.Begin(g_uniqueReplayRefs);
    bool captured=false;
    {d2vr_record_sync::DriverScope native;captured=g_frameStart.Capture(dev,g_reuseStateSnapshots);}
    if (!captured || d2vr_record_sync::conflict.load()) {
        static int s_captureFails = 0;
        if (s_captureFails++ < 8) Log("[Record] frame-start capture failed - recording stays off");
        return;
    }
    if (g_rec.capacity() < 200000) g_rec.reserve(200000);
    if (g_recData.capacity() < (4u << 20)) g_recData.reserve(4u << 20);
    ++g_wvpHistoryGeneration;
    g_vsConstantHistory.BeginRecord();
    g_psEyeHistory.BeginRecord();
    g_recOverflow = false;
    g_recActive = true;
    BeginBufferRecording();
}
// Crash-safe data capture: never let diagnostic recording kill the game.
static inline bool RecOnRenderThread() {
    // The engine records from a worker thread (texture uploads). Those calls are texture
    // *content* updates which the replay deliberately skips, so dropping them entirely
    // removes the last cross-thread access to the record stream.
    return GetCurrentThreadId() == g_renderThreadId;
}

// Caller holds g_recLock until the payload and its command are both published.
static inline uint32_t RecPushLocked(const void* data, size_t bytes, const d2vr_native_constants::Proof& proof = {},
                                     bool nativeConsumed = false) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope hookCost(d2vr_hook_cost::RecordPayload);
#endif
    if(d2vr_record_sync::Callback() || d2vr_record_sync::nativeCalls.load()!=0){
        d2vr_record_sync::conflict=true;g_recOverflow=true;return 0;
    }
    if (bytes > (size_t)8 * 1024 * 1024) {g_recOverflow=true;bytes=0;} // incomplete packet
    uint32_t off = (uint32_t)g_recData.size();
    g_recData.resize(off + bytes);
    if (bytes && !d2vr_native_constants::Copy(proof,g_recData.data()+off,data,bytes) &&
        !((g_directRecordCopy.load(std::memory_order_relaxed) ||
           (nativeConsumed && g_consumedRecordCopy.load(std::memory_order_relaxed))) &&
          d2vr_record_copy::DirectCopy(g_recData.data()+off,data,bytes))) {
        if(!d2vr_record_copy::Copy(g_recData.data() + off, data, bytes, SmallRecordCopyIsEnabled(),
            &ReadProcessMemory,g_wideRecordCopy.load()?d2vr_record_copy::kWideLimit:d2vr_record_copy::kSmallLimit))
            g_recOverflow=true;
    }
    return off;
}
static inline uint32_t RecPush(const void* data, size_t bytes, const d2vr_native_constants::Proof& proof = {}) {
    RecLockGuard lock;
    return RecPushLocked(data,bytes,proof);
}

// Light-input readback state (diagnostic only, see LightInputReadback below).
static const uint32_t kShadowLightPsHash = 0xC4D1FB10u;
static d2vr_shader_metadata::Pixels g_pixelShaders;
static std::unordered_map<const void*, const void*> g_surfToTex;      // diagnostic-only, owns BOTH identities
static const void* g_replayPs = nullptr;                              // PS currently bound in replay
static const void* g_replayVs = nullptr;                              // VS currently bound in replay
static std::unordered_map<const void*, uint32_t> g_lightEndHash;      // texture -> hash at window end
static int g_lightRbFrames = -1;                                      // windows left (-1 = unread)
static int g_lightRbBudget = 0;                                       // light draws left to read back

static bool LightReadbackCollecting() {
    if (g_lightRbFrames < 0) {
        g_lightRbFrames = (int)GetPrivateProfileIntA("Diagnostics", "LightReadback", 0, ".\\Darkness2VR-diagnostic.ini");
        if (g_lightRbFrames > 0) Log("[LightRB] enabled for %d windows", g_lightRbFrames);
    }
    return g_lightRbFrames > 0;
}
static void ReleaseLightReadbackTargets() {
    for (const auto& entry : g_surfToTex) {
        static_cast<IDirect3DSurface9*>(const_cast<void*>(entry.first))->Release();
        static_cast<IDirect3DTexture9*>(const_cast<void*>(entry.second))->Release();
    }
    g_surfToTex.clear();
    g_lightEndHash.clear();
    g_lightRbBudget = 0;
}
static void CollectLightReadbackTarget(IDirect3DSurface9* s) {
    if (!s || !LightReadbackCollecting() || g_surfToTex.size() >= 400 || g_surfToTex.count(s)) return;
    IDirect3DTexture9* cont = nullptr;
    static const GUID kIidTexture9 = { 0x85C31227, 0x3DE5, 0x4F00, { 0x9B, 0x3A, 0xF1, 0x1A, 0xC3, 0x8C, 0x18, 0xB5 } };
    if (SUCCEEDED(s->GetContainer(kIidTexture9, reinterpret_cast<void**>(&cont))) && cont) {
        Log("[RTCont] %p %p", (void*)s, (void*)cont);
        s->AddRef();
        g_surfToTex[s] = cont;
    }
}

// Caller holds g_recLock, including any payload append belonging to this record.
static void NoteRecordedWorldDraw(); // caller holds g_recLock
static inline void RecEmitLocked(RecOp op, uint32_t n, uint32_t a0 = 0, uint32_t a1 = 0,
                           uint32_t a2 = 0, uint32_t a3 = 0, uint32_t a4 = 0, uint32_t a5 = 0) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope hookCost(d2vr_hook_cost::RecordEmit);
#endif
    if(d2vr_record_sync::Callback() || d2vr_record_sync::nativeCalls.load()!=0){d2vr_record_sync::conflict=true;return;}
    if (!g_recActive || g_recOverflow) return;
    if (g_rec.size() >= 400000) { g_recOverflow = true; return; }
    Rec r;
    r.op = op; r.n = n;
    r.a[0] = a0; r.a[1] = a1; r.a[2] = a2; r.a[3] = a3; r.a[4] = a4; r.a[5] = a5;
    // Keep COM objects alive until replay finishes. Buffer range writes have
    // separate packets; this ledger owns the source and its replay replica.
    int pointerArg = -1;
    switch (op) {
    case OP_SetRenderTarget: case OP_SetTexture: case OP_SetStreamSource:
        pointerArg = 1; break;
    case OP_SetDepthStencilSurface: case OP_SetVertexDeclaration:
    case OP_SetVertexShader: case OP_SetIndices: case OP_SetPixelShader:
    case OP_ColorFill: case OP_ApplyStateBlock: case OP_BufferWrite:
        pointerArg = 0; break;
    default: break;
    }
    if (pointerArg >= 0 && r.a[pointerArg]) {
        auto* ref = reinterpret_cast<IUnknown*>((uintptr_t)r.a[pointerArg]);
        g_recordRefs.Retain(ref);
    }
    if (op == OP_StretchRect) {
        for (int i = 0; i < 2; ++i) if (r.a[i]) {
            auto* ref = reinterpret_cast<IUnknown*>((uintptr_t)r.a[i]);
            g_recordRefs.Retain(ref);
        }
    }
    g_rec.push_back(r);
    if(op>=OP_DrawPrimitive && op<=OP_DrawIndexedPrimitiveUP)NoteRecordedWorldDraw();
    if (op < 40) g_recCounts[op]++;
}
static inline void RecEmit(RecOp op, uint32_t n, uint32_t a0 = 0, uint32_t a1 = 0,
                           uint32_t a2 = 0, uint32_t a3 = 0, uint32_t a4 = 0, uint32_t a5 = 0) {
    if(d2vr_record_sync::Callback() || d2vr_record_sync::nativeCalls.load()!=0){d2vr_record_sync::conflict=true;return;}
    if (!g_recActive || g_recOverflow) return;
    RecLockGuard lock;
    RecEmitLocked(op,n,a0,a1,a2,a3,a4,a5);
}
// Exact publication receipt; a successful bind's resource is now ledger-owned.
static inline bool RecEmitBinding(RecOp op,uint32_t n,uint32_t a0=0,uint32_t a1=0,
                                 uint32_t a2=0,uint32_t a3=0){
    if(d2vr_record_sync::Callback() || d2vr_record_sync::nativeCalls.load()!=0){d2vr_record_sync::conflict=true;return false;}
    if(!g_recActive || g_recOverflow)return false;
    RecLockGuard lock;
    const auto before=g_rec.size();
    RecEmitLocked(op,n,a0,a1,a2,a3);
    return !g_recOverflow && g_rec.size()==before+1;
}
static inline void RecEmitData(RecOp op, const void* data, size_t bytes,
                               uint32_t a0 = 0, uint32_t a1 = 0, uint32_t a2 = 0, uint32_t a3 = 0,
                               const d2vr_native_constants::Proof& proof = {},
                               unsigned payloadSlot = 4, uint32_t recordCount = UINT32_MAX,
                               int referenceBase=-1,d2vr_shader_registers::Reference* reference=nullptr,
                               int auxiliaryBase=-1,bool nativeConsumed=false,d2vr_submission::Packet* ownedUpload=nullptr) {
    if(reference){reference->valid=false;reference->partialBase=-1;}
    if(d2vr_record_sync::Callback() || d2vr_record_sync::nativeCalls.load()!=0){d2vr_record_sync::conflict=true;return;}
    if (!g_recActive) return;
    RecLockGuard lock;
    if (!g_recActive) return;
    if (g_rec.size() >= 400000) g_recOverflow = true;
    if(g_recOverflow) {
        if(op==OP_SetVSConstF)g_vsConstantHistory.live.Invalidate(a0,a1);
        return;
    }
    uint32_t off = RecPushLocked(data, bytes, proof, nativeConsumed);
    if(op==OP_SetVSConstF) {
        const bool complete=!g_recOverflow && uint64_t(off)+bytes<=g_recData.size();
        if(complete)g_vsConstantHistory.live.Write(a0,a1,g_recData.data()+off,bytes);
        else g_vsConstantHistory.live.Invalidate(a0,a1);
        if(reference)*reference=d2vr_shader_registers::Reference(g_vsConstantHistory.live,referenceBase,auxiliaryBase,a0,a1);
    }
    if(ownedUpload && !g_recOverflow && uint64_t(off)+bytes<=g_recData.size())
        d2vr_submission::constants.Capture(d2vr_submission::gate,*ownedUpload,g_recData.data()+off,bytes,a0,a1);
    uint32_t args[5]={a0,a1,a2,a3,0};
    args[payloadSlot]=off; // internal callers use slots 0, 1 or 4
    RecEmitLocked(op, recordCount==UINT32_MAX ? (uint32_t)(bytes / 4) : recordCount,
                  args[0],args[1],args[2],args[3],args[4]);
}
// Only for hooks that forward this source to the native setter before returning.
static inline void RecEmitConsumed(RecOp op, const void* data, size_t bytes, UINT start, UINT count,
                                   UINT registers, const d2vr_native_constants::Proof& proof = {},
                                   d2vr_submission::Packet* ownedUpload=nullptr) {
    RecEmitData(op,data,bytes,start,count,0,0,proof,4,UINT32_MAX,-1,nullptr,-1,
                d2vr_record_copy::NativeConsumedRange(start,count,registers),ownedUpload);
}

// replay context: original device functions
struct OrigFns {
    HRESULT(STDMETHODCALLTYPE* SetRenderTarget)(IDirect3DDevice9*, DWORD, IDirect3DSurface9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetDepthStencilSurface)(IDirect3DDevice9*, IDirect3DSurface9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* BeginScene)(IDirect3DDevice9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* EndScene)(IDirect3DDevice9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* Clear)(IDirect3DDevice9*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetTransform)(IDirect3DDevice9*, D3DTRANSFORMSTATETYPE, const D3DMATRIX*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetViewport)(IDirect3DDevice9*, const D3DVIEWPORT9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetRenderState)(IDirect3DDevice9*, D3DRENDERSTATETYPE, DWORD) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetTexture)(IDirect3DDevice9*, DWORD, IDirect3DBaseTexture9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetTextureStageState)(IDirect3DDevice9*, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetSamplerState)(IDirect3DDevice9*, DWORD, D3DSAMPLERSTATETYPE, DWORD) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetScissorRect)(IDirect3DDevice9*, const RECT*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* DrawPrimitive)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* DrawIndexedPrimitive)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* DrawPrimitiveUP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* DrawIndexedPrimitiveUP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetVertexDeclaration)(IDirect3DDevice9*, IDirect3DVertexDeclaration9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetFVF)(IDirect3DDevice9*, DWORD) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetVertexShader)(IDirect3DDevice9*, IDirect3DVertexShader9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetVertexShaderConstantF)(IDirect3DDevice9*, UINT, const float*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetVertexShaderConstantI)(IDirect3DDevice9*, UINT, const int*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetVertexShaderConstantB)(IDirect3DDevice9*, UINT, const BOOL*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetStreamSource)(IDirect3DDevice9*, UINT, IDirect3DVertexBuffer9*, UINT, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetStreamSourceFreq)(IDirect3DDevice9*, UINT, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetIndices)(IDirect3DDevice9*, IDirect3DIndexBuffer9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetPixelShader)(IDirect3DDevice9*, IDirect3DPixelShader9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetPixelShaderConstantF)(IDirect3DDevice9*, UINT, const float*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetPixelShaderConstantI)(IDirect3DDevice9*, UINT, const int*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetPixelShaderConstantB)(IDirect3DDevice9*, UINT, const BOOL*, UINT) = nullptr;
    HRESULT(STDMETHODCALLTYPE* StretchRect)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const RECT*, D3DTEXTUREFILTERTYPE) = nullptr;
    HRESULT(STDMETHODCALLTYPE* ColorFill)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, D3DCOLOR) = nullptr;
    HRESULT(STDMETHODCALLTYPE* UpdateSurface)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const POINT*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* UpdateTexture)(IDirect3DDevice9*, IDirect3DBaseTexture9*, IDirect3DBaseTexture9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetClipStatus)(IDirect3DDevice9*, const D3DCLIPSTATUS9*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* SetClipPlane)(IDirect3DDevice9*, DWORD, const float*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* CreateVertexShader)(IDirect3DDevice9*, const DWORD*, IDirect3DVertexShader9**) = nullptr;
    HRESULT(STDMETHODCALLTYPE* CreatePixelShader)(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**) = nullptr;
};
static OrigFns g_orig;
#include "replay_buffers.inl"
static void BeginBufferRecording() { g_bufferFrameOpen=g_replayBufferVersions;g_bufferWritesApplied=false;g_bufferUnsafeAlias.store(false,std::memory_order_release); }

// ------------------------------------------------------------- state
static StereoParams g_stereo;          // current eye params (live pass = eye 0)
static int g_replayEye = -1;           // -1 = live/mono, 0/1 = eye during replay
#ifdef D2VR_MATCHED_CAPTURE
#include "command_history_win.inl"
#endif
static int g_stereoMode = 1;           // 0 = mono, 1 = same-frame dual eye, 2 = validation replay (shift 0)
static d2vr_shader_metadata::Vertices<VsInfo> g_vsInfo;
static bool VertexShaderAnalysisKnown(IDirect3DVertexShader9* shader,const DWORD* code,size_t words) {
    return g_vsInfo.Known(shader,code,words);
}
static bool RememberVertexShader(IDirect3DVertexShader9* shader,VsInfo& analyzed) {
    return g_vsInfo.Remember(shader,analyzed);
}
static void ResetProjectionHistories() {
    RecLockGuard lock;
    if(d2vr_record_sync::replaying.load()){d2vr_record_sync::conflict=true;return;}
    g_vsConstantHistory.Clear();
    g_psEyeHistory.Clear();
    g_vsInfo.ForEach([](VsInfo& info){info.wvpHistory={};});
}
static std::shared_ptr<VsInfo> g_activeVsOwner;
static VsInfo* g_activeVs = nullptr;
// Identity-only bindings for first-draw pipeline learning; never dereferenced.
static const void* g_boundVs = nullptr;
static const void* g_boundPs = nullptr;
static void SetActiveVertexShaderMetadata(const void* shader) {
    g_vsInfo.Bind(shader,g_activeVsOwner);
    g_activeVs=g_activeVsOwner.get();
    g_boundVs=shader;
}
static int g_activePsInverse = -1;
// DeferredLight variants (projector / view-extent family) reconstruct the view-space
// position as x = ndc.x * z * ViewExtents.x. ViewExtents must follow the render-FOV
// scale or the projected light/shadow is compressed toward the screen centre and slides
// with the camera (playtest 2026-10-19).
static int g_activePsViewExtents = -1;
static uint32_t g_activePsHash = 0;
static void SetActivePixelShaderMetadata(const void* identity) {
    const auto metadata=g_pixelShaders.Lookup(identity);
    g_boundPs=identity;
    g_activePsInverse=metadata.inverse;
    g_activePsViewExtents=metadata.extents;
    g_activePsHash=metadata.hash;
}
static bool SyncActiveShader(IDirect3DDevice9* dev) {
    IDirect3DVertexShader9* shader = nullptr;
    SetActiveVertexShaderMetadata(nullptr);
    const HRESULT vertexResult=dev->GetVertexShader(&shader);
    if (SUCCEEDED(vertexResult) && shader) {
        SetActiveVertexShaderMetadata(shader);
        shader->Release();
    }
    IDirect3DPixelShader9* ps = nullptr;
    SetActivePixelShaderMetadata(nullptr);
    const HRESULT pixelResult=dev->GetPixelShader(&ps);
    if (SUCCEEDED(pixelResult) && ps) {
        SetActivePixelShaderMetadata(ps);
        ps->Release();
    }
    // Null shaders are valid fixed-function bindings. A failed query is unknown
    // state, not a null binding: do not publish stereo using that interpretation.
    return SUCCEEDED(vertexResult) && SUCCEEDED(pixelResult);
}

// Stock FXAA PS5104FEF7: retain declarations/CTAB and its own centre sample,
// including alpha and explicit LOD zero. Remove only the offset edge filtering.
static bool BuildUnfilteredFxaa(const DWORD* fn, size_t count, std::vector<DWORD>& out) {
    out.clear();
    if (!fn || count != 938 || HashBytes(fn, count * 4) != 0x5104FEF7u) return false;
    out.assign(fn, fn + 78);
    out.insert(out.end(), fn + 133, fn + 141); // mul r5,c1.xxyy,v0.xyxx; texldl r5,r5,s0
    out.insert(out.end(), fn + 934, fn + 938); // mov_pp oC0,r5; end
    return true;
}

#include "shadow_clip_coordinates.h"
#include "specular_footprint.h"
#include "outline_coverage.h"
static HRESULT STDMETHODCALLTYPE Hook_CreatePixelShader(IDirect3DDevice9* dev, const DWORD* fn,
                                                        IDirect3DPixelShader9** out) {
    bool screenDepthOverride = false;
    // Only bytes successfully read and validated below can be submitted.
    DWORD replacement[8192];
    // This original shader reconstructs lighting from depth. Its interpolated
    // light-volume UV can diverge from the actual depth pixel after an eye shift.
    // Restrict the experiment to its exact bytecode hash and an explicit switch.
    if (fn && g_shadowScreenDepth) {
        const size_t words = SafeShaderTokenCount(fn);
        if (words && HashBytes(fn, (words + 1) * 4) == 0xC4D1FB10u) {
            FILE* input = nullptr;
            if (fopen_s(&input, "test-output\\shadow_screen_depth.psh", "rb") == 0 && input) {
                const size_t read = fread(replacement, 1, sizeof(replacement), input);
                fclose(input);
                if (read >= 16 && read < sizeof(replacement) && read % 4 == 0 &&
                    replacement[0] == 0xFFFF0300u && replacement[read/4-1] == 0x0000FFFFu) {
                    screenDepthOverride = true;
                    Log("[Lighting] testing screen-pixel depth coordinates for shadow shader C4D1FB10");
                }
            }
        }
    }
    std::vector<DWORD> composite;
    std::vector<DWORD> sharp;
    std::vector<DWORD> specular;
    const size_t originalWords = fn ? SafeShaderTokenCount(fn) : 0;
    std::vector<DWORD> outline;
    const bool outlinePatch=!screenDepthOverride && g_outlineCoverage &&
        g_submitMode==4 && originalWords &&
        d2vr_outline_coverage::Build(fn,originalWords+1,outline);
    const bool specularPatch=!screenDepthOverride && g_specularFootprint && g_submitMode==4 &&
        originalWords && d2vr_specular_footprint::Build(fn,originalWords+1,specular);
    std::vector<uint32_t> shadowClip;
    const bool shadowClipPatch=!screenDepthOverride && g_shadowClipCoordinates &&
        g_nativeStereoHeadGeometry && g_submitMode==4 && g_stereoMode==1 &&
        originalWords && d2vr_shadow_clip::Build(reinterpret_cast<const uint32_t*>(fn),originalWords+1,shadowClip);
    const unsigned compositePatch = !screenDepthOverride && g_submitMode == 4 && originalWords ?
        d2vr_composite::Build(fn, originalWords + 1,
            g_disableDepthOfField, g_disableCompositeHeightFog,
            g_nativeStereoHeadGeometry && g_stereoMode==1, composite) : 0;
    const bool fxaaOverride = !screenDepthOverride && !compositePatch && g_disableFxaa &&
        g_submitMode == 4 && originalWords && BuildUnfilteredFxaa(fn, originalWords + 1, sharp);
    HRESULT hr = d2vr_shader_preload::Create(dev,
        outlinePatch ? outline.data() : specularPatch ? specular.data() : compositePatch ? composite.data() :
        fxaaOverride ? sharp.data() : shadowClipPatch ? reinterpret_cast<const DWORD*>(shadowClip.data()) :
        (screenDepthOverride ? replacement : fn), out,g_orig.CreatePixelShader);
    const bool compositeHeightCreated = (compositePatch & d2vr_composite::HeightCoordinates) && SUCCEEDED(hr);
    if(outlinePatch) {
        Log("[OutlineCoverage] exact E345B150 four subpixel coverage evaluations result=%08X",unsigned(hr));
        if(FAILED(hr))hr=d2vr_shader_preload::Create(dev,fn,out,g_orig.CreatePixelShader);
    }
    if(specularPatch) {
        Log("[SpecularFootprint] exact BC938BC9 four normal samples per Phong lobe, no mesh-edge AA; result=%08X",unsigned(hr));
        if(FAILED(hr))hr=d2vr_shader_preload::Create(dev,fn,out,g_orig.CreatePixelShader);
    }
    const bool shadowClipCreated=shadowClipPatch && SUCCEEDED(hr);
    if(shadowClipPatch) {
        Log("[ShadowClipCoordinates] exact C4D1FB10 NDC input candidate result=%08X",unsigned(hr));
        if(FAILED(hr))hr=d2vr_shader_preload::Create(dev,fn,out,g_orig.CreatePixelShader);
    }
    if (compositePatch || fxaaOverride) {
        if (fxaaOverride || (compositePatch & d2vr_composite::Dof))
            Log("[Sharpness] %s bypass hash=%08X result=%08X",
                fxaaOverride ? "FXAA" : "DOF/ghost blend",
                HashBytes(fn, (originalWords + 1)*4), (unsigned)hr);
        if (compositePatch & d2vr_composite::HeightFog)
            Log("[Composite] height-fog blend bypass hash=%08X result=%08X (bloom/grade retained)",
                HashBytes(fn, (originalWords + 1)*4), (unsigned)hr);
        if (compositePatch & d2vr_composite::HeightCoordinates)
            Log("[Composite] tracked height-fog clip coordinates hash=33DE98C1 result=%08X", unsigned(hr));
        if (FAILED(hr) && (compositePatch & (d2vr_composite::HeightFog | d2vr_composite::HeightCoordinates)) &&
            g_disableDepthOfField && d2vr_composite::Build(fn, originalWords + 1, true, false, false, composite)) {
            hr = d2vr_shader_preload::Create(dev,composite.data(),out,g_orig.CreatePixelShader);
            Log("[Composite] fog replacement rejected; previous DOF-only shader result=%08X", (unsigned)hr);
        }
        if (FAILED(hr)) hr = d2vr_shader_preload::Create(dev,fn,out,g_orig.CreatePixelShader);
    }
    if (FAILED(hr) && screenDepthOverride) {
        Log("[Lighting] shadow shader override rejected (hr=%08X); using original", (unsigned)hr);
        screenDepthOverride = false;
        hr = d2vr_shader_preload::Create(dev,fn,out,g_orig.CreatePixelShader);
    }
    if (SUCCEEDED(hr) && out && *out && fn) {
        // Start unknown even at a recycled COM address. A failed reflection
        // must not retain a prior object's projection registers. Publish only
        // after the complete analysis, outside any driver or recorder lock.
        d2vr_shader_metadata::Pixel metadata;
        metadata.shadowClip=shadowClipCreated;
        metadata.compositeHeightCoordinates=compositeHeightCreated;
        const size_t psWords = SafeShaderTokenCount(fn);
        if (psWords) {
            const uint32_t psHash = HashBytes(fn, (psWords + 1) * 4);
            metadata.hash=psHash;
            Log("[PSPtr] %p hash=%08X", (void*)*out, psHash);
        }
        // GetFunction provides the driver's validated bytecode length for PS.
        UINT bytes = 0;
        if (SUCCEEDED((*out)->GetFunction(nullptr, &bytes)) && bytes>=8 && bytes<=32768 && !(bytes&3)) {
            std::vector<DWORD> code(bytes/4);
            if (SUCCEEDED((*out)->GetFunction(code.data(), &bytes)) && bytes>=8 &&
                bytes<=code.size()*4 && !(bytes&3) &&
                d2vr_shader_metadata::ValidPixelCode(code.data(),bytes/4)) {
                const std::string shaderBytes((const char*)code.data(), bytes);
                metadata.auditedMaterialEye=d2vr_material_eyes::Admit(d2vr_material_eyes::kPixels,metadata.hash,bytes,
                    [&](const char* sha){return d2vr_native_clone::MatchesDigest(code.data(),bytes,sha);});
                // Captured talent-shrine world materials: v2 is the tangent
                // eye direction from VS293F456B c8. Both native variants use
                // it in the light-map normal/specular term, not light position.
                metadata.worldSpecularEye=bytes==1704 &&
                    ((metadata.hash==0xBA3D8E61u && d2vr_native_clone::MatchesDigest(code.data(),bytes,
                        "3c631401ada94476495e69fdab39bb444a4062e5daeac8696817343f294c83b1")) ||
                     (metadata.hash==0xCA08BDC4u && d2vr_native_clone::MatchesDigest(code.data(),bytes,
                        "0051b4e3ff1ee039ac224e9629c5181492432864b1cab6b0b4f863596300b9a1")));
                // Selected draw covers the wrecking crane (2026-11-05).
                // v2 is eye-minus-skinned-position; PS reflects it through
                // the world tangent basis before SHLight dominant specular.
                metadata.skinnedSpecularEye=metadata.hash==0xD94B61DCu && bytes==2124 &&
                    d2vr_native_clone::MatchesDigest(code.data(),bytes,
                        "c2ce27f5670b85dca4aeb06f8d02a02376a4a748699db813b6067a1bc21af2bc");
                metadata.reflectionEye=
                    (metadata.hash==0x7DCA4CC4u && bytes==1596 &&
                     d2vr_native_clone::MatchesDigest(code.data(),bytes,
                        "df4b3b0c641a4bb21f4445d5193927d201a7f0e9aa0d9c42ea363299ea2911e9")) ||
                    // Selected draw977/225 proves this exact variant renders
                    // the villa marble floor. Same VS12CCC8DB tangent-space
                    // view output v2 and world basis v3..5 feed cube sampler4.
                    (metadata.hash==0x0E907DD4u && bytes==1884 &&
                     d2vr_native_clone::MatchesDigest(code.data(),bytes,
                        "54d77c06d037657b32d2e4ed23458d2f3249270f21ab8c311b70704d6243eb2f"));
                if((metadata.hash==0xC1DC2D91u && bytes==700) || (metadata.hash==0xD59D80ACu && bytes==764))
                    metadata.videoYuv=d2vr_native_clone::MatchesDigest(code.data(),bytes,
                        metadata.hash==0xC1DC2D91u ? "bc92e5e5d69fce40ff8c426a9ed2270d141560d867b2d51043000ecffc7ddc32" :
                        "afffea336b671be7584c3d50496dd94a3192d792d9bf1bbe615e64909c53c6df");
                if (g_shaderDebugDump && shaderBytes.find("InvRenderTargetSize") != std::string::npos &&
                    shaderBytes.find("ShadowMask") != std::string::npos) {
                    char path[MAX_PATH];
                    sprintf_s(path, "test-output\\ps_material_%08X.bin", HashBytes(code.data(), bytes));
                    FILE* file = nullptr;
                    if (fopen_s(&file, path, "wb") == 0 && file) {
                        fwrite(code.data(), 1, bytes, file); fclose(file);
                        Log("[Lighting] material shadow-mask shader %s", path);
                    }
                }
                int base = screenDepthOverride ? 27 :
                    FindNamedMatrix(code.data(), bytes/4, "InverseProjection", nullptr);
                if (g_shaderDebugDump && base >= 0) {
                    char path[MAX_PATH];
                    sprintf_s(path, "test-output\\ps_inverse_%08X.bin", HashBytes(code.data(), bytes));
                    FILE* file = nullptr;
                    if (fopen_s(&file, path, "wb") == 0 && file) { fwrite(code.data(), 1, bytes, file); fclose(file); }
                }
                // ViewExtents (DeferredLight family): NDC -> view-space direction scale.
                // It has to track the render-FOV scale like the InverseProjection rows do.
                const int extents = FindNamedRegister(code.data(), bytes/4, "ViewExtents", nullptr, 1);
                if (extents < 0 && shaderBytes.find("ViewExtents") != std::string::npos) {
                    Log("[Lighting] shader has ViewExtents name but no 1-register entry (matrix form: c%d)",
                        FindNamedMatrix(code.data(), bytes/4, "ViewExtents", nullptr));
                    if(g_shaderDebugDump) {
                        char path[MAX_PATH];
                        sprintf_s(path, "test-output\\ps_viewext_%08X.bin", HashBytes(code.data(), bytes));
                        FILE* file = nullptr;
                        if (fopen_s(&file, path, "wb") == 0 && file) { fwrite(code.data(), 1, bytes, file); fclose(file); }
                    }
                }
                metadata.inverse=base;
                metadata.extents=extents;
                if (base >= 0) Log("[Lighting] named InverseProjection c%d", base);
                if (extents >= 0) Log("[Lighting] named ViewExtents c%d", extents);
            }
        }
        g_pixelShaders.Publish(*out,metadata);
    }
    return hr;
}

static bool ApplyInverseProjection(float* dst, const float* src, UINT start, UINT count,
                                   int base, const StereoParams& sp) {
    if (g_noInvProj) return false;   // candidate fix (Shift+F3): raw reconstruction
    if (g_lightingPreset == 1 || g_lightingPreset == 3) return false;
    if (base < 0 || start > (UINT)base || count > 224 || start + count < (UINT)base + 4 ||
        sp.mode != 0 || sp.fovScaleX <= 0 || sp.fovScaleY <= 0) return false;
    memcpy(dst, src, count * 4 * sizeof(float));
    float* m = dst + (base-start)*4;
    if (g_lightingPreset == 9 && !d2vr_math::IsViewInverseProjection(m)) return false;
    // Row-vector inverse: undo the clip scaling (left-multiply by S^-1 = scale rows 0/1),
    // then remove the eye translation from the reconstruction OUTPUT space so the light
    // position/shadow matrices - which the engine keeps in the game camera space - stay
    // valid. For the view-space InverseProjection that space is the view space; for the
    // world-space inverse (height fog variant) InverseMatrixTranslation rotates the
    // offset with the matrix' own view rotation automatically.
    for (int c = 0; c < 4 && g_lightingPreset != 5; ++c) {
        m[c] /= sp.fovScaleX;
        m[4+c] /= sp.fovScaleY;
    }
    // First reconstruct the tracked view's basis, then derive the eye offset
    // in that basis. This is inverse to head-then-eye in the VS.
    if(sp.headGeometry) d2vr_math::Multiply(sp.inverseHeadClip,m,m);
    if (g_lightingPreset != 4) {
        float t[3];
        if (!d2vr_math::InverseMatrixTranslation(m, sp.transX, sp.transY, t)) return false;
        if (g_lightingPreset == 6) for (float& component : t) component = -component;
        d2vr_math::SubtractOutputTranslation(m, t);
    }
    return true;
}

// Combined per-eye PS constant compensation:
//   * InverseProjection (view/world reconstruction)  -> remove the eye translation
//   * ViewExtents (NDC -> view-direction scale)      -> follow the render-FOV scale
// Returns true when dst was written. Both blocks are disjoint (e.g. c26 vs c27..c30).
static bool CompensatePsConstants(float* dst, const float* src, UINT start, UINT count,
                                  int inverseBase, int extentsBase, const StereoParams& sp) {
    if (!dst || !src || count == 0 || count > 224) return false;
    bool copied = false;
    if ((g_projectionFix & 2) && ApplyInverseProjection(dst, src, start, count, inverseBase, sp)) {
        copied = true;
    }
    if ((g_projectionFix & 2) && g_lightingPreset != 1 && g_lightingPreset != 2 && extentsBase >= 0 &&
        (UINT)extentsBase >= start && (UINT)extentsBase < start + count &&
        (sp.fovScaleX != 1.0f || sp.fovScaleY != 1.0f)) {
        if (!copied) {
            memcpy(dst, src, sizeof(float) * 4 * count);
            copied = true;
        }
        d2vr_math::ApplyViewExtentsScale(dst + (extentsBase - (int)start) * 4,
                                         sp.fovScaleX, sp.fovScaleY);
    }
    return copied;
}
static bool g_shaderAnalysisLog = false;
static volatile LONG g_shiftCount = 0;      // diagnostics: matrix uploads shifted per frame

// ------------------------------------------------------------- VS create/set hooks
static HRESULT STDMETHODCALLTYPE Hook_CreateVertexShader(IDirect3DDevice9* dev, const DWORD* fn,
                                                         IDirect3DVertexShader9** out) {
    HRESULT hr = d2vr_shader_preload::Create(dev,fn,out,g_orig.CreateVertexShader);
    if (SUCCEEDED(hr) && out && *out && fn) {
        size_t n = SafeShaderTokenCount(fn);
        if (n == 0) {
            VsInfo unknown;RememberVertexShader(*out,unknown);
            return hr;
        }
        // The original synchronous native creation already returned an owned
        // COM reference. Reuse only immutable analysis of its EXACT bytecode;
        // this never substitutes, caches or asynchronously creates a shader.
        if(VertexShaderAnalysisKnown(*out,fn,n+1))return hr;
        uint32_t h = HashBytes(fn, (n + 1) * 4);
        VsInfo vi;
        vi.hash = h;
        vi.auditedMaterialEye=d2vr_material_eyes::Admit(d2vr_material_eyes::kVertices,h,(n+1)*4,
            [&](const char* sha){return d2vr_native_clone::MatchesDigest(fn,(n+1)*4,sha);});
        vi.worldSpecularEye=h==0x293F456Bu && (n+1)*4==948 &&
            d2vr_native_clone::MatchesDigest(fn,948,"ce46fc92b8eb1c017b9da0a97fb5feca3ad8a457f178e52604ea64d73e574121");
        vi.skinnedSpecularEye=h==0x1CB7CEE2u && (n+1)*4==1884 &&
            d2vr_native_clone::MatchesDigest(fn,1884,"e01892e5726d7533b21281e6ad8b11d40f860f25cfaf4181709bc879410ebcba");
        vi.reflectionEye=h==0x12CCC8DBu && (n+1)*4==1284 &&
            d2vr_native_clone::MatchesDigest(fn,1284,"223298007ec4e1942d8e4ec600c508b9e677a2b3afa8f2090047579ea67bcca3");
        vi.videoClip=h==0x7ACDFC64u && (n+1)*4==204 &&
            d2vr_native_clone::MatchesDigest(fn,204,"25b6f6b9468d02ffbf2d3773d944e31b077133d00e43c88f5a35baac7a1c2b53");
        vi.bytecode.assign(fn,fn+n+1);
        vi.tentacleGlow=h==0x7070C5BCu && d2vr_native_clone::MatchesDigest(fn,(n+1)*4,
            "60aa9a279fb5b7f34a688838bd9bbda1d5a52ce1409856fef76c5a5412e8743b");
        AnalyzeVsTokenStream(fn, vi);
        bool hasTable = false;
        int namedWvp = FindNamedMatrix(fn, n + 1, "WorldViewProjection", &hasTable);
        if (hasTable) {
            vi.reflected = true;
            vi.reflectedWvp = namedWvp;
            vi.reflectedStp = FindNamedMatrix(fn, n + 1, "ScreenTextureProjection", nullptr);
            vi.reflectedStp=d2vr_screen_projection::WorldInputRegister(h,(n+1)*4,vi.reflectedStp,
                [&](const char* sha){return d2vr_native_clone::MatchesDigest(fn,(n+1)*4,sha);});
            vi.reflectedPreviousWvp = FindNamedMatrix(fn, n + 1, "PrevWorldProj", nullptr);
        }
        if(d2vr_lit_mask::Admit(h,(n+1)*4,
            [&](const char* sha){return d2vr_native_clone::MatchesDigest(fn,(n+1)*4,sha);})) {
            vi.reflected=true;
            vi.reflectedWvp=0;
            vi.reflectedStp=8;
        }
        if(g_headAttachedTentacles &&
           (h==0x1CB7CEE2u || h==0x34D4EEE8u || h==0xE3259C61u)) {
            // Captured CTAB nests WorldViewProjection under Instance, so the
            // top-level name lookup returns -1. Exact bytecode disassembly
            // proves c0..c3 feeds o0 for all three player tentacle shaders.
            // Without this register identity ApplyShiftToUpload never reaches
            // the head-attached branch, regardless of the hasBones predicate.
            vi.wvpBase=vi.reflectedWvp=0;
            vi.reflected=true;
            Log("[HeadAttachedTentacles] verified VS=%08X WVP=c0 (nested Instance)",h);
        }
        const bool isNew=RememberVertexShader(*out,vi);
        // Diagnostic: dump raw shader bytecode for offline pattern analysis
        {
            static std::atomic<unsigned> s_dumpedShaders{0};
#ifdef D2VR_MATCHED_CAPTURE
            static volatile LONG savedTentacleShaders=0;
            const LONG bit=h==0x34D4EEE8u?1:h==0x1CB7CEE2u?2:h==0xE3259C61u?4:0;
            const bool tentacleShader=bit && !(InterlockedOr(&savedTentacleShaders,bit)&bit);
#else
            const bool tentacleShader = false;
#endif
            const auto dumpIndex=s_dumpedShaders.fetch_add(1,std::memory_order_relaxed);
            if ((dumpIndex < 8 || tentacleShader) && n > 0) {
                char spath[MAX_PATH];
                sprintf_s(spath, "test-output\\shaders\\vs_%04u_%08X.bin", dumpIndex, h);
                CreateDirectoryA("test-output", nullptr);
                CreateDirectoryA("test-output\\shaders", nullptr);
                FILE* sf = nullptr;
                if (fopen_s(&sf, spath, "wb") == 0 && sf) {
                    fwrite(fn, 4, n + 1, sf);
                    fclose(sf);
                    Log("[ShaderDump] %s (%zu tokens)", spath, n + 1);
                }
            }
        }
        static std::atomic<unsigned> s_logged{0};
        const unsigned logLimit=vi.wvpBase>=0 || vi.stpBase>=0?40:15;
        if (isNew && s_logged.load(std::memory_order_relaxed)<logLimit) {
            if(s_logged.fetch_add(1,std::memory_order_relaxed)<logLimit)
                Log("[VS %08X] wvpBase=c%d stpBase=c%d depthOnly=%d bones=%d",
                    h, vi.wvpBase, vi.stpBase, (int)vi.depthOnly, (int)vi.hasBones);
        }
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE Hook_SetVertexShader(IDirect3DDevice9* dev, IDirect3DVertexShader9* sh) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::VertexShader);
#endif
    if(d2vr_stateblock::Active(dev))return g_orig.SetVertexShader(dev,sh);
    d2vr_record_sync::NativeMutation();
    bool published=false;
    bool forwarded=false;
    const auto updateMetadata=[&](bool record){
    RecLockGuard metadata;
    if(!d2vr_record_sync::NativeMutation())return;
    if (record && g_recActive) published=RecEmitBinding(OP_SetVertexShader, 0, (uint32_t)(uintptr_t)sh);
    if (sh) {
        RecLockGuard lock;
        SetActiveVertexShaderMetadata(sh);
        // pointer -> hash map for the traces (once per shader, first 400 shaders)
        static std::unordered_map<const void*, int> s_vsPtrLogged;
        if (g_activeVs && s_vsPtrLogged.size() < 400 && s_vsPtrLogged.emplace(sh, 1).second)
            Log("[VSPtr] %p hash=%08X", (void*)sh, g_activeVs->hash);
    } else {
        SetActiveVertexShaderMetadata(nullptr);
    }
    };
    const auto send=[&]()->HRESULT {
        forwarded=true;
    const HRESULT result=g_orig.SetVertexShader(dev,sh);
    if(FAILED(result))return result;
    updateMetadata(true);
    return result;
    };
    const HRESULT result=d2vr_submission::ForwardBinding(dev,
        (d2vr_submission::requested && d2vr_submission::bindingsRequested)?GetCurrentThreadId():0,
        g_recActive && !g_recOverflow,d2vr_submission::FrameBindings::VertexShader,(uintptr_t)sh,0,0,send,[&](){return published;});
    if(!forwarded)updateMetadata(false); // bind equality does not freeze metadata publication
    return result;
}

// ------------------------------------------------------------- constant injection
static bool IsShadowAtlas(const D3DSURFACE_DESC& rt, const D3DVIEWPORT9& vp) {
    // Observed Darkness II shadow pass: RGB565 square atlas, square subviewport.
    // Camera/G-buffer targets are A8R8G8B8/A16B16G16R16F at full viewport.
    return rt.Format == D3DFMT_R5G6B5 && rt.Width == rt.Height &&
        vp.Width == vp.Height && vp.Width > 0 && vp.Width < rt.Width;
}
struct ShadowPassState {
    IDirect3DDevice9* device=nullptr;
    bool valid=false,shadow=false;
};
static thread_local ShadowPassState g_shadowPassState;
static void InvalidateShadowAtlasPass() { g_shadowPassState.valid=false; }
static bool IsShadowAtlasPass(IDirect3DDevice9* dev) {
    if(g_shadowPassState.valid && g_shadowPassState.device==dev)
        return g_shadowPassState.shadow;
    IDirect3DSurface9* rt = nullptr;
    if (FAILED(dev->GetRenderTarget(0, &rt)) || !rt) return false;
    D3DSURFACE_DESC desc{}; D3DVIEWPORT9 vp{};
    HRESULT a = rt->GetDesc(&desc), b = dev->GetViewport(&vp);
    rt->Release();
    const bool shadow=SUCCEEDED(a) && SUCCEEDED(b) && IsShadowAtlas(desc, vp);
    // Cache only successful reads. Hooks invalidate whenever RT0, viewport or
    // a state block can change the classification, including replay restores.
    if(SUCCEEDED(a) && SUCCEEDED(b)) g_shadowPassState={dev,true,shadow};
    return shadow;
}
static bool SkipLightVolumeShift(const VsInfo* shader) {
    return g_skipLightVsShift && shader && shader->hash == 0x68EEE79Cu;
}

// Returns true if the upload was modified (copies into caller buffer).
// Register semantics (verified from captured runtime traces + extracted shader CTABs):
//   1. Shader analysis / CTAB names: shift exactly the matrix block that feeds o0
//      (WorldViewProjection) and, when verified, the ScreenTextureProjection block.
//   2. Fallback (engine register convention, table at 0x00712800): an upload at c0 with
//      count >= 4 starts with the per-object WorldViewProjection (c0..c3). Nothing else
//      is guessed - c8..c11 of un-analyzed shaders regularly holds LIGHT PARAMETERS
//      (LightViewPosRadius/ShadowParams/light direction) and shifting those corrupts
//      lighting differently per eye (run_40332 trace: c11 held the sun direction).
//   3. A matrix block that merely writes a non-oPos output is only a ScreenTexture
//      Projection when it satisfies STP = WVP * S. Bare viewport-bias/flip matrices are
//      constants and must stay untouched.
static int ActiveWvpRegister(const VsInfo* vi) {
    return (g_projectionFix&1) && vi && vi->reflected?vi->reflectedWvp:
        vi && vi->analyzed?vi->wvpBase:-1;
}
static int ActiveStpRegister(const VsInfo* vi) {
    return (g_projectionFix&1) && vi && vi->reflected?vi->reflectedStp:
        vi && vi->analyzed?vi->stpBase:-1;
}
static bool ApplyShiftToUpload(float* dst, const float* src, UINT start, UINT count,
                               VsInfo* vi, const StereoParams& sp,
                               const d2vr_shader_registers::Reference* registers=nullptr,
                               bool* perspectiveUpload=nullptr) {
    if(perspectiveUpload)*perspectiveUpload=false;
    if (vi && g_diagnosticSkipVs && vi->hash == g_diagnosticSkipVs) return false;

    int wvpBase = -1, stpBase = -1;
    bool namedStp = false, identifiedWvp = false;
    if ((g_projectionFix & 1) && vi && vi->reflected) {
        wvpBase = vi->reflectedWvp;
        stpBase = vi->reflectedStp;
        namedStp = stpBase >= 0;
        identifiedWvp = wvpBase >= 0;
    } else if (vi && vi->analyzed) {
        wvpBase = vi->wvpBase;
        stpBase = vi->stpBase;
        identifiedWvp = wvpBase >= 0;
    }
    bool fallbackWvp = false;
    if (wvpBase < 0 && (!vi || !vi->namedConstants) && start == 0 && count >= 4) {
        // Engine semantic: c0..c3 is the per-object WorldViewProjection. Nothing else is
        // guessed - c8..c11 of un-analyzed shaders regularly holds light parameters
        // (LightViewPosRadius/ShadowParams/light direction) and shifting those corrupts
        // lighting differently per eye (run_40332 trace: c11 held the sun direction).
        // The w-column gate is strict on purpose: blur kernels and packed parameter
        // blocks also land at c0 with a small but nonzero w column.
        const float* m = src;
        const float wlen = std::sqrt(m[3] * m[3] + m[7] * m[7] + m[11] * m[11]);
        if (wlen > 0.2f) {
            fallbackWvp = true;
            wvpBase = 0;
        }
    }

    // Orthographic UI: never gets an eye translation (it floats at screen depth), but the
    // FOV scale IS applied to sprite-style blocks so 2D content keeps the angular size and
    // position it has outside VR. Without it the menu text grows past the visible area and
    // screen-attached effects (the darkness tentacles) sit in the lens periphery once the
    // submission FOV is widened. Fullscreen passes use hardcoded quads or scale ~1
    // matrices and are left alone.
    if (!fallbackWvp && wvpBase >= 0 &&
        (int)start <= wvpBase && (int)(start + count) >= wvpBase + 4) {
        const float* wvp = src + (wvpBase - (int)start) * 4;
        const float perspective = wvp[3] * wvp[3] + wvp[7] * wvp[7] + wvp[11] * wvp[11];
        if (perspective < 1e-8f) {
            float uiX=sp.fovScaleX,uiY=sp.fovScaleY;
#ifdef D2VR_MATCHED_CAPTURE
            NativeCameraUiScale(uiX,uiY);
#endif
            const float lin = std::max(std::fabs(wvp[0]), std::max(std::fabs(wvp[1]),
                 std::max(std::fabs(wvp[4]), std::fabs(wvp[5]))));
            const bool sprite = g_scale2DContent && lin > 0.0f && lin < 0.05f &&
                                (uiX != 1.0f || uiY != 1.0f);
            if (!sprite) return false;
            memcpy(dst, src, sizeof(float) * 4 * count);
            float* matrix = dst + (wvpBase - (int)start) * 4;
            for (int i = 0; i < 4; ++i) {
                matrix[i * 4 + 0] *= uiX;
                matrix[i * 4 + 1] *= uiY;
            }
            ++g_shiftCount;
            return true;
        }
    }

    // WVP reference values for the ScreenTextureProjection identity check.
    float wvpRef[16];
    bool haveWvpRef = false;
    auto* history=vi && !registers?&vi->wvpHistory.ForUpload(g_replayEye>=0,g_recActive,g_wvpHistoryGeneration):nullptr;
    if (wvpBase >= 0 && (int)start <= wvpBase && (int)(start + count) >= wvpBase + 4) {
        memcpy(wvpRef, src + (wvpBase - (int)start) * 4, sizeof(wvpRef));
        haveWvpRef = true;
        if (history) {
            memcpy(history->values,wvpRef,sizeof(history->values));
            history->valid=true;
        }
    } else if(registers) {
        // Rebinding a shader does not restore its former constants. The shared
        // raw bank includes ALL recorded writes, including other shaders,
        // partial updates and passes for which stereo injection was skipped.
        haveWvpRef=registers->valid;
        if(haveWvpRef)std::memcpy(wvpRef,registers->values,sizeof(wvpRef));
    } else if (history && history->valid) {
        memcpy(wvpRef,history->values,sizeof(wvpRef));
        haveWvpRef = true;
    }

    // Exact MotionBlur_16 VS: c0=current WVP, c4=PrevWorldProj; its output
    // subtracts their projected NDC positions. Leaving c4 native creates motion
    // from stereo/FOV changes alone. A shader hash AND reflected register proof
    // limit this experiment to the captured consumer, not arbitrary c4 blocks.
    // Geometric head tracking needs previous-frame headClip history separately.
    // A CTAB name alone is insufficient: if current WVP compensation was
    // deselected, transforming only the previous matrix would create motion.
    const int previousBase = vi ? d2vr_stereo::PreviousProjectionBase(vi->hash,
        wvpBase,vi->reflectedPreviousWvp,g_fixMotionVectorProjection,sp.headGeometry) : -1;
    bool modified = false;
    for (int k = 0; k < (previousBase>=0 ? 3 : 2); ++k) {
        const int b = k==0 ? wvpBase : k==1 ? ((wvpBase==stpBase) ? -1 : stpBase) : previousBase;
        if (b < 0) continue;
        if ((int)start > b || (int)(start + count) < b + 4) continue;
        const float* orig = src + (b - (int)start) * 4;
        // These bytecodes are shared by the player and world objects. Apply
        // the ordinary world transform to every upload here. A draw-time
        // scope below can cancel it only after confirming the actual mesh.

        bool screenProjection = false;
        if (k == 1) {
            if (g_lightingPreset == 7) continue;
            if (namedStp || (haveWvpRef && d2vr_math::IsScreenTextureProjection(orig, wvpRef))) {
                screenProjection = true;
            } else {
                // Not a screen projection: keep previous-frame/secondary projection-like
                // matrices shifting like a WVP, leave constant clip->UV transforms alone.
                const float wlen = std::sqrt(orig[3] * orig[3] + orig[7] * orig[7] +
                                             orig[11] * orig[11]);
                if (wlen <= 0.02f) continue;
            }
        }

        if (!modified) {
            memcpy(dst, src, sizeof(float) * 4 * count);
            modified = true;
        }
        {
            static int s_shiftLog = 0;
            if (s_shiftLog < 6) {
                ++s_shiftLog;
                const float* q0 = orig;
                const float l0 = std::sqrt(q0[0] * q0[0] + q0[4] * q0[4] + q0[8] * q0[8]);
                const float lw = std::sqrt(q0[3] * q0[3] + q0[7] * q0[7] + q0[11] * q0[11]);
                Log("[ShiftDbg] c%d start=%u count=%u | l0=%.3f lw=%.3f px=%.3f | c3.x %.4f -> will add %.4f | sp mode=%d transX=%.3f%s",
                    b, start, count, l0, lw, (lw > 1e-5f) ? l0 / lw : 0.0f,
                    q0[12], ((lw > 1e-5f) ? l0 / lw : 1.0f) * sp.transX, sp.mode, sp.transX,
                    screenProjection ? " (screen-tex-proj)" : (fallbackWvp ? " (fallback)" : ""));
            }
        }
        float* matrix = dst + (b - (int)start) * 4;
        if (screenProjection) d2vr_math::UnbiasScreenTextureProjection(matrix);
        // Only positively identified WVP blocks may refine the projection estimate used
        // for the OpenXR submission FOV.
        StereoParams matrixParams = sp;
        if (k != 0 || screenProjection) {
            matrixParams.jitterAx = matrixParams.jitterAy = 0.0f;
        }
        if (k == 1 && g_lightingPreset == 8) {
            matrixParams.transX = matrixParams.transY = matrixParams.separation = 0.0f;
        }
        ApplyEyeShiftToMatrix(matrix, 4, matrixParams, identifiedWvp && k == 0);
        if(perspectiveUpload && k==0) {
            const float perspective=orig[3]*orig[3]+orig[7]*orig[7]+orig[11]*orig[11];
            *perspectiveUpload=std::isfinite(perspective) && perspective>=1e-8f;
        }
        if (screenProjection) d2vr_math::RebiasScreenTextureProjection(matrix);
        ++g_shiftCount;
    }
    return modified;
}

// Complete identified partial WVP/STP from the current DEVICE bank. Both
// matrices intersect the original upload, so the union has no unknown gaps.
// A 68-row upload can gain at most three missing rows at each end. Keep extra
// stack storage on this uncommon path, rather than every native constant call.
static constexpr UINT kVertexStereoUploadRows=76;
__declspec(noinline) static bool ApplyPartialProjectionUpload(float* dst,const float* src,
        UINT& start,UINT& count,VsInfo* vi,const StereoParams& sp,
        const d2vr_shader_registers::Reference& reference,int base,int auxiliary,bool* perspectiveUpload) {
    UINT first=start,end=start+count;
    for(int matrix:{base,auxiliary})if(matrix>=0) {
        first=(std::min)(first,UINT(matrix));end=(std::max)(end,UINT(matrix)+4);
    }
    if(end-first>kVertexStereoUploadRows)return false;
    float raw[kVertexStereoUploadRows*4];
    // Original payload and its overlapping matrices cover [first,end).
    memcpy(raw+(start-first)*4,src,size_t(count)*16);
    if(base>=0)memcpy(raw+(UINT(base)-first)*4,reference.values,sizeof(reference.values));
    if(auxiliary>=0)memcpy(raw+(UINT(auxiliary)-first)*4,reference.partialValues,sizeof(reference.partialValues));
    if(!ApplyShiftToUpload(dst,raw,first,end-first,vi,sp,&reference,perspectiveUpload))return false;
    start=first;count=end-first;return true;
}
static bool ApplyVertexStereoUpload(float* dst,const float* src,UINT& start,UINT& count,
        VsInfo* vi,const StereoParams& sp,const d2vr_shader_registers::Reference* reference,
        bool* perspectiveUpload=nullptr) {
    const int base=ActiveWvpRegister(vi);
    if(src && reference && count && count<=68 && start<=256 && count<=256-start) {
        const auto partial=[&](int matrix) {
            return matrix>=0 && matrix<=252 && start<UINT(matrix)+4 && start+count>UINT(matrix) &&
                !(start<=UINT(matrix) && start+count>=UINT(matrix)+4);
        };
        const int wvp=reference->valid && partial(base)?base:-1;
        const int auxiliary=reference->partialBase==ActiveStpRegister(vi) &&
            partial(reference->partialBase)?reference->partialBase:-1;
        if(wvp>=0 || auxiliary>=0)
            return ApplyPartialProjectionUpload(dst,src,start,count,vi,sp,*reference,wvp,auxiliary,perspectiveUpload);
    }
    return ApplyShiftToUpload(dst,src,start,count,vi,sp,reference,perspectiveUpload);
}

// ------------------------------------------------------------- recording hooks
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetRenderTarget)(IDirect3DDevice9*, DWORD, IDirect3DSurface9*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_Clear)(IDirect3DDevice9*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetTransform)(IDirect3DDevice9*, D3DTRANSFORMSTATETYPE, const D3DMATRIX*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetViewport)(IDirect3DDevice9*, const D3DVIEWPORT9*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetRenderState)(IDirect3DDevice9*, D3DRENDERSTATETYPE, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetTextureStageState)(IDirect3DDevice9*, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetSamplerState)(IDirect3DDevice9*, DWORD, D3DSAMPLERSTATETYPE, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetScissorRect)(IDirect3DDevice9*, const RECT*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_DrawPrimitive)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_DrawIndexedPrimitive)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_DrawPrimitiveUP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_DrawIndexedPrimitiveUP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetVertexDeclaration)(IDirect3DDevice9*, IDirect3DVertexDeclaration9*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetFVF)(IDirect3DDevice9*, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetVSConstI)(IDirect3DDevice9*, UINT, const int*, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetVSConstB)(IDirect3DDevice9*, UINT, const BOOL*, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetStreamSource)(IDirect3DDevice9*, UINT, IDirect3DVertexBuffer9*, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetStreamSourceFreq)(IDirect3DDevice9*, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetIndices)(IDirect3DDevice9*, IDirect3DIndexBuffer9*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetPixelShader)(IDirect3DDevice9*, IDirect3DPixelShader9*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetPSConstF)(IDirect3DDevice9*, UINT, const float*, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetPSConstI)(IDirect3DDevice9*, UINT, const int*, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_SetPSConstB)(IDirect3DDevice9*, UINT, const BOOL*, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PFN_StretchRect)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const RECT*, D3DTEXTUREFILTERTYPE);
typedef HRESULT(STDMETHODCALLTYPE* PFN_ColorFill)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, D3DCOLOR);
typedef HRESULT(STDMETHODCALLTYPE* PFN_UpdateSurface)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const POINT*);
typedef HRESULT(STDMETHODCALLTYPE* PFN_UpdateTexture)(IDirect3DDevice9*, IDirect3DBaseTexture9*, IDirect3DBaseTexture9*);

static HRESULT STDMETHODCALLTYPE Hook_SetRenderTarget(IDirect3DDevice9* dev, DWORD idx, IDirect3DSurface9* s) {
    // A depth capture restores the same snapshot before resuming replay.
    if(d2vr_stateblock::Restoring(dev))return g_orig.SetRenderTarget(dev,idx,s);
    d2vr_record_sync::NativeMutation();
    if(idx==0) InvalidateShadowAtlasPass();
    if (d2vr_trace::g_enabled) {
        d2vr_trace::Emit(GetTickCount64(), GetCurrentThreadId(), "SetRenderTarget", 0,
                         (uint32_t)g_rec.size(), dev, s, nullptr, idx, nullptr, 0, "");
    }
    if (g_recActive) {
        RecEmit(OP_SetRenderTarget, 0, idx, (uint32_t)(uintptr_t)s);
        // A disabled readback must not retain any native RT, including across
        // resolution/level changes. Retain surface identity too while enabled;
        // a released surface wrapper address must not alias a later RT.
        CollectLightReadbackTarget(s);
    }
    return RecordLiveResult(g_orig.SetRenderTarget(dev, idx, s));
}
static HRESULT STDMETHODCALLTYPE Hook_Clear(IDirect3DDevice9* dev, DWORD count, const D3DRECT* rects,
                                            DWORD flags, D3DCOLOR color, float z, DWORD st) {
    d2vr_record_sync::NativeMutation();
    // Clear is legal outside BeginScene. Capture its pre-state and command
    // before the native call, rather than losing the next frame's background.
    RecordPreSceneWrite(dev);
    if (g_recActive && rects && count) {
        RecEmitData(OP_Clear,rects,sizeof(D3DRECT)*count,flags,color,(uint32_t&)z,st,{},4,count);
    } else if (g_recActive) {
        RecEmit(OP_Clear, 0, flags, color, (uint32_t&)z, st);
    }
    return RecordLiveResult(g_orig.Clear(dev, count, rects, flags, color, z, st));
}
static HRESULT STDMETHODCALLTYPE Hook_SetTransform(IDirect3DDevice9* dev, D3DTRANSFORMSTATETYPE st, const D3DMATRIX* m) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetTransform(dev,st,m);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) RecEmitData(OP_SetTransform,m,sizeof(D3DMATRIX),st,0,0,0,{},1,0);
    return RecordLiveResult(g_orig.SetTransform(dev, st, m));
}
static HRESULT STDMETHODCALLTYPE Hook_SetViewport(IDirect3DDevice9* dev, const D3DVIEWPORT9* vp) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetViewport(dev,vp);
    d2vr_record_sync::NativeMutation();
    InvalidateShadowAtlasPass();
    if (g_recActive) RecEmitData(OP_SetViewport,vp,sizeof(D3DVIEWPORT9),0,0,0,0,{},0,0);
    return RecordLiveResult(g_orig.SetViewport(dev, vp));
}
static HRESULT STDMETHODCALLTYPE Hook_SetClipPlane(IDirect3DDevice9* dev, DWORD index, const float* plane) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetClipPlane(dev,index,plane);
    d2vr_record_sync::NativeMutation();
    if (g_recActive && plane) RecEmitData(OP_SetClipPlane, plane, sizeof(float)*4, index);
    return RecordLiveResult(g_orig.SetClipPlane(dev, index, plane));
}
static bool IsConstantRenderStateBinding(unsigned state,unsigned value);
static HRESULT STDMETHODCALLTYPE Hook_SetRenderState(IDirect3DDevice9* dev, D3DRENDERSTATETYPE st, DWORD v) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::RenderState);
#endif
    if(d2vr_stateblock::Active(dev))return g_orig.SetRenderState(dev,st,v);
    d2vr_record_sync::NativeMutation();
    if(d2vr_submission::requested && d2vr_submission::materialsRequested){
        bool published=false;
        const auto send=[&]()->HRESULT{
            const HRESULT result=RecordLiveResult(g_orig.SetRenderState(dev,st,v));
            if(SUCCEEDED(result) && g_recActive)
                published=RecEmitBinding(OP_SetRenderState,0,st,v);
            return result;
        };
        return d2vr_submission::ForwardMaterialScalar(dev,GetCurrentThreadId(),
            g_recActive && !g_recOverflow,
            IsConstantRenderStateBinding(unsigned(st),v)?d2vr_submission::MaterialScalars::Render(unsigned(st)):-1,
            v,send,[&](){return published;});
    }
    if (g_recActive) RecEmit(OP_SetRenderState, 0, st, v);
    return RecordLiveResult(g_orig.SetRenderState(dev, st, v));
}
static HRESULT STDMETHODCALLTYPE Hook_SetTextureStageState(IDirect3DDevice9* dev, DWORD stage, D3DTEXTURESTAGESTATETYPE t, DWORD v) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetTextureStageState(dev,stage,t,v);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) RecEmit(OP_SetTextureStageState, 0, stage, t, v);
    return RecordLiveResult(g_orig.SetTextureStageState(dev, stage, t, v));
}
// Increase only an existing anisotropic filter's quality budget. Do not alter
// point/linear filtering, mip selection or postprocessing texture coordinates.
static DWORD ResolveSamplerValue(IDirect3DDevice9* dev, D3DSAMPLERSTATETYPE t, DWORD v) {
    if (g_submitMode != 4 || t != D3DSAMP_MAXANISOTROPY) return v;
    if (g_samplerCapsCacheEnabled)
        return d2vr_sampling::g_samplerCapsCache.Resolve(dev, v, (DWORD)g_textureAnisotropy);
    // Exact legacy resolver when the isolated cache experiment is OFF.
    D3DCAPS9 caps{};
    if (FAILED(dev->GetDeviceCaps(&caps)) || caps.MaxAnisotropy < 1) return v;
    return std::min(caps.MaxAnisotropy, std::max(v, (DWORD)g_textureAnisotropy));
}

static HRESULT STDMETHODCALLTYPE Hook_SetSamplerState(IDirect3DDevice9* dev, DWORD smp, D3DSAMPLERSTATETYPE t, DWORD v) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::SamplerState);
#endif
    if(d2vr_stateblock::Active(dev))return g_orig.SetSamplerState(dev,smp,t,v);
    d2vr_record_sync::NativeMutation();
    v = ResolveSamplerValue(dev, t, v);
    if(d2vr_submission::requested && d2vr_submission::materialsRequested){
        bool published=false;
        const auto send=[&]()->HRESULT{
            const HRESULT result=RecordLiveResult(g_orig.SetSamplerState(dev,smp,t,v));
            if(SUCCEEDED(result) && g_recActive)
                published=RecEmitBinding(OP_SetSamplerState,0,smp,t,v);
            return result;
        };
        return d2vr_submission::ForwardMaterialScalar(dev,GetCurrentThreadId(),
            g_recActive && !g_recOverflow,d2vr_submission::MaterialScalars::Sampler(smp,unsigned(t)),
            v,send,[&](){return published;});
    }
    if (g_recActive) RecEmit(OP_SetSamplerState, 0, smp, t, v);
    return RecordLiveResult(g_orig.SetSamplerState(dev, smp, t, v));
}
// A MAXANISOTROPY budget alone leaves LINEAR minification bilinear. Restrict
// promotion to one bytecode-verified world diffuse sampler and restore it at
// the draw boundary. OFF has no driver queries or additional recorded events.
struct WorldDiffuseScope {
    d2vr_sampling::ScopedDiffuseFilter filter;
    bool applied = false;
    explicit WorldDiffuseScope(IDirect3DDevice9* dev) {
        if (!g_worldDiffuseAnisotropy || g_submitMode != 4 || g_stereoMode != 1 ||
            !g_activeVs || g_activeVs->hash != 0x293F456Bu) return;
        IDirect3DPixelShader9* ps = nullptr;
        if (FAILED(dev->GetPixelShader(&ps)) || !ps) return;
        const bool selected = d2vr_sampling::IsWorldDiffuseMaterial(g_activeVs->hash,
            g_pixelShaders.Lookup(ps).hash);
        ps->Release();
        if (!selected) return;
        bool corrected=false;
        if(d2vr_submission::materialsRequested){
            d2vr_submission::Epoch::Bypass raw(d2vr_submission::gate);
            corrected=filter.Apply(dev,g_orig.SetSamplerState,g_textureAnisotropy);
        }else corrected=filter.Apply(dev,g_orig.SetSamplerState,g_textureAnisotropy);
        if(!corrected)return;
        applied = true;
        static unsigned reported = 0;
        if (reported++ < 4) Log("[WorldDiffuse] applied eye=%d sampler=0 min=ANISOTROPIC; restored after draw", g_replayEye < 0 ? 0 : g_replayEye);
    }
    ~WorldDiffuseScope(){
        if(applied && d2vr_submission::materialsRequested){
            d2vr_submission::Epoch::Bypass raw(d2vr_submission::gate);
            filter.Restore();
        }
    }
};
struct SkinMipScope {
    d2vr_sampling::ScopedSkinMipFilter filter;
    bool applied=false;
    explicit SkinMipScope(IDirect3DDevice9* device) {
        if(!g_skinMipFilter || g_submitMode!=4 || g_stereoMode!=1 || !g_activeVs ||
           !d2vr_sampling::IsFirstPersonSkin(g_activeVs->hash,g_pixelShaders.Lookup(g_boundPs).hash))return;
        if(d2vr_submission::materialsRequested){
            d2vr_submission::Epoch::Bypass raw(d2vr_submission::gate);
            applied=filter.Apply(device,g_orig.SetSamplerState);
        }else applied=filter.Apply(device,g_orig.SetSamplerState);
        static unsigned reported=0;
        if(applied && reported++<4)Log("[SkinMipFilter] applied eye=%d s2 mip=LINEAR; restored after draw",g_replayEye<0?0:g_replayEye);
    }
    ~SkinMipScope(){
        if(applied && d2vr_submission::materialsRequested){
            d2vr_submission::Epoch::Bypass raw(d2vr_submission::gate);
            filter.Restore();
        }
    }
};
// The player tentacle and world characters share all three skinned shaders.
// A WVP c3 test alone incorrectly head-attached enemies in the 9dfb2c1 VR
// trial. The captured player mesh instead has a 302920-byte VB, 213588-byte
// IB, stride 40 and these seven stream byte offsets in both eyes. Check the
// bound resources at the actual DIP, after all state-block restores, before
// cancelling the world head transform. Any mismatch keeps the ordinary world
// pose. The four smaller headless tendrils use a separate 53120-byte VB and
// 11520-byte IB at offset zero (captured eye draws 7..10), with a distinct
// camera-local c3=(-0.2,-0.1) signature. Match the complete resource pair and
// matrix signature before extending the same correction to them. This
// profile-specific opt-in leaves the default renderer unchanged.
// Resource-owned identity: no pointer cache survives texture destruction.
static const GUID kTentacleGlowDigest={0x6bd7c210,0x9d01,0x4aa1,{0xb4,0x22,0x42,0x5c,0xa6,0x19,0xb7,0xf0}};
static uint32_t TentacleGlowTextureDigest(IDirect3DBaseTexture9* texture) {
    if(!texture || texture->GetType()!=D3DRTYPE_TEXTURE || texture->GetLevelCount()!=1)return 0;
    uint32_t digest=0;DWORD bytes=sizeof(digest);
    if(SUCCEEDED(texture->GetPrivateData(kTentacleGlowDigest,&digest,&bytes)) && bytes==sizeof(digest))return digest;
    auto tex=static_cast<IDirect3DTexture9*>(texture);D3DSURFACE_DESC desc{};D3DLOCKED_RECT locked{};
    if(FAILED(tex->GetLevelDesc(0,&desc)) || desc.Width!=256 || desc.Height!=256 || desc.Format!=D3DFMT_DXT1)return 0;
    const HRESULT lock=tex->LockRect(0,&locked,nullptr,D3DLOCK_READONLY);
    if(SUCCEEDED(lock)) {
        if(locked.pBits && locked.Pitch>=512) {
            digest=2166136261u;
            for(unsigned row=0;row<64;++row)for(unsigned col=0;col<512;++col){digest^=static_cast<const BYTE*>(locked.pBits)[row*locked.Pitch+col];digest*=16777619u;}
        }
        tex->UnlockRect(0);
    }
    texture->SetPrivateData(kTentacleGlowDigest,&digest,sizeof(digest),0);
    static unsigned reports=0;if(reports++<8)Log("[TentacleGlow] texture=%08X lock=%08X pool=%u",digest,unsigned(lock),unsigned(desc.Pool));
    return digest;
}
struct TentacleHeadScope {
    IDirect3DDevice9* dev=nullptr;
    float original[16]{};
    bool applied=false;
    explicit TentacleHeadScope(IDirect3DDevice9* device) : dev(device) {
        if(!g_headAttachedTentacles || !dev || g_submitMode!=4 || g_stereoMode!=1 ||
           !g_activeVs) return;
        if(g_activeVs->tentacleGlow) {
            // Pixel provenance: native FP eye sprite at half-size colour RT,
            // VS7070C5BC / PS594C16EE. World particles and UI share this VS;
            // require the FP depth range, perspective matrix and glow texture.
            if(g_activePsHash!=0x594C16EEu || !NativeTentacleHeadAttachmentAllowed())return;
            const auto sp=MakeEyeParams(g_replayEye<0?0:g_replayEye);
            D3DVIEWPORT9 vp{};
            if(!sp.headGeometry || FAILED(dev->GetViewport(&vp)) || vp.MinZ!=0 ||
               vp.MaxZ>.050001f || vp.MaxZ<=0 ||
               FAILED(dev->GetVertexShaderConstantF(0,original,4)))return;
            const float perspective=original[3]*original[3]+original[7]*original[7]+original[11]*original[11];
            if(!std::isfinite(perspective) || perspective<.2f)return;
            IDirect3DBaseTexture9* texture=nullptr;
            if(FAILED(dev->GetTexture(0,&texture)) || !texture)return;
            const uint32_t digest=TentacleGlowTextureDigest(texture);
            texture->Release();
            static uint32_t reported=0;
            if(digest && reported!=digest){reported=digest;Log("[TentacleGlow] native sprite texture=%08X size=256x256 DXT1",digest);}
            if(digest!=0x2ECBF95Du)return; // measured native eye-glow DXT1 payload
            float attached[16];d2vr_math::Multiply(original,sp.inverseHeadClip,attached);
            d2vr_submission::Invalidate();
            applied=true; // Restore even if a driver reports a partially applied failure.
            const HRESULT hr=g_orig.SetVertexShaderConstantF(dev,0,attached,4);
            static unsigned corrected[2]{};const int eye=g_replayEye<0?0:g_replayEye;
            if(SUCCEEDED(hr) && corrected[eye]++<2)Log("[TentacleGlow] corrected eye=%d; exact texture, draw-scoped WVP restore",eye);
            return;
        }
        if(g_activeVs->hash!=0x1CB7CEE2u &&
                            g_activeVs->hash!=0x34D4EEE8u &&
                            g_activeVs->hash!=0xE3259C61u) return;
        // Keep the tentacle and its native-held target in the same world space.
        // This does not change target physics, its transform, or human hand IK.
        if(!NativeTentacleHeadAttachmentAllowed()) return;
        const StereoParams sp=MakeEyeParams(g_replayEye<0?0:g_replayEye);
        if(!sp.headGeometry || IsShadowAtlasPass(dev)) return;
        IDirect3DVertexBuffer9* vb=nullptr;
        IDirect3DIndexBuffer9* ib=nullptr;
        UINT offset=0,stride=0;
        if(FAILED(dev->GetStreamSource(0,&vb,&offset,&stride)) || !vb) return;
        // Reject unrelated streams before querying another COM resource. Shared
        // skinned shaders are frequent on world characters; no cache or inferred
        // ownership is needed to eliminate these unnecessary descriptor calls.
        if(stride!=40 || !(offset==0 || offset==2640 || offset==120400 || offset==158040 ||
                          offset==160920 || offset==267560 || offset==285240)) {
            vb->Release();return;
        }
        D3DVERTEXBUFFER_DESC vd{};D3DINDEXBUFFER_DESC id{};
        const bool vertexGeometry=SUCCEEDED(vb->GetDesc(&vd)) &&
            (vd.Size==302920 || (vd.Size==53120 && offset==0 && g_activeVs->hash==0x1CB7CEE2u));
        vb->Release();
        if(!vertexGeometry || FAILED(dev->GetIndices(&ib)) || !ib)return;
        const bool smallTendril=vd.Size==53120;
        const bool geometry=SUCCEEDED(ib->GetDesc(&id)) &&
            id.Size==(smallTendril?11520u:213588u);
        ib->Release();
        if(!geometry || FAILED(dev->GetVertexShaderConstantF(0,original,4))) return;
        float attached[16];d2vr_math::Multiply(original,sp.inverseHeadClip,attached);
        // After cancellation, the captured camera-local WVP has c3.z/w near
        // (-0.1,0) for the large mesh or (-0.2,-0.1) for the four tendrils.
        // This secondary gate rejects a buffer recycled for another model.
        if(!std::isfinite(attached[12]) || !std::isfinite(attached[13]) ||
           !std::isfinite(attached[14]) || !std::isfinite(attached[15]) ||
           std::fabs(attached[12])>=0.15f || std::fabs(attached[13])>=0.15f ||
           (smallTendril ? (attached[14]<=-0.25f || attached[14]>=-0.15f ||
                             attached[15]<=-0.15f || attached[15]>=-0.05f)
                         : (attached[14]<=-0.16f || attached[14]>=-0.06f ||
                            std::fabs(attached[15])>=0.05f))) return;
        d2vr_submission::Invalidate();
        applied=SUCCEEDED(g_orig.SetVertexShaderConstantF(dev,0,attached,4));
        if(applied) {
            static volatile LONG reported=0;
            if(InterlockedIncrement(&reported)<=4)
                Log("[HeadAttachedTentacles] mesh-scoped eye=%d VS=%08X VB=%u IB=%u offset=%u",
                    g_replayEye<0?0:g_replayEye,g_activeVs->hash,vd.Size,id.Size,offset);
        }
    }
    ~TentacleHeadScope() {
        if(applied){d2vr_submission::Invalidate();g_orig.SetVertexShaderConstantF(dev,0,original,4);}
    }
};
// Correct NDC only with the matching geometric-head inverse. A native/cinema
// draw uses its original depth-scaled tuple; restore the private selector.
struct ShadowClipScope {
    IDirect3DDevice9* dev;
    float original[4]{};
    bool touched=false;
    explicit ShadowClipScope(IDirect3DDevice9* device):dev(device) {
        const auto pixel=g_pixelShaders.Lookup(g_boundPs);
        const bool shadow=g_shadowClipCoordinates && pixel.shadowClip;
        const bool fog=pixel.compositeHeightCoordinates;
        if(!shadow && !fog)return;
        if(FAILED(dev->GetPixelShaderConstantF(223,original,1)))return;
        const auto sp=MakeEyeParams(g_replayEye<0?0:g_replayEye);
        const bool matchingInverse=(shadow && g_activePsInverse==27) ||
            (fog && g_activePsInverse==10 && g_activeVs && g_activeVs->hash==0x24E3903Du);
        const float selector[4]={sp.headGeometry && sp.mode==0 && (g_projectionFix&2) &&
            !g_noInvProj && (g_lightingPreset==-1 || g_lightingPreset==0) && matchingInverse ? 1.f : 0.f,0,0,0};
        d2vr_submission::Invalidate();
        touched=true;
        g_orig.SetPixelShaderConstantF(dev,223,selector,1);
    }
    ~ShadowClipScope(){if(touched){d2vr_submission::Invalidate();g_orig.SetPixelShaderConstantF(dev,223,original,1);}}
};
// Opt-in, exact shader pair only. Use the actual DEVICE WVP at the draw,
// including inherited/partial writes; raw bank supplies an independent native
// c8 ownership check. No guessed c8 convention for other shader families.
struct ReflectionEyeScope {
    IDirect3DDevice9* dev=nullptr;
    float original[4]{};
    bool touched=false;
    explicit ReflectionEyeScope(IDirect3DDevice9* device):dev(device) {
        if(!dev || g_submitMode!=4 || g_stereoMode!=1 || !g_activeVs)return;
        const auto pixel=g_pixelShaders.Lookup(g_boundPs);
        const bool lightMap=g_activeVs->worldSpecularEye && pixel.worldSpecularEye;
        const bool skinned=g_activeVs->skinnedSpecularEye && pixel.skinnedSpecularEye;
        const bool cube=g_reflectionEyeExperiment && g_activeVs->reflectionEye && pixel.reflectionEye;
        const bool audited=g_activeVs->auditedMaterialEye && pixel.auditedMaterialEye &&
            d2vr_material_eyes::Pair(g_activeVs->hash,pixel.hash);
        if(!lightMap && !skinned && !cube && !audited)return;
        const auto sp=MakeEyeParams(g_replayEye<0?0:g_replayEye);
        if(!sp.headGeometry || IsShadowAtlasPass(dev))return;
        const auto& raw=g_replayEye<0?g_vsConstantHistory.live:g_vsConstantHistory.replay;
        float native[16];
        if(!raw.Matrix(0,native) || !(raw.valid[0]&(uint64_t(1)<<8)))return;
        float actual[36];
        if(FAILED(dev->GetVertexShaderConstantF(0,actual,9)))return;
        // The temporary setter must restore the actual device value, even if
        // it differs from raw history. A disagreement is rejected, not hidden.
        if(std::memcmp(actual+32,raw.values+32,sizeof(original)))return;
        float corrected[4];
        if(!d2vr_reflection_eye::Correct(native,actual,actual+32,corrected))return;
        std::memcpy(original,actual+32,sizeof(original));
        d2vr_submission::Invalidate();
        touched=true;
        const auto result=g_orig.SetVertexShaderConstantF(dev,8,corrected,1);
        if(SUCCEEDED(result)) {
            static unsigned reported=0;
            if(reported++<4)Log("[MaterialEye] eye=%d VS=%08X PS=%08X c8 corrected; exact consumer, scoped restore",g_replayEye<0?0:g_replayEye,g_activeVs->hash,pixel.hash);
            static unsigned skinnedReported=0;
            if(skinned && skinnedReported++<4)Log("[MaterialEyeSkinned] eye=%d VS=%08X PS=%08X c8 corrected; scoped restore",g_replayEye<0?0:g_replayEye,g_activeVs->hash,pixel.hash);
            // One bounded report per audited VS, both eyes; repeated draws do not emit logs.
            static uint32_t auditedSeen[2][32]{};static unsigned auditedCount[2]{};
            const int eye=g_replayEye<0?0:g_replayEye;
            if(audited && auditedCount[eye]<32 &&
               std::find(auditedSeen[eye],auditedSeen[eye]+auditedCount[eye],g_activeVs->hash)==auditedSeen[eye]+auditedCount[eye]) {
                auditedSeen[eye][auditedCount[eye]++]=g_activeVs->hash;
                Log("[MaterialEyeAudit] eye=%d VS=%08X PS=%08X corrected; exact pair and raw ownership verified",eye,g_activeVs->hash,pixel.hash);
            }
        }
    }
    ~ReflectionEyeScope() {
        if(touched){d2vr_submission::Invalidate();g_orig.SetVertexShaderConstantF(dev,8,original,1);}
    }
};
// Keep C++ restoration scopes outside Replay's existing SEH boundary.
static bool SkipShadowDrawForTest(IDirect3DDevice9* dev) {
    if(!g_skipShadowAtlasDraws || !IsShadowAtlasPass(dev)) return false;
    static thread_local unsigned long long live=0,replay=0;
    static thread_local ULONGLONG next=0;
    if(g_replayEye<0) ++live; else ++replay;
    const auto now=GetTickCount64();
    if(now>=next) {
        next=now+2000;
        Log("[ShadowDrawTest] skippedLive=%llu skippedReplay=%llu; atlas clears/state/CPU preparation retained",live,replay);
    }
    return true;
}
static bool SkipObjectDrawForTest(D3DPRIMITIVETYPE type,UINT primitives) {
    if(!g_skipObjectDraws || primitives<=2 ||
       (type!=D3DPT_TRIANGLELIST && type!=D3DPT_TRIANGLESTRIP && type!=D3DPT_TRIANGLEFAN)) return false;
    static thread_local unsigned long long live=0,replay=0;
    static thread_local ULONGLONG next=0;
    if(g_replayEye<0) ++live; else ++replay;
    const auto now=GetTickCount64();
    if(now>=next) {
        next=now+2000;
        Log("[ObjectDrawTest] skippedLive=%llu skippedReplay=%llu; triangle batches >2, includes world; native preparation/state/recording retained",live,replay);
    }
    return true;
}
static void NoteRecordedWorldDraw() {
    if(g_hadWorldDrawThisFrame || g_replayEye>=0 || !g_had3DCameraThisFrame ||
       !g_activeVs || g_activeVs->depthOnly || ActiveWvpRegister(g_activeVs)!=0 ||
       g_skipObjectDraws || g_skipShadowAtlasDraws)return;
    float matrix[16];
    if(!g_vsConstantHistory.live.Matrix(0,matrix))return;
    const float perspective=matrix[3]*matrix[3]+matrix[7]*matrix[7]+matrix[11]*matrix[11];
    if(std::isfinite(perspective) && perspective>=1e-8f)g_hadWorldDrawThisFrame=true;
}
// Native first-person geometry uses the compressed 0..0.05 depth range.
// Orthographic Flash/UI and world/shadow passes must remain untouched.
static bool HideMenuFirstPerson(IDirect3DDevice9* dev) {
    if(!g_headGeometry || !g_in3DGameplayMode || !NativeMenuPresentationActive() || !g_activeVs)return false;
    D3DVIEWPORT9 vp{};float matrix[16];
    const int base=g_activeVs->wvpBase>=0 ? g_activeVs->wvpBase:0;
    if(FAILED(dev->GetViewport(&vp)) || vp.MinZ!=0 || vp.MaxZ<=0 || vp.MaxZ>.050001f ||
       FAILED(dev->GetVertexShaderConstantF(base,matrix,4)))return false;
    const float perspective=matrix[3]*matrix[3]+matrix[7]*matrix[7]+matrix[11]*matrix[11];
    const bool hide=std::isfinite(perspective) && perspective>.2f;
    static unsigned reports[2]{};const int eye=g_replayEye<0?0:g_replayEye;
    if(hide && reports[eye]++<2)Log("[MenuFirstPerson] hidden eye=%d VS=%08X; FP depth and perspective only",eye,g_activeVs->hash);
    return hide;
}
static HRESULT DrawPrimitiveWithDiffuse(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t, UINT sv, UINT pc) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::DrawTotal);
#endif
    if(SkipObjectDrawForTest(t,pc)) return D3D_OK;
    if(SkipShadowDrawForTest(dev)) return D3D_OK;
    if(HideMenuFirstPerson(dev)) return D3D_OK;
    if(g_replayEye<0) d2vr_pipeline_warmup::ObserveDraw(dev,g_boundVs,g_boundPs);
    const WorldDiffuseScope diffuse(dev);
    const SkinMipScope skinMip(dev);
    const ShadowClipScope shadowClip(dev);
    const TentacleHeadScope tentacle(dev);
    // Eye-dependent material parameters must use the final attached-mesh WVP.
    const ReflectionEyeScope reflection(dev);
#ifdef D2VR_MATCHED_CAPTURE
    MatchedCaptureDraw(dev,g_replayEye<0?0:g_replayEye,diffuse.applied);
#endif
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope driverMeasured(d2vr_hook_cost::DrawDriver);
    d2vr_command_history::Scope command(dev,d2vr_command_history::Draw,g_replayEye,0,t,sv,pc);
    return ObserveVideoDrawResult(dev,command.Finish(g_orig.DrawPrimitive(dev, t, sv, pc)));
#else
    return ObserveVideoDrawResult(dev,g_orig.DrawPrimitive(dev, t, sv, pc));
#endif
}
static HRESULT DrawIndexedPrimitiveWithDiffuse(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t, INT bvi, UINT mvi, UINT nv, UINT si, UINT pc) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::DrawTotal);
#endif
    if(SkipObjectDrawForTest(t,pc)) return D3D_OK;
    if(SkipShadowDrawForTest(dev)) return D3D_OK;
    if(HideMenuFirstPerson(dev)) return D3D_OK;
    if(g_replayEye<0) d2vr_pipeline_warmup::ObserveDraw(dev,g_boundVs,g_boundPs);
    const WorldDiffuseScope diffuse(dev);
    const SkinMipScope skinMip(dev);
    const ShadowClipScope shadowClip(dev);
    const TentacleHeadScope tentacle(dev);
    // Eye-dependent material parameters must use the final attached-mesh WVP.
    const ReflectionEyeScope reflection(dev);
#ifdef D2VR_MATCHED_CAPTURE
    MatchedCaptureDraw(dev,g_replayEye<0?0:g_replayEye,diffuse.applied);
#endif
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope driverMeasured(d2vr_hook_cost::DrawDriver);
    d2vr_command_history::Scope command(dev,d2vr_command_history::DrawIndexed,g_replayEye,0,t,uint32_t(bvi),mvi,nv,si,pc);
    return ObserveVideoDrawResult(dev,command.Finish(g_orig.DrawIndexedPrimitive(dev, t, bvi, mvi, nv, si, pc)));
#else
    return ObserveVideoDrawResult(dev,g_orig.DrawIndexedPrimitive(dev, t, bvi, mvi, nv, si, pc));
#endif
}
static HRESULT DrawPrimitiveUPWithDiffuse(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t, UINT pc, const void* vb, UINT stride) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::DrawTotal);
#endif
    if(SkipObjectDrawForTest(t,pc)) return D3D_OK;
    if(SkipShadowDrawForTest(dev)) return D3D_OK;
    if(HideMenuFirstPerson(dev)) return D3D_OK;
    if(g_replayEye<0) d2vr_pipeline_warmup::ObserveDraw(dev,g_boundVs,g_boundPs);
    const WorldDiffuseScope diffuse(dev);
    const SkinMipScope skinMip(dev);
    const ShadowClipScope shadowClip(dev);
    const TentacleHeadScope tentacle(dev);
    // Eye-dependent material parameters must use the final attached-mesh WVP.
    const ReflectionEyeScope reflection(dev);
#ifdef D2VR_MATCHED_CAPTURE
    MatchedCaptureDraw(dev,g_replayEye<0?0:g_replayEye,diffuse.applied);
#endif
    d2vr_submission::InvalidateBindings();
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope driverMeasured(d2vr_hook_cost::DrawDriver);
    d2vr_command_history::Scope command(dev,d2vr_command_history::DrawUP,g_replayEye,0,t,pc,stride);
    const HRESULT result=ObserveVideoDrawResult(dev,command.Finish(g_orig.DrawPrimitiveUP(dev, t, pc, vb, stride)));
    d2vr_submission::InvalidateBindings();return result;
#else
    const HRESULT result=ObserveVideoDrawResult(dev,g_orig.DrawPrimitiveUP(dev, t, pc, vb, stride));
    d2vr_submission::InvalidateBindings();return result;
#endif
}
static HRESULT DrawIndexedPrimitiveUPWithDiffuse(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t, UINT mvi, UINT nv, UINT pc, const void* ib, D3DFORMAT fmt, const void* vb, UINT stride) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::DrawTotal);
#endif
    if(SkipObjectDrawForTest(t,pc)) return D3D_OK;
    if(SkipShadowDrawForTest(dev)) return D3D_OK;
    if(HideMenuFirstPerson(dev)) return D3D_OK;
    if(g_replayEye<0) d2vr_pipeline_warmup::ObserveDraw(dev,g_boundVs,g_boundPs);
    const WorldDiffuseScope diffuse(dev);
    const SkinMipScope skinMip(dev);
    const ShadowClipScope shadowClip(dev);
    const TentacleHeadScope tentacle(dev);
    // Eye-dependent material parameters must use the final attached-mesh WVP.
    const ReflectionEyeScope reflection(dev);
#ifdef D2VR_MATCHED_CAPTURE
    MatchedCaptureDraw(dev,g_replayEye<0?0:g_replayEye,diffuse.applied);
#endif
    d2vr_submission::InvalidateBindings();
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope driverMeasured(d2vr_hook_cost::DrawDriver);
    d2vr_command_history::Scope command(dev,d2vr_command_history::DrawIndexedUP,g_replayEye,0,t,mvi,nv,pc,fmt,stride);
    const HRESULT result=ObserveVideoDrawResult(dev,command.Finish(g_orig.DrawIndexedPrimitiveUP(dev, t, mvi, nv, pc, ib, fmt, vb, stride)));
    d2vr_submission::InvalidateBindings();return result;
#else
    const HRESULT result=ObserveVideoDrawResult(dev,g_orig.DrawIndexedPrimitiveUP(dev, t, mvi, nv, pc, ib, fmt, vb, stride));
    d2vr_submission::InvalidateBindings();return result;
#endif
}
static HRESULT STDMETHODCALLTYPE Hook_SetScissorRect(IDirect3DDevice9* dev, const RECT* r) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetScissorRect(dev,r);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) {
        if (r) RecEmitData(OP_SetScissorRect,r,sizeof(RECT),0,0,0,0,{},0,1);
        else RecEmit(OP_SetScissorRect, 0);
    }
    return RecordLiveResult(g_orig.SetScissorRect(dev, r));
}

struct UiClipState { RECT rect; DWORD enabled; bool applied; };

// FOV scaling must also scale the original viewport clip. Otherwise widgets
// deliberately parked beyond NDC y=1 (the unused BOSS NAME bars) become visible.
// Restrict this to the observed UI VS and an orthographic sprite matrix.
static UiClipState BeginScaledUiClip(IDirect3DDevice9* dev) {
    UiClipState state{};
    if (!g_clipScaledUi || !g_scale2DContent || g_submitMode != 4 || g_stereoMode != 1 ||
        !g_activeVs || g_activeVs->hash != 0x7070C5BCu) return state;
    StereoParams sp = MakeEyeParams(g_replayEye >= 0 ? g_replayEye : 0);
#ifdef D2VR_MATCHED_CAPTURE
    NativeCameraUiScale(sp.fovScaleX,sp.fovScaleY);
#endif
    if (sp.fovScaleX >= 1 && sp.fovScaleY >= 1) return state;
    float m[16]; D3DVIEWPORT9 vp{};
    if (FAILED(dev->GetVertexShaderConstantF(0, m, 4)) ||
        m[3]*m[3] + m[7]*m[7] + m[11]*m[11] >= 1e-8f ||
        std::fabs(m[15]-1) > 1e-5f ||
        std::max(std::fabs(m[0]), std::max(std::fabs(m[1]),
            std::max(std::fabs(m[4]), std::fabs(m[5])))) >= 0.05f ||
        FAILED(dev->GetViewport(&vp)) || FAILED(dev->GetScissorRect(&state.rect)) ||
        FAILED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &state.enabled))) return state;
    // Pixel centres follow D3D9's integer convention. Include x/y=0, exclude W/H.
    RECT clip = {
        LONG(std::ceil(vp.X + vp.Width * (1-sp.fovScaleX)*0.5f)),
        LONG(std::ceil(vp.Y + vp.Height * (1-sp.fovScaleY)*0.5f)),
        LONG(std::ceil(vp.X + vp.Width * (1+sp.fovScaleX)*0.5f)),
        LONG(std::ceil(vp.Y + vp.Height * (1+sp.fovScaleY)*0.5f))};
    if (state.enabled) {
        clip.left = std::max(clip.left, state.rect.left);
        clip.top = std::max(clip.top, state.rect.top);
        clip.right = std::max(clip.left, std::min(clip.right, state.rect.right));
        clip.bottom = std::max(clip.top, std::min(clip.bottom, state.rect.bottom));
    }
    if (FAILED(g_orig.SetScissorRect(dev, &clip))) return state;
    if (FAILED(g_orig.SetRenderState(dev, D3DRS_SCISSORTESTENABLE, TRUE))) {
        g_orig.SetScissorRect(dev, &state.rect); return state;
    }
    state.applied = true;
    static int logged = 0;
    if (logged < 2) {
        ++logged;
        Log("[HUD] native UI clipping restored eye=%d rect=%ld,%ld,%ld,%ld",
            g_replayEye >= 0 ? g_replayEye : 0, clip.left, clip.top, clip.right, clip.bottom);
    }
    return state;
}

static void EndScaledUiClip(IDirect3DDevice9* dev, const UiClipState& state) {
    if (!state.applied) return;
    g_orig.SetScissorRect(dev, &state.rect);
    g_orig.SetRenderState(dev, D3DRS_SCISSORTESTENABLE, state.enabled);
}

static bool RecordUiPrimitive(IDirect3DDevice9* dev,D3DPRIMITIVETYPE type,UINT first,UINT primitives) {
    if(g_replayBufferVersions || !g_recActive || !g_activeVs || g_activeVs->hash!=0x7070C5BCu || !primitives)return false;
    RecLockGuard guard;
    if(g_recOverflow)return true;
    IDirect3DVertexBuffer9* buffer=nullptr;IDirect3DVertexDeclaration9* declaration=nullptr;
    UINT offset=0,stride=0,frequency=0,count=MAXD3DDECLLENGTH+1;
    D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH+1]{};
    bool queried=false;
    {
        d2vr_record_sync::DriverScope native;
        queried=SUCCEEDED(dev->GetStreamSource(0,&buffer,&offset,&stride)) && buffer &&
            SUCCEEDED(dev->GetStreamSourceFreq(0,&frequency)) && frequency==1 &&
            SUCCEEDED(dev->GetVertexDeclaration(&declaration)) && declaration &&
            SUCCEEDED(declaration->GetDeclaration(elements,&count));
    }
    bool handled=true;
    if(queried) {
        auto version=BufferInfo(buffer);
        if(!version) {
            D3DVERTEXBUFFER_DESC desc{};
            {d2vr_record_sync::DriverScope native;queried=SUCCEEDED(buffer->GetDesc(&desc));}
            if(queried && !(desc.Usage&D3DUSAGE_DYNAMIC))handled=false;
            else queried=false;
        } else {
            const unsigned widths[]={4,8,12,16,4,4,4,8,4,4,8,4,8,4,4,4,8};
            queried=count>1 && count<=MAXD3DDECLLENGTH+1 && elements[count-1].Stream==0xff;
            for(UINT i=0;queried && i+1<count;++i)
                queried=elements[i].Stream==0 && elements[i].Method==D3DDECLMETHOD_DEFAULT && elements[i].Type<sizeof(widths)/sizeof(widths[0]) &&
                    uint64_t(elements[i].Offset)+widths[elements[i].Type]<=stride;
            d2vr_up_geometry::Plan plan;
            const uint64_t begin=uint64_t(offset)+uint64_t(first)*stride;
            const uint8_t* vertices=nullptr;
            if(queried && version->cpuOnly && version->valid && !version->locks &&
               !version->unsupportedAlias.load() && d2vr_up_geometry::NonIndexed(type,primitives,stride,plan) &&
               begin<=version->size && plan.vertices<=version->size-begin)
                vertices=version->ui.Read(size_t(begin),plan.vertices);
            if(!vertices || g_rec.size()>399998 || g_recData.size()>UINT32_MAX-plan.vertices)queried=false;
            else try {
                const auto data=uint32_t(g_recData.size());
                g_recData.resize(g_recData.size()+plan.vertices);
                std::memcpy(g_recData.data()+data,vertices,plan.vertices);
                // Replay owns the exact CPU bytes consumed by this live draw.
                RecEmitLocked(OP_DrawPrimitiveUP,0,type,primitives,stride,data);
                // DrawPrimitiveUP clears stream 0; the original DrawPrimitive
                // does not. Restore that binding, including offset and stride.
                RecEmitLocked(OP_SetStreamSource,0,0,uint32_t(uintptr_t(buffer)),offset,stride);
            }catch(...){queried=false;}
        }
    }
    if(handled && !queried)g_recOverflow=true;
    {d2vr_record_sync::DriverScope native;if(declaration)declaration->Release();if(buffer)buffer->Release();}
    return handled;
}
static HRESULT STDMETHODCALLTYPE Hook_DrawPrimitive(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t, UINT sv, UINT pc) {
    d2vr_record_sync::NativeMutation();
    if (d2vr_trace::g_enabled) d2vr_trace::NoteDraw();
    if(!g_replayBufferVersions) {
        // Exact pre-versioning path: no recorder lock spans a native Draw.
        if(g_recActive && !RecordUiPrimitive(dev,t,sv,pc))RecEmit(OP_DrawPrimitive, 0, t, sv, pc);
        const UiClipState clip=BeginScaledUiClip(dev);
        const HRESULT hr=RecordLiveResult(DrawPrimitiveWithDiffuse(dev, t, sv, pc));
        EndScaledUiClip(dev,clip);return hr;
    }
    // Publish before forwarding. Overlapping native calls invalidate the pair;
    // never wait for a driver callback while owning recorder bookkeeping.
    RecLockGuard guard;
    if (g_recActive) RecEmitLocked(OP_DrawPrimitive, 0, t, sv, pc);
    d2vr_record_sync::DriverScope native;
    const UiClipState clip = BeginScaledUiClip(dev);
    HRESULT hr = DrawPrimitiveWithDiffuse(dev, t, sv, pc);
    EndScaledUiClip(dev, clip);
    native.Resume();
    if(FAILED(hr) && g_recActive)g_recOverflow=true;
    return hr;
}
static HRESULT STDMETHODCALLTYPE Hook_DrawIndexedPrimitive(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t,
    INT bvi, UINT mvi, UINT nv, UINT si, UINT pc) {
    d2vr_record_sync::NativeMutation();
    if (d2vr_trace::g_enabled) d2vr_trace::NoteDraw();
    if(!g_replayBufferVersions) {
        // Exact pre-versioning path: no recorder lock spans a native Draw.
        if(g_recActive)RecEmit(OP_DrawIndexedPrimitive, 0, t, (uint32_t)bvi, mvi, nv, si, pc);
        const UiClipState clip=BeginScaledUiClip(dev);
        const HRESULT hr=RecordLiveResult(DrawIndexedPrimitiveWithDiffuse(dev, t, bvi, mvi, nv, si, pc));
        EndScaledUiClip(dev,clip);return hr;
    }
    // Publish before forwarding. Overlapping native calls invalidate the pair;
    // never wait for a driver callback while owning recorder bookkeeping.
    RecLockGuard guard;
    if (g_recActive) RecEmitLocked(OP_DrawIndexedPrimitive, 0, t, (uint32_t)bvi, mvi, nv, si, pc);
    d2vr_record_sync::DriverScope native;
    const UiClipState clip = BeginScaledUiClip(dev);
    HRESULT hr = DrawIndexedPrimitiveWithDiffuse(dev, t, bvi, mvi, nv, si, pc);
    EndScaledUiClip(dev, clip);
    native.Resume();
    if(FAILED(hr) && g_recActive)g_recOverflow=true;
    return hr;
}
static HRESULT STDMETHODCALLTYPE Hook_DrawPrimitiveUP(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t,
    UINT pc, const void* vb, UINT stride) {
    d2vr_record_sync::NativeMutation();
    HOOK_MARK(83);
    RecLockGuard guard;
    if(d2vr_record_sync::Callback() || d2vr_record_sync::nativeCalls.load()!=0)
        d2vr_record_sync::conflict=true;
    else if (g_recActive && !g_recOverflow) {
        d2vr_up_geometry::Plan plan;
        if(!d2vr_up_geometry::NonIndexed(t,pc,stride,plan) ||
           !d2vr_up_geometry::SourceRange(vb,0,plan.vertices) || g_rec.size()>=400000 ||
           uint64_t(g_recData.size())+plan.vertices>UINT32_MAX)g_recOverflow=true;
        else {
            const uint32_t off=RecPushLocked(vb,plan.vertices);
            RecEmitLocked(OP_DrawPrimitiveUP,0,t,pc,stride,off);
        }
    }
    d2vr_record_sync::DriverScope native;
    const UiClipState clip = BeginScaledUiClip(dev);
    HRESULT hr = RecordLiveResult(DrawPrimitiveUPWithDiffuse(dev, t, pc, vb, stride));
    EndScaledUiClip(dev, clip);
    return hr;
}
static HRESULT STDMETHODCALLTYPE Hook_DrawIndexedPrimitiveUP(IDirect3DDevice9* dev, D3DPRIMITIVETYPE t,
    UINT mvi, UINT nv, UINT pc, const void* ib, D3DFORMAT fmt, const void* vb, UINT stride) {
    d2vr_record_sync::NativeMutation();
    HOOK_MARK(84);
    RecLockGuard guard;
    if(d2vr_record_sync::Callback() || d2vr_record_sync::nativeCalls.load()!=0)
        d2vr_record_sync::conflict=true;
    else if (g_recActive && !g_recOverflow) {
        d2vr_up_geometry::Plan plan;
        // Single atomic record: aux fields live in the data arena (no adjacent-record pairing,
        // which breaks when the engine records from a second thread between two RecEmit calls).
        struct DipAux { uint32_t vbOff, stride, ibOff, idxCount, idxSize; };
        if(!d2vr_up_geometry::Indexed(t,mvi,nv,pc,fmt,stride,plan) ||
           !d2vr_up_geometry::SourceRange(vb,plan.prefix,plan.vertices) ||
           !d2vr_up_geometry::SourceRange(ib,0,plan.indices) || g_rec.size()>=400000 ||
           uint64_t(g_recData.size())+plan.prefix+plan.vertices+plan.indices+sizeof(DipAux)>UINT32_MAX)
            g_recOverflow=true;
        else {
            DipAux aux{};aux.vbOff=uint32_t(g_recData.size());aux.stride=stride;
            aux.idxCount=plan.indexCount;aux.idxSize=plan.indexSize;
            g_recData.resize(g_recData.size()+plan.prefix);
            if(plan.prefix)std::memset(g_recData.data()+aux.vbOff,0,plan.prefix);
            const auto* source=plan.vertices?static_cast<const uint8_t*>(vb)+plan.prefix:nullptr;
            RecPushLocked(source,plan.vertices);
            aux.ibOff=RecPushLocked(ib,plan.indices);
            const uint32_t auxOff=RecPushLocked(&aux,sizeof(aux));
            RecEmitLocked(OP_DrawIndexedPrimitiveUP,0,t,mvi,nv,pc,(uint32_t)fmt,auxOff);
        }
    }
    d2vr_record_sync::DriverScope native;
    const UiClipState clip = BeginScaledUiClip(dev);
    HRESULT hr = RecordLiveResult(DrawIndexedPrimitiveUPWithDiffuse(dev, t, mvi, nv, pc, ib, fmt, vb, stride));
    EndScaledUiClip(dev, clip);
    return hr;
}
static HRESULT STDMETHODCALLTYPE Hook_SetVertexDeclaration(IDirect3DDevice9* dev, IDirect3DVertexDeclaration9* d) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetVertexDeclaration(dev,d);
    d2vr_record_sync::NativeMutation();
    bool published=false;
    const auto send=[&]()->HRESULT {
    if (g_recActive) published=RecEmitBinding(OP_SetVertexDeclaration, 0, (uint32_t)(uintptr_t)d);
    return RecordLiveResult(g_orig.SetVertexDeclaration(dev, d));

    };
    return d2vr_submission::ForwardBinding(dev,
        (d2vr_submission::requested && d2vr_submission::bindingsRequested)?GetCurrentThreadId():0,
        g_recActive && !g_recOverflow,d2vr_submission::FrameBindings::Declaration,(uintptr_t)d,0,0,send,[&](){return published;});
}
static HRESULT STDMETHODCALLTYPE Hook_SetFVF(IDirect3DDevice9* dev, DWORD fvf) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetFVF(dev,fvf);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) RecEmit(OP_SetFVF, 0, fvf);
    d2vr_submission::InvalidateBindings();
    const HRESULT result=RecordLiveResult(g_orig.SetFVF(dev,fvf));
    d2vr_submission::InvalidateBindings();return result;
}
static HRESULT STDMETHODCALLTYPE Hook_SetVSConstI(IDirect3DDevice9* dev, UINT s, const int* d, UINT n) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetVertexShaderConstantI(dev,s,d,n);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) RecEmitConsumed(OP_SetVSConstI, d, sizeof(int) * 4 * n, s, n, 16);
    return RecordLiveResult(g_orig.SetVertexShaderConstantI(dev, s, d, n));
}
static HRESULT STDMETHODCALLTYPE Hook_SetVSConstB(IDirect3DDevice9* dev, UINT s, const BOOL* d, UINT n) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetVertexShaderConstantB(dev,s,d,n);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) RecEmitConsumed(OP_SetVSConstB, d, sizeof(BOOL) * n, s, n, 16);
    return RecordLiveResult(g_orig.SetVertexShaderConstantB(dev, s, d, n));
}
static HRESULT STDMETHODCALLTYPE Hook_SetStreamSource(IDirect3DDevice9* dev, UINT num, IDirect3DVertexBuffer9* vb, UINT off, UINT stride) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetStreamSource(dev,num,vb,off,stride);
    d2vr_record_sync::NativeMutation();
    bool published=false;
    const auto send=[&]()->HRESULT {
    if (g_recActive) published=RecEmitBinding(OP_SetStreamSource, 0, num, (uint32_t)(uintptr_t)vb, off, stride);
    return RecordLiveResult(g_orig.SetStreamSource(dev, num, vb, off, stride));

    };
    return d2vr_submission::ForwardBinding(dev,
        (d2vr_submission::requested && d2vr_submission::bindingsRequested)?GetCurrentThreadId():0,
        g_recActive && !g_recOverflow,d2vr_submission::FrameBindings::Stream(num),(uintptr_t)vb,off,stride,send,[&](){return published;});
}
static HRESULT STDMETHODCALLTYPE Hook_SetStreamSourceFreq(IDirect3DDevice9* dev, UINT num, UINT freq) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetStreamSourceFreq(dev,num,freq);
    d2vr_record_sync::NativeMutation();
    bool published=false;
    const auto send=[&]()->HRESULT {
    if (g_recActive) published=RecEmitBinding(OP_SetStreamSourceFreq, 0, num, freq);
    return RecordLiveResult(g_orig.SetStreamSourceFreq(dev, num, freq));

    };
    return d2vr_submission::ForwardBinding(dev,
        (d2vr_submission::requested && d2vr_submission::bindingsRequested)?GetCurrentThreadId():0,
        g_recActive && !g_recOverflow,d2vr_submission::FrameBindings::Frequency(num),freq,0,0,send,[&](){return published;});
}
static HRESULT STDMETHODCALLTYPE Hook_SetIndices(IDirect3DDevice9* dev, IDirect3DIndexBuffer9* ib) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetIndices(dev,ib);
    d2vr_record_sync::NativeMutation();
    bool published=false;
    const auto send=[&]()->HRESULT {
    if (g_recActive) published=RecEmitBinding(OP_SetIndices, 0, (uint32_t)(uintptr_t)ib);
    return RecordLiveResult(g_orig.SetIndices(dev, ib));

    };
    return d2vr_submission::ForwardBinding(dev,
        (d2vr_submission::requested && d2vr_submission::bindingsRequested)?GetCurrentThreadId():0,
        g_recActive && !g_recOverflow,d2vr_submission::FrameBindings::Indices,(uintptr_t)ib,0,0,send,[&](){return published;});
}
static HRESULT STDMETHODCALLTYPE Hook_SetPixelShader(IDirect3DDevice9* dev, IDirect3DPixelShader9* ps) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope measured(d2vr_hook_cost::PixelShader);
#endif
    if(d2vr_stateblock::Active(dev))return g_orig.SetPixelShader(dev,ps);
    d2vr_record_sync::NativeMutation();
    bool published=false;
    bool forwarded=false;
    const auto updateMetadata=[&](bool record){
    RecLockGuard metadata;
    if(!d2vr_record_sync::NativeMutation())return;
    if (record && g_recActive) published=RecEmitBinding(OP_SetPixelShader, 0, (uint32_t)(uintptr_t)ps);
    SetActivePixelShaderMetadata(ps);
    };
    const auto send=[&]()->HRESULT {
        forwarded=true;
    const HRESULT result=g_orig.SetPixelShader(dev,ps);
    if(FAILED(result))return result;
    updateMetadata(true);
    return result;
    };
    const HRESULT result=d2vr_submission::ForwardBinding(dev,
        (d2vr_submission::requested && d2vr_submission::bindingsRequested)?GetCurrentThreadId():0,
        g_recActive && !g_recOverflow,d2vr_submission::FrameBindings::PixelShader,(uintptr_t)ps,0,0,send,[&](){return published;});
    if(!forwarded)updateMetadata(false); // bind equality does not freeze metadata publication
    return result;
}
#pragma optimize("y", off)
__declspec(noinline) static HRESULT STDMETHODCALLTYPE Native_SetPSConstF(IDirect3DDevice9* dev, UINT s, const float* d, UINT n,
    const uintptr_t* nativeSlot,uintptr_t nativeFrame,uintptr_t nativeOwner) {
#ifdef D2VR_MATCHED_CAPTURE
    d2vr_hook_cost::Scope hookCost(d2vr_hook_cost::PixelConstants);
#endif
    if(d2vr_stateblock::Active(dev))return g_orig.SetPixelShaderConstantF(dev,s,d,n);
    if(!d2vr_record_sync::NativeMutation())return g_orig.SetPixelShaderConstantF(dev,s,d,n);
    d2vr_submission::Packet submission;
    if(d2vr_submission::requested){
        d2vr_submission::CheckDevice(dev);
        submission=d2vr_submission::constants.Begin(
            d2vr_submission::gate,GetCurrentThreadId(),d2vr_submission::Stage::Pixel,s,n);
    }
#ifdef D2VR_MATCHED_CAPTURE
    const float* native=d;
#endif
    if (g_replayEye < 0) ObserveInverseProjection(d, s, n, g_activePsInverse);
    if (g_recActive) {
        const auto proof=d2vr_native_constants::InspectCurrent(
            nativeSlot,nativeFrame,d,sizeof(float)*4*n,
            d2vr_native_constants::Stage::Pixel,nativeOwner);
        RecEmitConsumed(OP_SetPSConstF, d, sizeof(float) * 4 * n, s, n, 224, proof,
                        submission.ticket ? &submission:nullptr);
    }
    float adjusted[224*4];
    if (g_submitMode == 4 && g_replayEye < 0 && d &&
        CompensatePsConstants(adjusted, d, s, n, g_activePsInverse, g_activePsViewExtents,
                              EyeParamsRef(0))) {
        d = adjusted;
        if(submission.ticket)d2vr_submission::constants.Capture(d2vr_submission::gate,submission,adjusted,size_t(n)*16,s,n);
    }
    const auto send=[&](){return g_orig.SetPixelShaderConstantF(dev,s,d,n);};
    const HRESULT result=RecordLiveResult(d2vr_submission::requested ?
        d2vr_submission::constants.Forward(d2vr_submission::gate,submission,send):send());
    if(SUCCEEDED(result) && g_replayEye<0 && !g_recActive) {
        RecLockGuard lock;g_psEyeHistory.InvalidateUnrecorded(s,n);
    }
#ifdef D2VR_MATCHED_CAPTURE
    MatchedProjectionObserved(native,d,s,n,g_activePsInverse,result);
#endif
    return result;
}
#pragma optimize("y", on)
D2VR_CONSTANT_GATE(Hook_SetPSConstF,Native_SetPSConstF)
static HRESULT STDMETHODCALLTYPE Hook_SetPSConstI(IDirect3DDevice9* dev, UINT s, const int* d, UINT n) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetPixelShaderConstantI(dev,s,d,n);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) RecEmitConsumed(OP_SetPSConstI, d, sizeof(int) * 4 * n, s, n, 16);
    return RecordLiveResult(g_orig.SetPixelShaderConstantI(dev, s, d, n));
}
static HRESULT STDMETHODCALLTYPE Hook_SetPSConstB(IDirect3DDevice9* dev, UINT s, const BOOL* d, UINT n) {
    if(d2vr_stateblock::Active(dev))return g_orig.SetPixelShaderConstantB(dev,s,d,n);
    d2vr_record_sync::NativeMutation();
    if (g_recActive) RecEmitConsumed(OP_SetPSConstB, d, sizeof(BOOL) * n, s, n, 16);
    return RecordLiveResult(g_orig.SetPixelShaderConstantB(dev, s, d, n));
}
static HRESULT STDMETHODCALLTYPE Hook_StretchRect(IDirect3DDevice9* dev, IDirect3DSurface9* a, const RECT* ra,
    IDirect3DSurface9* b, const RECT* rb, D3DTEXTUREFILTERTYPE f) {
    d2vr_record_sync::NativeMutation();
    RecordPreSceneWrite(dev);
    if (g_recActive) {
        uint32_t oa = 0, ob = 0;
        if (ra) oa = RecPush(ra, sizeof(RECT));
        if (rb) ob = RecPush(rb, sizeof(RECT));
        RecEmit(OP_StretchRect, (ra ? 1 : 0) | (rb ? 2 : 0), (uint32_t)(uintptr_t)a, (uint32_t)(uintptr_t)b, f, oa, ob);
    }
    return RecordLiveResult(g_orig.StretchRect(dev, a, ra, b, rb, f));
}
static HRESULT STDMETHODCALLTYPE Hook_ColorFill(IDirect3DDevice9* dev, IDirect3DSurface9* s, const RECT* r, D3DCOLOR c) {
    d2vr_record_sync::NativeMutation();
    RecordPreSceneWrite(dev);
    if (g_recActive) {
        uint32_t off = 0;
        if (r) off = RecPush(r, sizeof(RECT));
        RecEmit(OP_ColorFill, r ? 1 : 0, (uint32_t)(uintptr_t)s, c, off);
    }
    return RecordLiveResult(g_orig.ColorFill(dev, s, r, c));
}
static HRESULT STDMETHODCALLTYPE Hook_UpdateSurface(IDirect3DDevice9* dev, IDirect3DSurface9* a, const RECT* ra,
    IDirect3DSurface9* b, const POINT* p) {
    if (g_recActive) {
        uint32_t oa = 0, op = 0;
        if (ra) oa = RecPush(ra, sizeof(RECT));
        if (p) op = RecPush(p, sizeof(POINT));
        RecEmit(OP_UpdateSurface, (ra ? 1 : 0) | (p ? 2 : 0), (uint32_t)(uintptr_t)a, (uint32_t)(uintptr_t)b, oa, op);
    }
    return g_orig.UpdateSurface(dev, a, ra, b, p);
}
static HRESULT STDMETHODCALLTYPE Hook_UpdateTexture(IDirect3DDevice9* dev, IDirect3DBaseTexture9* a, IDirect3DBaseTexture9* b) {
    if (g_recActive) RecEmit(OP_UpdateTexture, 0, (uint32_t)(uintptr_t)a, (uint32_t)(uintptr_t)b);
    const HRESULT hr=g_orig.UpdateTexture(dev,a,b);
    if(SUCCEEDED(hr) && a && b) {
        const auto digest=TentacleGlowTextureDigest(a);
        b->SetPrivateData(kTentacleGlowDigest,&digest,sizeof(digest),0);
    }
    return hr;
}

// ------------------------------------------------------------- replay executor
// ---------------------------------------------------------------------------------------
// Light-input readback (DIAGNOSTIC ONLY, [Diagnostics] LightReadback=<frames>).
// Question: does the shadow-light pass read render-target data from the previous window?
// At the end of every window the content hash of each render target is recorded; the
// first shadow-light draws of the next replay read the same targets back and compare.
// ---------------------------------------------------------------------------------------
static uint32_t ReadbackTextureHash(IDirect3DDevice9* dev, IDirect3DTexture9* tex) {
    IDirect3DSurface9* lvl = nullptr;
    if (FAILED(tex->GetSurfaceLevel(0, &lvl)) || !lvl) return 0;
    D3DSURFACE_DESC d{};
    uint32_t h = 0;
    lvl->GetDesc(&d);
    IDirect3DSurface9* sys = nullptr;
    if (SUCCEEDED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) && sys) {
        if (SUCCEEDED(dev->GetRenderTargetData(lvl, sys))) {
            D3DLOCKED_RECT lr{};
            if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
                const UINT bpp = (d.Format == D3DFMT_A16B16G16R16F) ? 8u : 4u;
                const UINT rowBytes = d.Width * bpp;
                h = 2166136261u;
                for (UINT y = 0; y < d.Height; y += 4) {
                    const uint8_t* row = (const uint8_t*)lr.pBits + (size_t)y * lr.Pitch;
                    for (UINT x = 0; x < rowBytes; x += 8) h = (h ^ row[x]) * 16777619u;
                }
                sys->UnlockRect();
            }
        }
        sys->Release();
    }
    lvl->Release();
    return h;
}

static bool IsRenderTargetTexture(const void* tex) {
    for (const auto& kv : g_surfToTex)
        if (kv.second == tex) return true;
    return false;
}

// Called before each replay draw: when the current pixel shader is the shadow-light shader,
// read back every bound render-target texture (within the budget) and log its hash.
static void LightInputReadback(IDirect3DDevice9* dev, const void* ps, const void* const* texes, int eye) {
    if (g_lightRbBudget <= 0) return;
    if (g_pixelShaders.Lookup(ps).hash != kShadowLightPsHash) return;
    --g_lightRbBudget;
    for (int st = 0; st < 16; ++st) {
        const void* tex = texes[st];
        if (!tex || !IsRenderTargetTexture(tex)) continue;
        const uint32_t now = ReadbackTextureHash(dev, (IDirect3DTexture9*)tex);
        auto end = g_lightEndHash.find(tex);
        if (end == g_lightEndHash.end()) {
            Log("[LightRB] eye=%d stage=%d tex=%p hashAtLight=%08X endOfWindow=none", eye, st, tex, now);
        } else {
            Log("[LightRB] eye=%d stage=%d tex=%p hashAtLight=%08X endOfWindow=%08X %s",
                eye, st, tex, now, end->second, end->second == now ? "SAME" : "DIFF");
        }
    }
}

// Called once per window (before the next recording starts): snapshot the render targets'
// content hashes, and arm the light readback for the next replay while frames remain.
static void LightEndOfWindowSnapshot(IDirect3DDevice9* dev) {
    if (!LightReadbackCollecting()) {
        ReleaseLightReadbackTargets();
        return;
    }
    if (g_surfToTex.empty()) return;   // count only windows with collected RTs
    --g_lightRbFrames;
    std::unordered_map<const void*, bool> seen;
    for (const auto& kv : g_surfToTex) {
        const void* tex = kv.second;
        if (seen.emplace(tex, true).second) {
            g_lightEndHash[tex] = ReadbackTextureHash(dev, (IDirect3DTexture9*)tex);
        }
    }
    g_lightRbBudget = 2;
    Log("[LightRB] end-of-window snapshot: %zu render targets", seen.size());
}

// These setters neither read nor modify float registers. Keep their original
// order and arguments; only already-transformed, owned float writes may span
// them. Shader bindings select code but do not restore/consume float registers.
// Stream/declaration/viewport/scissor setters and the separate integer/boolean
// banks likewise do not consume or modify float registers. Keep RT, draw,
// resource-content mutation, FVF/transform and state-block commands as barriers.
static bool IsConstantRenderStateBinding(unsigned state,unsigned value) {
    // Value-aware public D3D9 state only. In particular POINTSIZE and adaptive
    // tessellation states can carry vendor commands such as RESZ/ATOC; neither
    // these nor unknown/invalid enum values may defer a preceding float upload.
    switch(state) {
    case D3DRS_ZWRITEENABLE: case D3DRS_ALPHATESTENABLE: case D3DRS_LASTPIXEL:
    case D3DRS_DITHERENABLE: case D3DRS_ALPHABLENDENABLE: case D3DRS_FOGENABLE:
    case D3DRS_SPECULARENABLE: case D3DRS_RANGEFOGENABLE: case D3DRS_STENCILENABLE:
    case D3DRS_CLIPPING: case D3DRS_MULTISAMPLEANTIALIAS: case D3DRS_SCISSORTESTENABLE:
    case D3DRS_ANTIALIASEDLINEENABLE: case D3DRS_TWOSIDEDSTENCILMODE:
    case D3DRS_SRGBWRITEENABLE: case D3DRS_SEPARATEALPHABLENDENABLE:
        return value<=1;
    case D3DRS_ZENABLE:return value<=D3DZB_USEW;
    case D3DRS_CULLMODE:return value>=D3DCULL_NONE && value<=D3DCULL_CCW;
    case D3DRS_ZFUNC: case D3DRS_ALPHAFUNC: case D3DRS_STENCILFUNC: case D3DRS_CCW_STENCILFUNC:
        return value>=D3DCMP_NEVER && value<=D3DCMP_ALWAYS;
    case D3DRS_STENCILFAIL: case D3DRS_STENCILZFAIL: case D3DRS_STENCILPASS:
    case D3DRS_CCW_STENCILFAIL: case D3DRS_CCW_STENCILZFAIL: case D3DRS_CCW_STENCILPASS:
        return value>=D3DSTENCILOP_KEEP && value<=D3DSTENCILOP_DECR;
    case D3DRS_BLENDOP: case D3DRS_BLENDOPALPHA:
        return value>=D3DBLENDOP_ADD && value<=D3DBLENDOP_MAX;
    case D3DRS_SRCBLEND: case D3DRS_DESTBLEND: case D3DRS_SRCBLENDALPHA: case D3DRS_DESTBLENDALPHA:
        return (value>=D3DBLEND_ZERO && value<=D3DBLEND_SRCALPHASAT) ||
            (value>=D3DBLEND_BLENDFACTOR && value<=D3DBLEND_INVSRCCOLOR2);
    case D3DRS_COLORWRITEENABLE: case D3DRS_COLORWRITEENABLE1:
    case D3DRS_COLORWRITEENABLE2: case D3DRS_COLORWRITEENABLE3:return value<=15;
    case D3DRS_ALPHAREF:return value<=255;
    case D3DRS_STENCILREF: case D3DRS_STENCILMASK: case D3DRS_STENCILWRITEMASK:return true;
    default:return false;
    }
}
static bool IsConstantMaterialBinding(unsigned op,const Rec* command=nullptr) {
    if(op==OP_SetRenderState)return command &&
        IsConstantRenderStateBinding(command->a[0],command->a[1]);
    switch(op) {
    case OP_SetTexture: case OP_SetTextureStageState: case OP_SetSamplerState:
    case OP_SetVertexShader: case OP_SetPixelShader:
    case OP_SetStreamSource: case OP_SetStreamSourceFreq: case OP_SetIndices:
    case OP_SetVertexDeclaration: case OP_SetViewport: case OP_SetScissorRect:
    case OP_SetVSConstI: case OP_SetVSConstB: case OP_SetPSConstI: case OP_SetPSConstB:
        return true;
    default:return false;
    }
}
static bool MoreFloatBeforeBarrier(size_t at) {
    for(size_t j=at+1;j<g_rec.size();++j) {
        const unsigned op=g_rec[j].op;
        if(op==OP_SetVSConstF || op==OP_SetPSConstF) return true;
        if(!IsConstantMaterialBinding(op,&g_rec[j])) return false;
    }
    return false;
}

struct ReplayPreparationState {
    d2vr_prepare::Queue queue;
    std::shared_ptr<d2vr_prepare::Job> job;
    std::shared_ptr<d2vr_prepare::Job> spare;
    uint64_t ticket=0;
    double prepareMs=0;
};
static ReplayPreparationState* g_prepareState=nullptr; // pinned, process lifetime
static void FinishReplayPreparation() {
    g_prepareCurrent=nullptr;
    if(!g_prepareState || !g_prepareState->ticket)return;
    auto& state=*g_prepareState;
    state.job->cancel.store(true,std::memory_order_relaxed);
    LARGE_INTEGER before{},after{},frequency{};QueryPerformanceCounter(&before);
    const auto result=state.queue.Wait(state.ticket);
    QueryPerformanceCounter(&after);QueryPerformanceFrequency(&frequency);
    const double joinMs=1000.0*(after.QuadPart-before.QuadPart)/frequency.QuadPart;
    if(!result.complete || result.firstFailure)g_replayPrepareWorker=false;
    static unsigned frames=0;
    static double prepareSum=0,joinSum=0,joinMax=0;
    prepareSum+=state.prepareMs;joinSum+=joinMs;joinMax=(std::max)(joinMax,joinMs);
    if(++frames==1 || frames%300==0)Log("[ReplayPrepare] frames=%u hits=%llu fallback=%llu tasks=%zu ready=%zu prepareAvgMs=%.4f joinAvgMs=%.4f joinMaxMs=%.4f; pure owned matrices, same-frame consumption",
        frames,g_prepareHits,g_prepareMisses,state.job->tasks.size(),state.job->ready.load(),prepareSum/frames,joinSum/frames,joinMax);
    state.ticket=0;state.spare=std::move(state.job);
}
static void StartReplayPreparation(const StereoParams& sp) {
    FinishReplayPreparation();
    if(!g_replayPrepareWorker || g_recOverflow || g_rec.size()>50000)return;
#ifdef D2VR_MATCHED_CAPTURE
    if(MatchedCaptureRecordingActive())return;
#endif
    LARGE_INTEGER before{};QueryPerformanceCounter(&before);
    try {
        auto job=g_prepareState && g_prepareState->spare ? std::move(g_prepareState->spare) : std::make_shared<d2vr_prepare::Job>();
        job->Reset();job->CaptureFp();
        // An unmasked arithmetic trap on the device owner must not move to a worker.
        if((job->fp&_MCW_EM)!=_MCW_EM)return;
        job->tasks.reserve((std::min)(g_rec.size(),size_t(2048)));
        auto shader=g_activeVsOwner;
        for(size_t i=0;i<g_rec.size() && job->tasks.size()+3<=d2vr_prepare::MaxTasks;++i) {
            const auto& r=g_rec[i];
            if(r.op==OP_SetVertexShader){shader=g_vsInfo.Lookup(reinterpret_cast<void*>(uintptr_t(r.a[0])));continue;}
            if(r.op==OP_ApplyStateBlock){shader.reset();continue;}
            if(r.op!=OP_SetVSConstF || !shader || !r.a[1] || r.a[1]>68 || r.a[0]>256 || r.a[1]>256-r.a[0] ||
               uint64_t(r.a[4])+uint64_t(r.a[1])*16>g_recData.size())continue;
            const int bases[]={ActiveWvpRegister(shader.get()),ActiveStpRegister(shader.get())};
            for(unsigned block=0;block<2;++block) {
                const int b=bases[block];
                if(b<0 || UINT(b)<r.a[0] || UINT(b)+4>r.a[0]+r.a[1] || (block && b==bases[0]))continue;
                d2vr_prepare::Task task;task.record=i;
                memcpy(task.input,g_recData.data()+r.a[4]+(UINT(b)-r.a[0])*16,sizeof(task.input));
                auto& ep=task.params;
                ep.separation=sp.separation;ep.convergence=sp.convergence;ep.mode=sp.mode;
                ep.transX=sp.transX;ep.transY=sp.transY;ep.fovScaleX=sp.fovScaleX;ep.fovScaleY=sp.fovScaleY;
                ep.headGeometry=sp.headGeometry;memcpy(ep.headClip,sp.headClip,sizeof(ep.headClip));
                memcpy(&task.px,&r.a[2],4);memcpy(&task.py,&r.a[3],4);task.cameraKnown=task.px>0 && task.py>0;
                job->tasks.push_back(task);
                if(block){d2vr_math::UnbiasScreenTextureProjection(task.input);job->tasks.push_back(task);}
            }
        }
        if(job->tasks.size()<256){if(g_prepareState)g_prepareState->spare=std::move(job);return;} // amortize prepass/scheduling
        if(!g_prepareState) {
            HMODULE pinned=nullptr;
            if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&StartReplayPreparation),&pinned))return;
            g_prepareState=new ReplayPreparationState;
        }
        auto& state=*g_prepareState;state.job=job;
        const auto submitted=state.queue.Submit(job);
        LARGE_INTEGER after{},frequency{};QueryPerformanceCounter(&after);QueryPerformanceFrequency(&frequency);
        state.prepareMs=1000.0*(after.QuadPart-before.QuadPart)/frequency.QuadPart;
        if(submitted.accepted){state.ticket=submitted.ticket;g_prepareCurrent=job.get();}
        else state.job.reset();
    } catch(...) {FinishReplayPreparation();}
}

#include "replay_packet_prepare.inl"
static bool ReplayStream(IDirect3DDevice9* dev, int eye, const StereoParams& sp) {
    g_replayEye = eye;
    const void* replayTex[16] = {};
    static int s_dumpFrames = 0;
    const bool dump = (s_dumpFrames < 3);
    if (dump) ++s_dumpFrames;
    if(!BeginReplayRecording()){g_replayEye=-1;return false;}
    if(!EarlyPacketParametersMatch(sp))StartPacketPreparation(sp);
    if(!g_fullPacketPrepareWorker)StartReplayPreparation(sp);
    BeginReplayBufferLookups();
    const uint8_t* dataBase = g_recData.data();   // captured AFTER the lock (arena stable)
    g_vsConstantHistory.BeginReplay();
    g_psEyeHistory.BeginReplay();
    if (g_replayTestClear) {
        // diagnostic: flood the current render target magenta before replaying; if the eye1
        // capture does not turn magenta, the replay never reaches the captured surface.
        g_orig.Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0x00FF00FF, 1.0f, 0);
    }
    // No driver/state reuse across frames. Capture retains exact original
    // upload boundaries so its per-record projection witnesses stay authoritative.
    static d2vr_replay_state::Cache stateCache;stateCache.Configure(g_replayStateFilter);
    static d2vr_replay_state::Bindings bindings;bindings.Configure(g_replayBindingFilter);
    using Binding=d2vr_replay_state::Bindings;
    bool replayComplete=!g_recOverflow && (!g_replayBufferVersions || !g_bufferUnsafeAlias.load(std::memory_order_acquire));
    if(!ReplayInheritedBuffers(dev))replayComplete=false;
    bool batchEnabled = g_replayConstantBatch;
#ifdef D2VR_MATCHED_CAPTURE
    batchEnabled = batchEnabled && !MatchedCaptureRecordingActive();
#endif
    d2vr_replay_batch::Constants constants(batchEnabled, g_frameStart.vertexFloatLimit,
                                           g_frameStart.pixelFloatLimit);
    const bool windowEnabled = batchEnabled && g_replayConstantWindow;
    const bool bindWindowEnabled = windowEnabled && g_replayConstantBindWindow;
    // Replay phase ownership serializes replay. Retain storage, not state,
    // to avoid adding 8KB of stack probes on every OFF/adjacent replay.
    static d2vr_replay_batch::ConstantWindow constantWindow;
    if (windowEnabled) constantWindow.Reset(g_frameStart.vertexFloatLimit,g_frameStart.pixelFloatLimit);
    static d2vr_replay_batch::ConstantReuse constantReuse;
    bool reuseEnabled=g_replayConstantReuse;
#ifdef D2VR_MATCHED_CAPTURE
    reuseEnabled=reuseEnabled && !MatchedCaptureRecordingActive();
#endif
    constantReuse.Reset(reuseEnabled,
        g_frameStart.vertexFloatLimit,g_frameStart.pixelFloatLimit);
    auto forwardConstants = [dev,&replayComplete](d2vr_replay_batch::Stage stage, unsigned first,
                                 const float* values, unsigned count) -> long {
        const HRESULT result=stage == d2vr_replay_batch::Stage::Vertex ?
            g_orig.SetVertexShaderConstantF(dev,first,values,count) :
            g_orig.SetPixelShaderConstantF(dev,first,values,count);
        if(FAILED(result))replayComplete=false;
        return result;
    };
#ifdef D2VR_MATCHED_CAPTURE
    const bool auditUploads = d2vr_cpu_sync::timing.enabled;
    d2vr_replay_batch::UploadCounts uploadCounts;
    auto countedConstants = [&](d2vr_replay_batch::Stage stage, unsigned first,
                             const float* values, unsigned count) -> long {
        return auditUploads ? uploadCounts.Forward(stage,first,values,count,forwardConstants) :
                              forwardConstants(stage,first,values,count);
    };
#else
    const auto countedConstants = forwardConstants;
#endif
    auto sendConstants = [&](d2vr_replay_batch::Stage stage,unsigned first,const float* values,unsigned count)->long {
        return constantReuse.Forward(stage,first,values,count,countedConstants);
    };
    __try {
        g_vsConstantHistory.eyeCarry.ForEachValidRun(g_frameStart.vertexFloatLimit,
            [&](unsigned first,const float* values,unsigned count){
                sendConstants(d2vr_replay_batch::Stage::Vertex,first,values,count);});
        // Frame-start D3DSBT_ALL restores the LIVE eye's materialized PS rows.
        // An inherited inverse projection/light upload must retain eye 1's
        // previous bytes, just as eye 0 retains its own until a native upload.
        g_psEyeHistory.eyeCarry.ForEachValidRun(g_frameStart.pixelFloatLimit,
            [&](unsigned first,const float* values,unsigned count){
                sendConstants(d2vr_replay_batch::Stage::Pixel,first,values,count);});
    } __except (1) {
        d2vr_record_sync::RecoverReplayException();
        constantReuse.Abort();replayComplete=false;
    }
    for (size_t i = 0; i < g_rec.size(); ++i) {
        const Rec& r = g_rec[i];
        g_prepareRecord=i;
        if (dump) {
            Log("  rec[%zu] op=%u n=%u a=[%u %u %u %u %u %u]", i, r.op, r.n,
                r.a[0], r.a[1], r.a[2], r.a[3], r.a[4], r.a[5]);
        }
        HOOK_MARK(10000 + (LONG)r.op);
        __try {
        if (windowEnabled && r.op!=OP_SetVSConstF && r.op!=OP_SetPSConstF &&
            !(bindWindowEnabled && IsConstantMaterialBinding(r.op,&r)))
            constantWindow.Flush(sendConstants);
        if (batchEnabled && !windowEnabled) constants.Barrier(
            r.op==OP_SetVSConstF ? d2vr_replay_batch::Stage::Vertex :
            r.op==OP_SetPSConstF ? d2vr_replay_batch::Stage::Pixel :
                                  d2vr_replay_batch::Stage::None, sendConstants);
        // StateBlocks can replace both float banks. The tentacle DIP scope
        // writes c0..c3 outside sendConstants; discard those rows even if its
        // restore fails. Diagnostic readbacks are opaque to the state cache.
        const bool draw=r.op>=OP_DrawPrimitive && r.op<=OP_DrawIndexedPrimitiveUP;
        if((r.op!=OP_SetVSConstF && r.op!=OP_SetPSConstF && !draw &&
            !IsConstantMaterialBinding(r.op,&r)) || (g_lightRbBudget>0 && draw))constantReuse.Clear();
        if(r.op==OP_DrawIndexedPrimitive)constantReuse.Invalidate(d2vr_replay_batch::Stage::Vertex,0,4);
        switch ((RecOp)r.op) {
        case OP_SetRenderTarget:
            if(r.a[0]==0) InvalidateShadowAtlasPass();
            if(FAILED(g_orig.SetRenderTarget(dev, r.a[0], (IDirect3DSurface9*)(uintptr_t)r.a[1])))replayComplete=false;
            break;
        case OP_SetDepthStencilSurface:
            if(FAILED(g_orig.SetDepthStencilSurface(dev, (IDirect3DSurface9*)(uintptr_t)r.a[0])))replayComplete=false;
            break;
        case OP_BeginScene:
            if(FAILED(g_orig.BeginScene(dev)))replayComplete=false;
            break;
        case OP_EndScene:
            if(FAILED(g_orig.EndScene(dev)))replayComplete=false;
            break;
        case OP_Clear: {
            const D3DRECT* rects = r.n ? (const D3DRECT*)(dataBase + r.a[4]) : nullptr;
            float z; *(uint32_t*)&z = r.a[2];
            if(FAILED(g_orig.Clear(dev, r.n, rects, r.a[0], (D3DCOLOR)r.a[1], z, r.a[3])))replayComplete=false;
            break;
        }
        case OP_SetTransform:
            if(FAILED(g_orig.SetTransform(dev, (D3DTRANSFORMSTATETYPE)r.a[0], (const D3DMATRIX*)(dataBase + r.a[1]))))replayComplete=false;
            break;
        case OP_SetViewport:
            InvalidateShadowAtlasPass();
            if(FAILED(g_orig.SetViewport(dev, (const D3DVIEWPORT9*)(dataBase + r.a[0]))))replayComplete=false;
            break;
        case OP_SetClipPlane:
            if(FAILED(g_orig.SetClipPlane(dev, r.a[0], (const float*)(dataBase + r.a[4]))))replayComplete=false;
            break;
        case OP_SetRenderState:
            if(!IsConstantRenderStateBinding(r.a[0],r.a[1]))bindings.Clear();
            if(FAILED(stateCache.Forward(IsConstantRenderStateBinding(r.a[0],r.a[1])?d2vr_replay_state::Cache::Render(r.a[0]):-1,r.a[1],[&](){return g_orig.SetRenderState(dev, (D3DRENDERSTATETYPE)r.a[0], r.a[1]);})))replayComplete=false;
            break;
        case OP_SetTexture:
            if(FAILED(bindings.Forward(Binding::Texture(r.a[0]),r.a[1],0,0,[&](){return g_orig.SetTexture(dev, r.a[0], (IDirect3DBaseTexture9*)(uintptr_t)r.a[1]);})))replayComplete=false;
            if (r.a[0] < 16) replayTex[r.a[0]] = (const void*)(uintptr_t)r.a[1];
            break;
        case OP_SetTextureStageState:
            if(FAILED(stateCache.Forward(d2vr_replay_state::Cache::Stage(r.a[0],r.a[1]),r.a[2],[&](){return g_orig.SetTextureStageState(dev, r.a[0], (D3DTEXTURESTAGESTATETYPE)r.a[1], r.a[2]);})))replayComplete=false;
            break;
        case OP_SetSamplerState:
            if(FAILED(stateCache.Forward(d2vr_replay_state::Cache::Sampler(r.a[0],r.a[1]),r.a[2],[&](){return g_orig.SetSamplerState(dev, r.a[0], (D3DSAMPLERSTATETYPE)r.a[1], r.a[2]);})))replayComplete=false;
            break;
        case OP_SetScissorRect:
            if(FAILED(g_orig.SetScissorRect(dev, r.n ? (const RECT*)(dataBase + r.a[0]) : nullptr)))replayComplete=false;
            break;
        case OP_DrawPrimitive: {
            if (g_lightRbBudget > 0) LightInputReadback(dev, g_replayPs, replayTex, eye);
            const UiClipState clip = BeginScaledUiClip(dev);
            if(FAILED(DrawPrimitiveWithDiffuse(dev, (D3DPRIMITIVETYPE)r.a[0], r.a[1], r.a[2])))replayComplete=false;
            EndScaledUiClip(dev, clip);
            stateCache.Invalidate(d2vr_replay_state::Cache::Render(D3DRS_SCISSORTESTENABLE));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MINFILTER));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MAXANISOTROPY));
            break;
        }
        case OP_DrawIndexedPrimitive: {
            if (g_lightRbBudget > 0) LightInputReadback(dev, g_replayPs, replayTex, eye);
            const UiClipState clip = BeginScaledUiClip(dev);
            if(FAILED(DrawIndexedPrimitiveWithDiffuse(dev, (D3DPRIMITIVETYPE)r.a[0], (INT)r.a[1], r.a[2], r.a[3], r.a[4], r.a[5])))replayComplete=false;
            EndScaledUiClip(dev, clip);
            stateCache.Invalidate(d2vr_replay_state::Cache::Render(D3DRS_SCISSORTESTENABLE));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MINFILTER));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MAXANISOTROPY));
            break;
        }
        case OP_DrawPrimitiveUP: {
            bindings.Invalidate(Binding::Stream(0));
            HOOK_MARK(900 + r.op);
            const void* data = (const void*)(dataBase + r.a[3]);
            const UiClipState clip = BeginScaledUiClip(dev);
            if(FAILED(DrawPrimitiveUPWithDiffuse(dev, (D3DPRIMITIVETYPE)r.a[0], r.a[1], data, r.a[2])))replayComplete=false;
            EndScaledUiClip(dev, clip);
            stateCache.Invalidate(d2vr_replay_state::Cache::Render(D3DRS_SCISSORTESTENABLE));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MINFILTER));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MAXANISOTROPY));
            HOOK_MARK(1900 + r.op);
            break;
        }
        case OP_DrawIndexedPrimitiveUP: {
            bindings.Invalidate(Binding::Stream(0));bindings.Invalidate(Binding::Indices);
            HOOK_MARK(900 + r.op);
            struct DipAux { uint32_t vbOff, stride, ibOff, idxCount, idxSize; };
            const DipAux* aux = (const DipAux*)(dataBase + r.a[5]);
            const UINT stride = aux->stride;
            const void* vb = (const void*)(dataBase + aux->vbOff);
            const void* ib = (const void*)(dataBase + aux->ibOff);
            const UiClipState clip = BeginScaledUiClip(dev);
            if(FAILED(DrawIndexedPrimitiveUPWithDiffuse(dev, (D3DPRIMITIVETYPE)r.a[0], r.a[1], r.a[2], r.a[3],
                                         ib, (D3DFORMAT)r.a[4], vb, stride)))replayComplete=false;
            EndScaledUiClip(dev, clip);
            stateCache.Invalidate(d2vr_replay_state::Cache::Render(D3DRS_SCISSORTESTENABLE));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MINFILTER));
            stateCache.Invalidate(d2vr_replay_state::Cache::Sampler(0,D3DSAMP_MAXANISOTROPY));
            HOOK_MARK(1900 + r.op);
            break;
        }
        case OP_SetVertexDeclaration:
            if(FAILED(bindings.Forward(Binding::Declaration,r.a[0],0,0,[&](){return g_orig.SetVertexDeclaration(dev, (IDirect3DVertexDeclaration9*)(uintptr_t)r.a[0]);})))replayComplete=false;
            break;
        case OP_SetFVF:
            bindings.Invalidate(Binding::Declaration);
            if(FAILED(g_orig.SetFVF(dev, r.a[0])))replayComplete=false;
            break;
        case OP_SetVertexShader: {
            IDirect3DVertexShader9* sh = (IDirect3DVertexShader9*)(uintptr_t)r.a[0];
            if(FAILED(bindings.Forward(Binding::VertexShader,r.a[0],0,0,[&](){
                const HRESULT result=g_orig.SetVertexShader(dev,sh);
                if(SUCCEEDED(result)){SetActiveVertexShaderMetadata(sh);g_replayVs=sh;}
                return result;
            })))replayComplete=false;
            break;
        }
        case OP_SetVSConstF: {
#ifdef D2VR_MATCHED_CAPTURE
            if (auditUploads) uploadCounts.Record(d2vr_replay_batch::Stage::Vertex);
#endif
            const float* src = (const float*)(dataBase + r.a[4]);
            g_vsConstantHistory.replay.Write(r.a[0],r.a[1],src,size_t(r.a[1])*16);
            StereoParams uploadParams = sp;
            uploadParams.projectionSnapshot = true;
            memcpy(&uploadParams.projectionPx,&r.a[2],sizeof(float));
            memcpy(&uploadParams.projectionPy,&r.a[3],sizeof(float));
            // MUST hold Vector4fCount vectors of 4 floats each (bone palettes upload up to
            // 68 vectors = 272 floats). The old size (17*4) overflowed the stack -> fail-fast.
            float tmp[kVertexStereoUploadRows * 4];
            UINT uploadStart=r.a[0],uploadCount=r.a[1];
            if (eye >= 0 && r.a[1] <= 68 && !SkipLightVolumeShift(g_activeVs) && !IsShadowAtlasPass(dev)) {
                if(const auto* prepared=PreparedVertexPacket(i,replayComplete)) {
                    if(prepared->effects.publish)PublishProjectionEstimate(prepared->effects.px,prepared->effects.py);
                    g_shiftCount+=prepared->effects.shiftCount;
                    if(prepared->modified){uploadStart=prepared->first;uploadCount=prepared->count;src=prepared->values;}
                } else {
                    const d2vr_shader_registers::Reference rawReference(g_vsConstantHistory.replay,
                        ActiveWvpRegister(g_activeVs),ActiveStpRegister(g_activeVs),r.a[0],r.a[1]);
                    if (ApplyVertexStereoUpload(tmp, src, uploadStart, uploadCount, g_activeVs, uploadParams,
                                           &rawReference)) src = tmp;
                }
            }
            g_vsConstantHistory.eyeNext.Write(uploadStart,uploadCount,src,size_t(uploadCount)*16);
            if (windowEnabled) constantWindow.Upload(d2vr_replay_batch::Stage::Vertex,
                uploadStart,src,uploadCount,sendConstants);
            else if (batchEnabled) constants.Upload(d2vr_replay_batch::Stage::Vertex,
                uploadStart,src,uploadCount,sendConstants,src==(const float*)(dataBase+r.a[4]));
            else sendConstants(d2vr_replay_batch::Stage::Vertex,uploadStart,src,uploadCount);
            break;
        }
        case OP_SetVSConstI:
            if(FAILED(g_orig.SetVertexShaderConstantI(dev, r.a[0], (const int*)(dataBase + r.a[4]), r.a[1])))replayComplete=false;
            break;
        case OP_SetVSConstB:
            if(FAILED(g_orig.SetVertexShaderConstantB(dev, r.a[0], (const BOOL*)(dataBase + r.a[4]), r.a[1])))replayComplete=false;
            break;
        case OP_SetStreamSource: {
            // Resolve/validate before filtering: identical source handles can
            // become invalid through a failed or unsupported content update.
            auto* buffer=static_cast<IDirect3DVertexBuffer9*>(ReplayBuffer(
                reinterpret_cast<IUnknown*>(uintptr_t(r.a[1])),replayComplete));
            if(FAILED(bindings.Forward(Binding::Stream(r.a[0]),uintptr_t(buffer),r.a[2],r.a[3],
                [&](){return g_orig.SetStreamSource(dev,r.a[0],buffer,r.a[2],r.a[3]);})))replayComplete=false;
            break;
        }
        case OP_SetStreamSourceFreq:
            if(FAILED(bindings.Forward(Binding::Frequency(r.a[0]),r.a[1],0,0,[&](){return g_orig.SetStreamSourceFreq(dev, r.a[0], r.a[1]);})))replayComplete=false;
            break;
        case OP_BufferWrite:
            if(!ReplayBufferWrite(r,dataBase))replayComplete=false;
            break;
        case OP_SetIndices: {
            auto* buffer=static_cast<IDirect3DIndexBuffer9*>(ReplayBuffer(
                reinterpret_cast<IUnknown*>(uintptr_t(r.a[0])),replayComplete));
            if(FAILED(bindings.Forward(Binding::Indices,uintptr_t(buffer),0,0,
                [&](){return g_orig.SetIndices(dev,buffer);})))replayComplete=false;
            break;
        }
        case OP_SetPixelShader:
            {
            const auto shader=(IDirect3DPixelShader9*)(uintptr_t)r.a[0];
            if(FAILED(bindings.Forward(Binding::PixelShader,r.a[0],0,0,[&](){
                const HRESULT result=g_orig.SetPixelShader(dev,shader);
                if(SUCCEEDED(result)){g_replayPs=shader;SetActivePixelShaderMetadata(g_replayPs);}
                return result;
            })))replayComplete=false;
            }
            break;
        case OP_SetPSConstF: {
#ifdef D2VR_MATCHED_CAPTURE
            if (auditUploads) uploadCounts.Record(d2vr_replay_batch::Stage::Pixel);
#endif
            const float* values = (const float*)(dataBase + r.a[4]);
            float adjusted[224*4];
            bool copied = CompensatePsConstants(adjusted, values, r.a[0], r.a[1],
                                                g_activePsInverse, g_activePsViewExtents, sp);
            // Most packets need no PS compensation. Keep their arena pointer:
            // materializing an unused stack copy costs bandwidth and, for an
            // invalid >224-vector upload, used to overrun adjusted[].
            if (g_lightPosShift && sp.transX != 0.0f && r.a[0] == 0 &&
                r.a[1] > 0 && r.a[1] <= 224) {
                if (g_activePsHash == kShadowLightPsHash) {
                    // LightViewPosRadius (PS c0) is a position in view space and is uploaded
                    // by the engine relative to the live (left-eye) camera. The replay renders
                    // the right eye with an IPD offset, so the position must follow the
                    // geometry or the light lands elsewhere than the surface it lights.
                    if (!copied) memcpy(adjusted, values, sizeof(float) * 4 * r.a[1]);
                    adjusted[0] += sp.transX;
                    adjusted[1] += sp.transY;
                    copied = true;
                }
            }
            const float* values2 = copied ? adjusted : values;
            // Only eye-adjusted rows require carry. An ordinary replacement
            // upload removes overlapping old eye-specific values, including
            // when the same device registers are reused by a different PS.
            g_psEyeHistory.eyeNext.Invalidate(r.a[0],r.a[1]);
            if(copied)g_psEyeHistory.eyeNext.Write(r.a[0],r.a[1],values2,size_t(r.a[1])*16);
            if (windowEnabled) constantWindow.Upload(d2vr_replay_batch::Stage::Pixel,
                r.a[0],values2,r.a[1],sendConstants);
            else if (batchEnabled) constants.Upload(d2vr_replay_batch::Stage::Pixel,
                r.a[0],values2,r.a[1],sendConstants,values2==(const float*)(dataBase+r.a[4]));
            else {
#ifdef D2VR_MATCHED_CAPTURE
                const HRESULT uploaded=sendConstants(d2vr_replay_batch::Stage::Pixel,r.a[0],values2,r.a[1]);
                MatchedProjectionObserved(values,values2,r.a[0],r.a[1],g_activePsInverse,uploaded);
#else
                sendConstants(d2vr_replay_batch::Stage::Pixel,r.a[0],values2,r.a[1]);
#endif
            }
            break;
        }
        case OP_SetPSConstI:
            if(FAILED(g_orig.SetPixelShaderConstantI(dev, r.a[0], (const int*)(dataBase + r.a[4]), r.a[1])))replayComplete=false;
            break;
        case OP_SetPSConstB:
            if(FAILED(g_orig.SetPixelShaderConstantB(dev, r.a[0], (const BOOL*)(dataBase + r.a[4]), r.a[1])))replayComplete=false;
            break;
        case OP_StretchRect:
            if(FAILED(g_orig.StretchRect(dev, (IDirect3DSurface9*)(uintptr_t)r.a[0],
                              (r.n & 1) ? (const RECT*)(dataBase + r.a[3]) : nullptr,
                              (IDirect3DSurface9*)(uintptr_t)r.a[1],
                              (r.n & 2) ? (const RECT*)(dataBase + r.a[4]) : nullptr,
                              (D3DTEXTUREFILTERTYPE)r.a[2])))replayComplete=false;
            break;
        case OP_ColorFill:
            if(FAILED(g_orig.ColorFill(dev, (IDirect3DSurface9*)(uintptr_t)r.a[0],
                            r.n ? (const RECT*)(dataBase + r.a[2]) : nullptr, (D3DCOLOR)r.a[1])))replayComplete=false;
            break;
        case OP_UpdateSurface:
            // Texture *content* updates are shared between both eyes and the replay runs
            // after the live pass - the target already holds the data. Replaying them is
            // redundant AND dangerous (the game releases temp textures within the frame).
            break;
        case OP_UpdateTexture:
            break;
        case OP_ApplyStateBlock: {
            stateCache.Clear();bindings.Clear();
            InvalidateShadowAtlasPass();
            HOOK_MARK(900 + r.op);
            IDirect3DStateBlock9* sb = (IDirect3DStateBlock9*)(uintptr_t)r.a[0];
            // call the ORIGINAL Apply: the vtable points at our hook which would try to
            // record while the record lock is held here -> deadlock
            if (!sb || !g_origSBApply || FAILED(g_origSBApply(sb)))replayComplete=false;
            if(!ReplayInheritedBuffers(dev))replayComplete=false;
            g_vsConstantHistory.ReplayStateBlock();
            g_psEyeHistory.ReplayStateBlock();
            if(!SyncActiveShader(dev))replayComplete=false;
            HOOK_MARK(1900 + r.op);
            break;
        }
        default:
            break;
        }
        // Finish the packet at its LAST original constant command, within the
        // existing exception boundary. Never defer a driver fault onto the next
        // draw/state command or flush outside the protected replay loop.
        if (batchEnabled) {
            const Rec* next = i+1<g_rec.size() ? &g_rec[i+1] : nullptr;
            const auto stage = next && next->op==OP_SetVSConstF ? d2vr_replay_batch::Stage::Vertex :
                next && next->op==OP_SetPSConstF ? d2vr_replay_batch::Stage::Pixel :
                                                d2vr_replay_batch::Stage::None;
            if (windowEnabled) {
                // Scan only after a float packet. Each intervening binding is
                // visited once per stream, without a plan allocation. Flush at
                // the final FLOAT command, so driver faults stay within its SEH.
                if (r.op==OP_SetVSConstF || r.op==OP_SetPSConstF) {
                    const bool more=bindWindowEnabled ? MoreFloatBeforeBarrier(i) :
                        (next && stage!=d2vr_replay_batch::Stage::None);
                    if(!more) constantWindow.Flush(sendConstants);
                }
            } else if (!next || !constants.CanAppend(stage,next->a[0],next->a[1]))
                constants.Flush(sendConstants);
        }
        } __except (1) {
            d2vr_record_sync::RecoverReplayException();
            stateCache.Clear();bindings.Clear();constantReuse.Abort();
            replayComplete=false;
            constants.Abort(); constantWindow.Abort(); batchEnabled=false;
#ifdef D2VR_MATCHED_CAPTURE
            if (auditUploads) ++uploadCounts.exceptions;
#endif
            // The NVIDIA/D3D9 runtime can raise on stale resource pointers recorded
            // earlier in the frame (temp textures). Continue cleanup/scene commands,
            // but report failure so the partial right eye is never published/saved.
            static int s_replayErrs = 0;
            if (s_replayErrs++ < 20) {
                Log("[TrueStereo] replay: exception in record %zu op=%u a=[%u %u] - skipped, pair invalid",
                    i, r.op, r.a[0], r.a[1]);
            }
        }
    }
#ifdef D2VR_MATCHED_CAPTURE
    if (auditUploads) {
        g_constantUploadWindow.counts.Add(uploadCounts);
        g_constantUploadWindow.reused[0]+=constantReuse.skipped[0];
        g_constantUploadWindow.reused[1]+=constantReuse.skipped[1];
        ++g_constantUploadWindow.streams;
        g_constantUploadWindow.otherEyes += eye != 1;
        g_constantUploadWindow.batched += g_replayConstantBatch && !MatchedCaptureRecordingActive();
        g_constantUploadWindow.windowed += windowEnabled;
        g_constantUploadWindow.bindWindowed += bindWindowEnabled;
        g_constantUploadWindow.captureBypass += g_replayConstantBatch && MatchedCaptureRecordingActive();
    }
#endif
    FinishReplayPreparation();
    FinishPacketPreparation();
    d2vr_record_sync::Acquire();
    if(g_replayBufferVersions && g_bufferUnsafeAlias.load(std::memory_order_acquire))replayComplete=false;
    replayComplete=EndReplayRecording(replayComplete);
    g_vsConstantHistory.EndReplay(replayComplete);
    g_psEyeHistory.EndReplay(replayComplete);
    if(g_replayBufferVersions)ClearReplayBufferLookups();
    d2vr_record_sync::Release();
    g_replayEye = -1;
    return replayComplete;
}

// ------------------------------------------------------------- state block hooks
static HRESULT STDMETHODCALLTYPE Hook_SBApply(IDirect3DStateBlock9* sb) {
    d2vr_record_sync::NativeMutation();
    const HRESULT result=g_origSBApply ? g_origSBApply(sb):D3DERR_INVALIDCALL;
    if(FAILED(result))return result;
    InvalidateShadowAtlasPass();
    {
        RecLockGuard lock;
        if(!d2vr_record_sync::NativeMutation())return result;
        g_vsConstantHistory.live.Clear();
        if(!g_recActive){g_vsConstantHistory.eyeCarry.Clear();g_psEyeHistory.Clear();}
    }
    // Apply can restore VS/PS without passing through either shader setter.
    // Replay and our own snapshots already resynchronize those bindings. Do
    // the same for the live eye before its next constant upload/draw; otherwise
    // live and replay interpret the same native registers as different shaders.
    IDirect3DDevice9* device=nullptr;
    if(sb && SUCCEEDED(sb->GetDevice(&device)) && device) {
        if(!SyncActiveShader(device)) {
            RecLockGuard lock;
            if(g_recActive)g_recOverflow=true;
        }
    }
    else {
        SetActiveVertexShaderMetadata(nullptr);
        SetActivePixelShaderMetadata(nullptr);
        RecLockGuard lock;
        if(g_recActive)g_recOverflow=true;
    }
    if(device)device->Release();
    if (g_recActive) RecEmit(OP_ApplyStateBlock, 0, (uint32_t)(uintptr_t)sb);
    return result;
}

static void PatchStateBlock(IDirect3DStateBlock9* sb) {
    if (!sb || g_sbHooked || !g_stateBlockHookEnabled) return;
    void** vt = *reinterpret_cast<void***>(sb);
    // The runtime object layout can differ from the SDK header (we were burned twice).
    // Classify the tiny methods by their epilogue: "ret" (0xC3) = 0 stack args (Capture/Apply),
    // "ret 4" (0xC2 0x04 0x00) = 1 stack arg (GetDevice). Only hook when slots 4 and 5 are
    // BOTH 0-arg methods, which matches the documented Capture(4)/Apply(5) order.
    auto argcOf = [](void* fn) -> int {
        if (!fn) return -1;
        const uint8_t* p = (const uint8_t*)fn;
        __try {
            for (int i = 0; i < 96; ++i) {
                if (p[i] == 0xC2) return (p[i + 1] == 0x04 && p[i + 2] == 0x00) ? 1 : -2;
                if (p[i] == 0xC3) return 0;
            }
        } __except (1) {
            return -1;
        }
        return -1;
    };
    const int a4 = argcOf(vt[4]);
    const int a5 = argcOf(vt[5]);
    if (a4 != 0 || a5 != 0) {
        Log("[StateBlock] vtable layout unexpected (slot4 argc=%d slot5 argc=%d) - hook skipped", a4, a5);
        g_sbHooked = -1;   // do not retry
        return;
    }
    if (!NativeImageWriteAllowed(reinterpret_cast<uintptr_t>(&vt[5]),sizeof(void*))) return;
    DWORD old = 0;
    if (VirtualProtect(&vt[5], sizeof(void*), PAGE_READWRITE, &old)) {
        g_origSBApply = reinterpret_cast<PFN_SBApply>(vt[5]);
#ifdef D2VR_MATCHED_CAPTURE
        if(d2vr_command_history::configured){
            d2vr_command_history::originalApply=g_origSBApply;
            g_origSBApply=d2vr_command_history::Apply;
        }
#endif
        vt[5] = reinterpret_cast<void*>(&Hook_SBApply);
        VirtualProtect(&vt[5], sizeof(void*), old, &old);
        g_sbHooked = 1;
        Log("[StateBlock] Apply@5 hooked (orig=%p) - shader/state binds now recorded", g_origSBApply);
    }
}

typedef HRESULT(STDMETHODCALLTYPE* PFN_CreateStateBlock)(IDirect3DDevice9*, D3DSTATEBLOCKTYPE, IDirect3DStateBlock9**);
typedef HRESULT(STDMETHODCALLTYPE* PFN_EndStateBlock)(IDirect3DDevice9*, IDirect3DStateBlock9**);
typedef HRESULT(STDMETHODCALLTYPE* PFN_BeginStateBlock)(IDirect3DDevice9*);
static PFN_CreateStateBlock g_origCreateStateBlock = nullptr;
static PFN_EndStateBlock g_origEndStateBlock = nullptr;
static PFN_BeginStateBlock g_origBeginStateBlock = nullptr;

static HRESULT STDMETHODCALLTYPE Hook_BeginStateBlock(IDirect3DDevice9* dev) {
    if(d2vr_submission::requested)
        d2vr_submission::gate.Deny(d2vr_submission::Epoch::OpaqueStateBlock);
    d2vr_record_sync::NativeMutation();
    const HRESULT result=g_origBeginStateBlock(dev);
    d2vr_stateblock::Began(dev,result);
    return result;
}

static HRESULT STDMETHODCALLTYPE Hook_CreateStateBlock(IDirect3DDevice9* dev, D3DSTATEBLOCKTYPE t,
                                                       IDirect3DStateBlock9** out) {
    if(d2vr_submission::requested && !d2vr_submission::ConsumeInternalStateBlock())
        d2vr_submission::gate.Deny(d2vr_submission::Epoch::OpaqueStateBlock);
    HRESULT hr = g_origCreateStateBlock(dev, t, out);
    if (SUCCEEDED(hr) && out && *out) PatchStateBlock(*out);
    return hr;
}
static HRESULT STDMETHODCALLTYPE Hook_EndStateBlock(IDirect3DDevice9* dev, IDirect3DStateBlock9** out) {
    if(d2vr_submission::requested)
        d2vr_submission::gate.Deny(d2vr_submission::Epoch::OpaqueStateBlock);
    d2vr_record_sync::NativeMutation();
    HRESULT hr = g_origEndStateBlock(dev, out);
    d2vr_stateblock::Ended(dev,hr);
    if (SUCCEEDED(hr) && out && *out) PatchStateBlock(*out);
    return hr;
}

// ------------------------------------------------------------- hook installation
static bool InstallReplayHooks(void* dev) {
    D3DCAPS9 bufferCaps{};
    if(g_replayBufferVersions && SUCCEEDED(static_cast<IDirect3DDevice9*>(dev)->GetDeviceCaps(&bufferCaps)))
        g_bufferMaxStreams=std::min<UINT>(16,bufferCaps.MaxStreams);
    struct Slot { int idx; void** dst; void* hook; const char* name; };
#define ORIG(field) ((void**)&g_orig.field)
    Slot slots[] = {
        { 26, (void**)&g_createVB, (void*)&Hook_CreateVB, "CreateVB@26" },
        { 27, (void**)&g_createIB, (void*)&Hook_CreateIB, "CreateIB@27" },
        { 30, ORIG(UpdateSurface), (void*)&Hook_UpdateSurface, "UpdateSurface@30" },
        { 31, ORIG(UpdateTexture), (void*)&Hook_UpdateTexture, "UpdateTexture@31" },
        { 34, ORIG(StretchRect), (void*)&Hook_StretchRect, "StretchRect@34" },
        { 35, ORIG(ColorFill), (void*)&Hook_ColorFill, "ColorFill@35" },
        { 37, ORIG(SetRenderTarget), (void*)&Hook_SetRenderTarget, "SetRT@37" },
        { 43, ORIG(Clear), (void*)&Hook_Clear, "Clear@43" },
        { 44, ORIG(SetTransform), (void*)&Hook_SetTransform, "SetTransform@44" },
        { 47, ORIG(SetViewport), (void*)&Hook_SetViewport, "SetViewport@47" },
        { 55, ORIG(SetClipPlane), (void*)&Hook_SetClipPlane, "SetClipPlane@55" },
        { 57, ORIG(SetRenderState), (void*)&Hook_SetRenderState, "SetRS@57" },
        { 59, (void**)&g_origCreateStateBlock, (void*)&Hook_CreateStateBlock, "CreateStateBlock@59" },
        { 60, (void**)&g_origBeginStateBlock, (void*)&Hook_BeginStateBlock, "BeginStateBlock@60" },
        { 61, (void**)&g_origEndStateBlock, (void*)&Hook_EndStateBlock, "EndStateBlock@61" },
        { 67, ORIG(SetTextureStageState), (void*)&Hook_SetTextureStageState, "SetTSS@67" },
        { 69, ORIG(SetSamplerState), (void*)&Hook_SetSamplerState, "SetSamp@69" },
        { 75, ORIG(SetScissorRect), (void*)&Hook_SetScissorRect, "SetScissor@75" },
        { 81, ORIG(DrawPrimitive), (void*)&Hook_DrawPrimitive, "DP@81" },
        { 82, ORIG(DrawIndexedPrimitive), (void*)&Hook_DrawIndexedPrimitive, "DIP@82" },
        { 83, ORIG(DrawPrimitiveUP), (void*)&Hook_DrawPrimitiveUP, "DPUP@83" },
        { 84, ORIG(DrawIndexedPrimitiveUP), (void*)&Hook_DrawIndexedPrimitiveUP, "DIPUP@84" },
        { 87, ORIG(SetVertexDeclaration), (void*)&Hook_SetVertexDeclaration, "SetVDecl@87" },
        { 89, ORIG(SetFVF), (void*)&Hook_SetFVF, "SetFVF@89" },
        { 91, ORIG(CreateVertexShader), (void*)&Hook_CreateVertexShader, "CreateVS@91" },
        { 92, ORIG(SetVertexShader), (void*)&Hook_SetVertexShader, "SetVS@92" },
        { 96, ORIG(SetVertexShaderConstantI), (void*)&Hook_SetVSConstI, "SetVSCI@96" },
        { 98, ORIG(SetVertexShaderConstantB), (void*)&Hook_SetVSConstB, "SetVSCB@98" },
        { 100, ORIG(SetStreamSource), (void*)&Hook_SetStreamSource, "SetStream@100" },
        { 102, ORIG(SetStreamSourceFreq), (void*)&Hook_SetStreamSourceFreq, "SetStreamFreq@102" },
        { 104, ORIG(SetIndices), (void*)&Hook_SetIndices, "SetIndices@104" },
        { 107, ORIG(SetPixelShader), (void*)&Hook_SetPixelShader, "SetPS@107" },
        { 106, ORIG(CreatePixelShader), (void*)&Hook_CreatePixelShader, "CreatePS@106" },
        { 109, ORIG(SetPixelShaderConstantF), (void*)&Hook_SetPSConstF, "SetPSCF@109" },
        { 111, ORIG(SetPixelShaderConstantI), (void*)&Hook_SetPSConstI, "SetPSCI@111" },
        { 113, ORIG(SetPixelShaderConstantB), (void*)&Hook_SetPSConstB, "SetPSCB@113" },
    };
#undef ORIG
    int ok = 0;
    int installed = 0;
    for (Slot& s : slots) {
        if(!g_replayBufferVersions && s.idx==27)continue;
        const bool wantRecordHooks = (g_hookMask & 1) != 0;
        const bool wantVsHooks = (s.idx == 91 || s.idx == 92) ? ((g_hookMask & 4) != 0) : wantRecordHooks;
        if (!wantVsHooks) continue;
        void* orig = PatchVTable(dev, s.idx, s.hook);
        if (orig) { *s.dst = orig; ++ok; }
        ++installed;
    }
    Log("Replay hooks installed: %d/%d (mask=0x%X)", ok, installed, g_hookMask);
    if(!g_replayBufferVersions && (g_hookMask&1))
        Log("[UIVertices] VS7070C5BC DrawPrimitive snapshots: owned CPU bytes, stream-0 restoration; general VB/IB replicas remain OFF");
    return ok > 20;
}

} // namespace d2vr_replay
