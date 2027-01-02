// ViceHUD Native v0.14.0 — Standalone Offline PS5 C++20 Full 4-Library Subtitle Payload for GTA VI (PPSA38500)
// Zero PC, Zero Network, Zero ps5debug required at runtime.
// v0.13.0:
//   - Unified standalone 4K Dialogue Subtitle Bar (top/bottom/custom Y, single-lang & bilingual, independent story policy)
//   - 10-row adaptive settings card, Dialogue Subtitles submenu, live tactical pill & real-line previews, 3-state song banner
//   - VHMBOX07/VHSTAT09 (17 text slots, 12 rects, 640 B HTML) with safe V6->V7 hot-upgrade recovery & 002/003 capability gating

#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <ps5/kernel.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cinttypes>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "index.hpp"
#include "npc_placement.hpp"
#include "game_profile.h"
#include "npc_spatial.h"
#include "track_metadata.h"
#include "vice_config.h"
#include "web_settings.h"
#include "native_menu.h"
#include "gfx_html.h"
#include "npc_roles.h"
#include "npc_speaker_style.h"
#include "lyric_layout.h"
#include "dialogue_policy.h"
#include "dialogue_bar.h"
#include "stub_recovery.h"

extern "C" int sceKernelGetAppInfo(int pid, void* info);

namespace {

// ---- Active Dual-Version GTA VI Runtime Profile (auto-detected: 01.002.001 or 01.003.001, ASLR-relocated) ----
GameProfile g_active_gp = kProfiles[0];
const GameProfile* g_gp = &g_active_gp;

#define kAddrPlayerPedId   (g_gp->player_ped_id)
#define kAddrHookSite      (g_gp->hook_site)
#define kAddrCaveA12       (g_gp->cave_sub)
#define kAddrMailbox       (g_gp->cave_sub + kSubStubMailboxOffset)
#define kCardCaveAddr      (g_gp->cave_card)
#define kCardMboxAddr      (g_gp->card_mbox_addr)
#define kCardStateAddr     (g_gp->card_state_addr)

#define kAddrAcqSlot       (g_gp->acq_slot)
#define kAddrAcqOrig       (g_gp->acq_orig)
#define kAddrHudList       (g_gp->hud_list)
#define kAddrHudReady      (g_gp->hud_ready)

#define kAddrSubMgrPtr     (g_gp->sub_mgr_ptr)
#define kAddrGameTimeMs    (g_gp->game_time_ms)
#define kAddrCodePaused    (g_gp->code_paused)
#define kAddrUserPaused    (g_gp->user_paused)
#define kAddrSysPaused     (g_gp->sys_paused)

#define kAddrWavePool      (g_gp->wave_pool)
#define kAddrActiveMask    (g_gp->active_mask)
#define kAddrNodeKinds     (g_gp->node_kinds)
#define kAddrWaveVtable    (g_gp->wave_vtable)
#define kAddrRecvVtable    (g_gp->recv_vtable)
#define kAddrBankPoolPtr   (g_gp->bank_pool_ptr)
constexpr uint32_t kBankStride = 0x870u;
#define kAddrAudioEngine   (g_gp->audio_engine)
#define kAddrEdgeTable     (g_gp->edge_table)
#define kAddrRadioMgrPtr   (g_gp->radio_mgr_ptr)
#define kAddrTextObjVtable (g_gp->text_obj_vtable)
#define kAddrTextStorePool (g_gp->text_store_pool)
#define kAddrTextStoreStrd (g_gp->text_store_stride)
#define kAddrTextStoreCnt  (g_gp->text_store_count)
#define kAddrTextStoreBmp  (g_gp->text_store_bitmap)
#define kAddrPadCallSite   (g_gp->pad_call_site)
#define kAddrPadPlt        (g_gp->pad_plt)
#define kPadCaveAddr       (g_gp->cave_sub + VH_PAD_STUB_OFFSET)
#define kPadMboxAddr       (g_gp->card_mbox_addr + VH_PAD_MBOX_OFFSET)
#define kPadMboxLegacyAddr (g_gp->card_mbox_addr + VH_PAD_MBOX_OFFSET_LEGACY)

inline bool build_supports_dialogue_backdrop() {
    return std::strcmp(g_gp->version_name, "01.002.001") != 0;
}

constexpr uint8_t kOrigPlayerPedPrologue[8] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56};
#define kOrigHookCall  (g_gp->orig_hook_call)
#define kOrigCaveA12   (g_gp->orig_cave_sub)
#define kOrigCaveB04   (g_gp->orig_cave_card)
#define kOrigPadCall   (g_gp->orig_pad_call)
#define kSubStubBytes  (g_gp->sub_stub_bytes)
#define kCardStubBytes (g_gp->card_stub_bytes)
#define kPadStubBytes  (g_gp->pad_stub_bytes)

constexpr const char* kVhiPath   = "/data/vicehud/vicehud.vhi";
constexpr const char* kVhbPath   = "/data/vicehud/vicehud_banks.vhb";
constexpr const char* kLogPath   = "/data/vicehud/vicehud.log";
constexpr const char* kStopPath  = "/data/vicehud/stop";
constexpr const char* kPidPath   = "/data/vicehud/vicehud.pid";
constexpr const char* kConfigPath = "/data/vicehud/config.ini";
constexpr const char* kLangPath   = "/data/vicehud/lang.ini";

// Verified 8-digit GTA VI HUD_COLOR hashes (bottom native subtitle bar)
constexpr const char* kColorDispatch = "96085f9c";
constexpr const char* kColorPolice   = "142600a0";
constexpr const char* kColorNpc      = "30a77f66";
constexpr const char* kColorRadio    = "20D8288E";

// Verified audio bus hashes (matching Leonida Cue lc_mix_probe / lc_level083)
constexpr uint32_t kBusScannerPos      = 0xa610d2d8u;
constexpr uint32_t kBusScannerPosExact = 0x4fffc836u;
constexpr uint32_t kBusScannerFE       = 0x843c78a4u;
constexpr uint32_t kBusScannerFEExact  = 0x95aa46c3u;
constexpr uint32_t kBusSpeech          = 0x09bbf7c4u;
constexpr uint32_t kBusSpeechExact     = 0xb66d5e88u;
constexpr uint32_t kBusRadio           = 0x6e24e5b7u;
constexpr uint32_t kBusRadioExact      = 0x73adb686u;
constexpr uint32_t kBusSfxMix          = 0x80474388u;
constexpr uint32_t kBusSfxMixExact     = 0xe37b5d57u;
constexpr uint32_t kBusBedChannels     = 0xc990c3a7u;
constexpr uint32_t kBusBandpass        = 0xe1a71512u;
constexpr uint32_t kBusBandpassExact   = 0xb63f565au;

constexpr uint32_t kBusSpchDsp[8] = {
    0x8b645b27u, 0x3d313ec2u, 0x95906f73u, 0x7fce43efu,
    0x789db58eu, 0x61ee8830u, 0xda69f925u, 0xccb35db8u
};
constexpr uint32_t kBusRadioDjSc[8] = {
    0xb20acf4eu, 0x9ba8a28au, 0x8d9e0675u, 0x0723f983u,
    0xf90e5d58u, 0x074af9d5u, 0xf9155d6au, 0x31f94f31u
};
constexpr uint32_t kBusRadioMono[8] = {
    0xbb7d3103u, 0x3b69b0eau, 0x30751b01u, 0x62ceffb4u,
    0xf4162244u, 0x511ddc42u, 0xe37700f6u, 0x15bde583u
};
constexpr uint32_t kBusRadioStereo[8] = {
    0x600cb520u, 0xb130d76bu, 0xc3f6fcf7u, 0x44ea7edcu,
    0x0711032au, 0x184ca5a1u, 0x6a8f4a25u, 0xebe4ccceu
};

constexpr bool is_scanner_fe(uint32_t h)  { return h == kBusScannerFE || h == kBusScannerFEExact; }
constexpr bool is_scanner_pos(uint32_t h) { return h == kBusScannerPos || h == kBusScannerPosExact; }
constexpr bool is_speech_bus(uint32_t h)  { return h == kBusSpeech || h == kBusSpeechExact; }
constexpr bool is_radio_bus(uint32_t h)   { return h == kBusRadio || h == kBusRadioExact; }
constexpr bool is_sfx_mix(uint32_t h)     { return h == kBusSfxMix || h == kBusSfxMixExact; }
constexpr bool is_bed_bus(uint32_t h)     { return h == kBusBedChannels; }
constexpr bool is_bandpass(uint32_t h)    { return h == kBusBandpass || h == kBusBandpassExact; }

constexpr int spch_dsp_lane(uint32_t h) {
    for (int i = 0; i < 8; ++i) if (kBusSpchDsp[i] == h) return i;
    return -1;
}
constexpr int radio_dj_lane(uint32_t h) {
    for (int i = 0; i < 8; ++i) if (kBusRadioDjSc[i] == h) return i;
    return -1;
}
constexpr int radio_ms_lane(uint32_t h) {
    for (int i = 0; i < 8; ++i) if (kBusRadioMono[i] == h || kBusRadioStereo[i] == h) return i;
    return -1;
}

// Audibility thresholds with hysteresis (onset vs release)
constexpr float kMinGainScannerFE   = 0.005f;
constexpr float kMinGainSpeechPol   = 0.016f;
constexpr float kKeepGainSpeechPol  = 0.007f;
constexpr float kMinGainScannerPos  = 0.030f;
constexpr float kMinGainSpeechNpc   = 0.016f;
constexpr float kKeepGainSpeechNpc  = 0.007f;
constexpr float kMinGainWorldRadio  = 0.350f;
constexpr uint64_t kHysteresisMs    = 650ULL;

volatile sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

ViceConfig g_shared_cfg;
vicehud_web::RuntimeStatus g_rt_status;
pthread_mutex_t g_cfg_mtx = PTHREAD_MUTEX_INITIALIZER;
std::atomic<uint32_t> g_cfg_gen{1};
pthread_mutex_t g_kmem_mtx = PTHREAD_MUTEX_INITIALIZER;
std::atomic<int> g_head_urgent{0};
std::string g_vhi_tag;
vicehud_lang::ViceLang g_lang = vicehud_lang::ViceLang::make_preset(vicehud_lang::LangPreset::ZhHans);
vicehud_html::ScriptLocale g_game_script_locale = vicehud_html::ScriptLocale::Chinese;

void refresh_active_lang(const ViceConfig& cfg) {
    g_lang = vicehud_lang::ViceLang::load_resolved(cfg.ui_lang, g_vhi_tag, kLangPath);
    g_game_script_locale = vicehud_html::resolve_game_script_locale(
        g_vhi_tag, g_lang.active_code, g_lang.custom_loaded);
    pthread_mutex_lock(&g_cfg_mtx);
    g_rt_status.vhi_tag = g_vhi_tag;
    g_rt_status.active_lang = g_lang.active_code;
    g_rt_status.lang_ini_loaded = g_lang.custom_loaded;
    pthread_mutex_unlock(&g_cfg_mtx);
}

uint64_t mono_ms() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000ULL + static_cast<uint64_t>(ts.tv_nsec) / 1000000ULL;
}

uint64_t mono_us() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000ULL + static_cast<uint64_t>(ts.tv_nsec) / 1000ULL;
}

FILE* g_log = nullptr;
size_t g_log_bytes = 0;

void logf(const char* fmt, ...) {
    if (!g_log) return;
    if (g_log_bytes > 512 * 1024) {
        fclose(g_log);
        g_log = fopen(kLogPath, "wb");
        g_log_bytes = 0;
        if (!g_log) return;
    }
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    uint64_t t = mono_ms();
    int w = fprintf(g_log, "[%llu.%03llu] %s\n",
                    static_cast<unsigned long long>(t / 1000ULL),
                    static_cast<unsigned long long>(t % 1000ULL),
                    buf);
    fflush(g_log);
    if (w > 0) g_log_bytes += static_cast<size_t>(w);
}

// ---- Page-Safe & Thread-Safe Kernel Process Memory R/W (4 KiB split for ps5-payload-sdk v0.50) ----
class GameMem {
public:
    pid_t pid = -1;
    bool urgent = false;

    int read_rc(uint64_t va, void* dst, size_t n) const {
        if (pid <= 0 || va < 0x4000) return -2;
        auto* out = static_cast<uint8_t*>(dst);
        for (size_t off = 0; off < n;) {
            if (!urgent && g_head_urgent.load(std::memory_order_relaxed) > 0) {
                usleep(400);
            }
            uint64_t a = va + off;
            size_t k = std::min<size_t>(n - off, 4096u - static_cast<size_t>(a & 4095u));
            pthread_mutex_lock(&g_kmem_mtx);
            int rc = kernel_proc_copyout(pid, static_cast<intptr_t>(a), out + off, k);
            pthread_mutex_unlock(&g_kmem_mtx);
            if (rc != 0) return rc;
            off += k;
        }
        return 0;
    }

    bool read(uint64_t va, void* dst, size_t n) const {
        return read_rc(va, dst, n) == 0;
    }

    bool write(uint64_t va, const void* src, size_t n) const {
        if (pid <= 0 || va < 0x4000) return false;
        const auto* in = static_cast<const uint8_t*>(src);
        for (size_t off = 0; off < n;) {
            if (!urgent && g_head_urgent.load(std::memory_order_relaxed) > 0) {
                usleep(400);
            }
            uint64_t a = va + off;
            size_t k = std::min<size_t>(n - off, 4096u - static_cast<size_t>(a & 4095u));
            pthread_mutex_lock(&g_kmem_mtx);
            int rc = kernel_proc_copyin(pid, in + off, static_cast<intptr_t>(a), k);
            pthread_mutex_unlock(&g_kmem_mtx);
            if (rc != 0) return false;
            off += k;
        }
        return true;
    }

    template <typename T>
    bool get(uint64_t va, T& v) const {
        return read(va, &v, sizeof(T));
    }

    template <typename T>
    bool put(uint64_t va, const T& v) const {
        return write(va, &v, sizeof(T));
    }
};

bool title_of_pid(pid_t pid, char out[16]) {
    uint8_t info[0x100]{};
    if (sceKernelGetAppInfo(pid, info) != 0) return false;
    for (size_t i = 0; i + 9 <= sizeof(info); ++i) {
        size_t k = 0;
        for (; k < 9; ++k) {
            uint8_t c = info[i + k];
            if (k < 4 ? (c < 'A' || c > 'Z') : (c < '0' || c > '9')) break;
        }
        if (k == 9) {
            std::memcpy(out, info + i, 9);
            out[9] = '\0';
            return true;
        }
    }
    return false;
}

uint64_t get_eboot_mapbase(pid_t pid) {
    if (pid <= 0) return kNominalEbootBase;
    uint32_t h = 0;
    if (kernel_dynlib_handle(pid, "eboot.bin", &h) == 0) {
        uint64_t mb = static_cast<uint64_t>(kernel_dynlib_mapbase_addr(pid, h));
        if (mb >= 0x400000ULL) return mb;
    }
    uint64_t mb0 = static_cast<uint64_t>(kernel_dynlib_mapbase_addr(pid, 0));
    if (mb0 >= 0x400000ULL) return mb0;
    return kNominalEbootBase;
}

const GameProfile* detect_game_profile(const GameMem& mem, GameProfile* out_relocated = nullptr,
                                       uint64_t* out_mapbase = nullptr) {
    const uint64_t mapbase = get_eboot_mapbase(mem.pid);
    if (out_mapbase) *out_mapbase = mapbase;
    const int64_t slide = static_cast<int64_t>(mapbase) - static_cast<int64_t>(kNominalEbootBase);
    for (const auto& p : kProfiles) {
        uint8_t sig[8] = {0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa};
        const uint64_t va = static_cast<uint64_t>(static_cast<int64_t>(p.player_ped_id) + slide);
        if (mem.read(va, sig, 8) && std::memcmp(sig, kOrigPlayerPedPrologue, 8) == 0) {
            if (out_relocated) *out_relocated = relocate_game_profile(p, mapbase);
            return &p;
        }
    }
    return nullptr;
}

int dmap_probe_read(uint64_t proc, uint64_t va, void* out, size_t len,
                    uint64_t* out_vmspace = nullptr, uint64_t* out_pml4 = nullptr,
                    uint64_t* out_cr3 = nullptr, uint64_t* out_pa = nullptr) {
    if (proc < 0xffff000000000000ULL || KERNEL_OFFSET_PROC_P_VMSPACE <= 0 || KERNEL_OFFSET_VMSPACE_VM_PMAP <= 0) {
        return -10;
    }
    uint64_t vmspace = 0, pm_pml4 = 0, pm_cr3 = 0;
    if (kernel_copyout(static_cast<intptr_t>(proc + static_cast<uint64_t>(KERNEL_OFFSET_PROC_P_VMSPACE)),
                       &vmspace, sizeof(vmspace)) != 0 || vmspace < 0xffff000000000000ULL) {
        return -11;
    }
    uint64_t pmap = vmspace + static_cast<uint64_t>(KERNEL_OFFSET_VMSPACE_VM_PMAP);
    if (kernel_copyout(static_cast<intptr_t>(pmap + 0x20ULL), &pm_pml4, sizeof(pm_pml4)) != 0 ||
        kernel_copyout(static_cast<intptr_t>(pmap + 0x28ULL), &pm_cr3, sizeof(pm_cr3)) != 0) {
        return -12;
    }
    if (out_vmspace) *out_vmspace = vmspace;
    if (out_pml4) *out_pml4 = pm_pml4;
    if (out_cr3) *out_cr3 = pm_cr3;
    if (pm_pml4 < 0xffff000000000000ULL || pm_cr3 == 0 || (pm_cr3 & 0xfffULL) != 0) {
        return -13;
    }
    uint64_t dmap_base = pm_pml4 - pm_cr3;
    if (dmap_base < 0xffff000000000000ULL) return -14;

    uint64_t table_pa = pm_cr3 & 0x000ffffffffff000ULL;
    uint64_t pa = 0;
    for (int shift = 39; shift >= 12; shift -= 9) {
        uint64_t idx = (va >> shift) & 0x1ffULL;
        uint64_t pte = 0;
        if (kernel_copyout(static_cast<intptr_t>(dmap_base + table_pa + idx * 8ULL), &pte, sizeof(pte)) != 0) {
            return -20 - shift;
        }
        if ((pte & 1ULL) == 0) {
            return -100 - shift; // page not present at this level
        }
        if (shift == 12 || ((shift == 21 || shift == 30) && (pte & 0x80ULL) != 0)) {
            uint64_t page_mask = (1ULL << shift) - 1ULL;
            uint64_t frame_mask = 0x000ffffffffff000ULL & ~page_mask;
            pa = (pte & frame_mask) | (va & page_mask);
            break;
        }
        table_pa = pte & 0x000ffffffffff000ULL;
    }
    if (out_pa) *out_pa = pa;
    if (pa == 0) return -15;
    if (kernel_copyout(static_cast<intptr_t>(dmap_base + pa), out, len) != 0) {
        return -16;
    }
    return 0;
}

void log_signature_probe_diag(const GameMem& mem) {
    static pid_t s_last_pid = -1;
    static uint64_t s_last_ms = 0;
    uint64_t now = mono_ms();
    if (mem.pid == s_last_pid && now - s_last_ms < 60000ULL) return;
    s_last_pid = mem.pid;
    s_last_ms = now;

    uint32_t fw = kernel_get_fw_version();
    uint64_t kdata = static_cast<uint64_t>(KERNEL_ADDRESS_DATA_BASE);
    uint64_t allproc = static_cast<uint64_t>(KERNEL_ADDRESS_ALLPROC);
    uint64_t proc = allproc ? static_cast<uint64_t>(kernel_get_proc(mem.pid)) : 0ULL;
    uint32_t eboot_h = 0;
    int rc_dh = kernel_dynlib_handle(mem.pid, "eboot.bin", &eboot_h);
    uint64_t mb0 = static_cast<uint64_t>(kernel_dynlib_mapbase_addr(mem.pid, 0));
    uint64_t mbh = (rc_dh == 0) ? static_cast<uint64_t>(kernel_dynlib_mapbase_addr(mem.pid, eboot_h)) : 0ULL;
    logf("SigDiag Env: fw=0x%08x kdata=0x%llx allproc=0x%llx proc=0x%llx mapbase0=0x%llx eboot(rc=%d,h=%u)=0x%llx",
         fw,
         static_cast<unsigned long long>(kdata),
         static_cast<unsigned long long>(allproc),
         static_cast<unsigned long long>(proc),
         static_cast<unsigned long long>(mb0),
         rc_dh, eboot_h,
         static_cast<unsigned long long>(mbh));

    // Fill with 0xAA sentinel so we distinguish real zero bytes vs untouched buffer (mdbg_memop copied==0).
    uint8_t elf4[4] = {0xaa, 0xaa, 0xaa, 0xaa};
    int rc_elf = mem.read_rc(0x400000ULL, elf4, sizeof(elf4));
    logf("SigDiag PID=%d: hdr@0x400000 rc=%d [%02x %02x %02x %02x] (sentinel=aa)",
         static_cast<int>(mem.pid), rc_elf, elf4[0], elf4[1], elf4[2], elf4[3]);

    uint64_t probe_base = (mbh >= 0x400000ULL) ? mbh : ((mb0 >= 0x400000ULL) ? mb0 : 0x400000ULL);
    if (probe_base != 0x400000ULL) {
        uint8_t rel4[4] = {0xaa, 0xaa, 0xaa, 0xaa};
        int rc_rel = mem.read_rc(probe_base, rel4, sizeof(rel4));
        logf("SigDiag MapBase: hdr@0x%llx rc=%d [%02x %02x %02x %02x]",
             static_cast<unsigned long long>(probe_base), rc_rel, rel4[0], rel4[1], rel4[2], rel4[3]);
    }

    uint64_t vmspace = 0, pml4 = 0, cr3 = 0, pa_hdr = 0, pa_ped = 0;
    uint8_t dm_hdr[4] = {0xaa, 0xaa, 0xaa, 0xaa};
    uint8_t dm_ped[8] = {0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa};
    int rc_dm_hdr = dmap_probe_read(proc, probe_base, dm_hdr, sizeof(dm_hdr), &vmspace, &pml4, &cr3, &pa_hdr);
    uint64_t ped003_va = probe_base + (kProfiles[1].player_ped_id - 0x400000ULL);
    int rc_dm_ped = dmap_probe_read(proc, ped003_va, dm_ped, sizeof(dm_ped), nullptr, nullptr, nullptr, &pa_ped);
    logf("SigDiag DMAP: vm=0x%llx pml4=0x%llx cr3=0x%llx | hdr@0x%llx rc=%d pa=0x%llx [%02x %02x %02x %02x] | "
         "ped003@0x%llx rc=%d pa=0x%llx [%02x %02x %02x %02x %02x %02x %02x %02x]",
         static_cast<unsigned long long>(vmspace),
         static_cast<unsigned long long>(pml4),
         static_cast<unsigned long long>(cr3),
         static_cast<unsigned long long>(probe_base), rc_dm_hdr, static_cast<unsigned long long>(pa_hdr),
         dm_hdr[0], dm_hdr[1], dm_hdr[2], dm_hdr[3],
         static_cast<unsigned long long>(ped003_va), rc_dm_ped, static_cast<unsigned long long>(pa_ped),
         dm_ped[0], dm_ped[1], dm_ped[2], dm_ped[3], dm_ped[4], dm_ped[5], dm_ped[6], dm_ped[7]);

    for (const auto& p : kProfiles) {
        uint8_t ped8[8] = {0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa};
        uint8_t hk5[5] = {0xaa, 0xaa, 0xaa, 0xaa, 0xaa};
        int rc_ped = mem.read_rc(p.player_ped_id, ped8, sizeof(ped8));
        int rc_hk = mem.read_rc(p.hook_site, hk5, sizeof(hk5));
        int hk_match = (rc_hk == 0 && std::memcmp(hk5, p.orig_hook_call, 5) == 0) ? 1 : 0;
        logf("SigDiag %s: ped@0x%llx rc=%d [%02x %02x %02x %02x %02x %02x %02x %02x] | "
             "hook@0x%llx rc=%d [%02x %02x %02x %02x %02x] match=%d",
             p.version_name,
             static_cast<unsigned long long>(p.player_ped_id), rc_ped,
             ped8[0], ped8[1], ped8[2], ped8[3], ped8[4], ped8[5], ped8[6], ped8[7],
             static_cast<unsigned long long>(p.hook_site), rc_hk,
             hk5[0], hk5[1], hk5[2], hk5[3], hk5[4], hk_match);
    }
}

bool is_known_gta6_title(const char* tid) {
    return std::strcmp(tid, "PPSA38500") == 0 || std::strcmp(tid, "PPSA01547") == 0;
}

pid_t find_gta6_pid(char out_tid[16] = nullptr) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t sz = 0;
    if (sysctl(mib, 4, nullptr, &sz, nullptr, 0) != 0 || sz == 0) return -1;
    std::vector<uint8_t> buf(sz + sz / 4);
    sz = buf.size();
    if (sysctl(mib, 4, buf.data(), &sz, nullptr, 0) != 0) return -1;
    pid_t fallback_known_pid = -1;
    char fallback_tid[16]{};
    for (size_t off = 0; off + sizeof(kinfo_proc) <= sz;) {
        auto* ki = reinterpret_cast<const kinfo_proc*>(buf.data() + off);
        if (ki->ki_structsize <= 0) break;
        off += static_cast<size_t>(ki->ki_structsize);
        if (ki->ki_pid <= 0 || std::strncmp(ki->ki_comm, "eboot.bin", 9) != 0) continue;
        char tid[16]{};
        if (!title_of_pid(ki->ki_pid, tid) || std::strncmp(tid, "PPSA", 4) != 0) continue;
        // Match any regional GTA VI SKU (PPSA38500, PPSA01547, etc.) via read-only code signature.
        GameMem probe;
        probe.pid = ki->ki_pid;
        if (detect_game_profile(probe) != nullptr) {
            if (out_tid) {
                std::strncpy(out_tid, tid, 15);
                out_tid[15] = '\0';
            }
            return ki->ki_pid;
        }
        if (fallback_known_pid < 0 && is_known_gta6_title(tid)) {
            fallback_known_pid = ki->ki_pid;
            std::strncpy(fallback_tid, tid, 15);
            fallback_tid[15] = '\0';
        }
    }
    if (fallback_known_pid > 0) {
        if (out_tid) {
            std::strncpy(out_tid, fallback_tid, 15);
            out_tid[15] = '\0';
        }
        return fallback_known_pid;
    }
    return -1;
}

// ---- VHB1 Compact Bank-Fingerprint Table ----
#pragma pack(push, 1)
struct VhbHeader {
    char magic[4];
    uint32_t bank_count;
    uint32_t stream_count;
    uint32_t reserved;
};
struct BankRec {
    uint64_t bank_val;
    uint8_t prio;
    uint8_t flags;       // bit0: radio _00000000_ parent, bit1: has _s<ord> aliases
    uint16_t stream_cnt;
    uint32_t pad;
};
struct StreamMapRec {
    uint32_t stream_id;
    uint16_t bank_idx;
    uint16_t ord_hint;   // 0xffff if none
};
#pragma pack(pop)

static_assert(sizeof(VhbHeader) == 16);
static_assert(sizeof(BankRec) == 16);
static_assert(sizeof(StreamMapRec) == 8);

struct BankMatchInfo {
    int bank_idx = -1;
    uint32_t hit = 0;
    uint32_t uniq = 0;
};

class BankTable {
public:
    std::vector<BankRec> banks;
    std::vector<StreamMapRec> streams;

    bool load(const char* path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        VhbHeader h{};
        if (!f.read(reinterpret_cast<char*>(&h), sizeof(h))) return false;
        if (std::memcmp(h.magic, "VHB1", 4) != 0 || !h.bank_count || !h.stream_count) return false;
        banks.resize(h.bank_count);
        streams.resize(h.stream_count);
        if (!f.read(reinterpret_cast<char*>(banks.data()), banks.size() * sizeof(BankRec))) return false;
        if (!f.read(reinterpret_cast<char*>(streams.data()), streams.size() * sizeof(StreamMapRec))) return false;
        return true;
    }

    std::pair<const StreamMapRec*, const StreamMapRec*> range_for_stream(uint32_t sid) const {
        auto lo = std::lower_bound(streams.begin(), streams.end(), sid,
            [](const StreamMapRec& r, uint32_t v) { return r.stream_id < v; });
        auto hi = lo;
        while (hi != streams.end() && hi->stream_id == sid) ++hi;
        return {&*lo, &*hi};
    }

    BankMatchInfo match_adat(uint8_t layout, const std::vector<uint32_t>& words) const {
        BankMatchInfo out{};
        if (words.empty()) return out;

        if (layout == 0x25) {
            if (words.size() != 2) return out;
            uint32_t sid = words[1] & 0x1fffffffu;
            auto [b, e] = range_for_stream(sid);
            for (auto p = b; p != e; ++p) {
                const auto& br = banks[p->bank_idx];
                if (br.prio == 2 && (br.flags & 1u) != 0 && br.stream_cnt == 1) {
                    out.bank_idx = static_cast<int>(p->bank_idx);
                    out.hit = 1;
                    out.uniq = 2;
                    return out;
                }
            }
            return out;
        }

        if (layout != 0x02) return out;

        std::vector<uint32_t> uniq;
        uniq.reserve(words.size());
        for (uint32_t w : words) uniq.push_back(w & 0x1fffffffu);
        std::sort(uniq.begin(), uniq.end());
        uniq.erase(std::unique(uniq.begin(), uniq.end()), uniq.end());
        const uint32_t uniq_cnt = static_cast<uint32_t>(uniq.size());
        out.uniq = uniq_cnt;

        std::unordered_map<uint16_t, uint32_t> votes;
        votes.reserve(32);
        for (uint32_t sid : uniq) {
            auto [b, e] = range_for_stream(sid);
            uint16_t last_bi = 0xffff;
            for (auto p = b; p != e; ++p) {
                if (p->bank_idx != last_bi) {
                    votes[p->bank_idx]++;
                    last_bi = p->bank_idx;
                }
            }
        }
        if (votes.empty()) return out;

        int best_bi = -1;
        uint32_t best_hit = 0;
        int best_tier = -1;
        uint32_t best_diff = 0xffffffffu;

        for (auto [bi, hit] : votes) {
            const auto& br = banks[bi];
            if (br.prio == 2 && (br.flags & 1u) != 0) continue;
            const uint32_t db_cnt = br.stream_cnt;
            if (db_cnt == 0) continue;

            if (db_cnt <= 2) {
                if (hit != db_cnt || uniq_cnt > 4) continue;
            } else {
                uint32_t denom = std::min(uniq_cnt, db_cnt);
                if (hit < 3) continue;
                if (hit != db_cnt && hit * 100u < denom * 75u) continue;
            }

            int tier = 0;
            if (hit == db_cnt && hit == uniq_cnt) tier = 2;
            else if (hit == db_cnt) tier = 1;
            uint32_t diff = (uniq_cnt > db_cnt) ? (uniq_cnt - db_cnt) : (db_cnt - uniq_cnt);

            bool better = false;
            if (best_bi < 0) better = true;
            else if (tier != best_tier) better = (tier > best_tier);
            else if (hit != best_hit) better = (hit > best_hit);
            else if (diff != best_diff) better = (diff < best_diff);

            if (better) {
                best_bi = static_cast<int>(bi);
                best_hit = hit;
                best_tier = tier;
                best_diff = diff;
            }
        }

        out.bank_idx = best_bi;
        out.hit = best_hit;
        return out;
    }

    bool lookup_asset(int bank_idx, uint32_t sid, uint16_t ord, int& out_prio, std::string& out_asset) const {
        if (bank_idx < 0 || static_cast<size_t>(bank_idx) >= banks.size()) return false;
        const auto& br = banks[bank_idx];
        auto [b, e] = range_for_stream(sid);
        uint16_t matched_ord = 0xffff;
        bool found = false;
        for (auto p = b; p != e; ++p) {
            if (p->bank_idx != static_cast<uint16_t>(bank_idx)) continue;
            if (p->ord_hint == ord) {
                matched_ord = ord;
                found = true;
                break;
            }
            if (p->ord_hint == 0xffff) {
                matched_ord = 0xffff;
                found = true;
            }
        }
        if (!found) return false;
        char buf[96];
        if (br.prio == 2 && (br.flags & 1u)) {
            std::snprintf(buf, sizeof(buf), "audio_%llx_00000000_%08x",
                          static_cast<unsigned long long>(br.bank_val), sid);
        } else if (br.prio == 0 && matched_ord != 0xffff) {
            std::snprintf(buf, sizeof(buf), "audio_%llx_%08x_s%05u",
                          static_cast<unsigned long long>(br.bank_val), sid, static_cast<unsigned>(matched_ord));
        } else {
            std::snprintf(buf, sizeof(buf), "audio_%llx_%08x",
                          static_cast<unsigned long long>(br.bank_val), sid);
        }
        out_prio = br.prio;
        out_asset = buf;
        return true;
    }
};

// ---- 256-entry LRU Track Cache over Index ----
class TrackCache {
    Index& idx_;
    struct Entry {
        std::string key;
        std::shared_ptr<const Track> track;
    };
    std::list<Entry> lru_;
    std::unordered_map<std::string, std::list<Entry>::iterator> map_;
    static constexpr size_t kMaxEntries = 256;
public:
    explicit TrackCache(Index& idx) : idx_(idx) {}

    std::shared_ptr<const Track> find(int prio, const std::string& asset) {
        std::string k = std::to_string(prio) + asset;
        auto it = map_.find(k);
        if (it != map_.end()) {
            lru_.splice(lru_.begin(), lru_, it->second);
            return it->second->track;
        }
        auto resolved = idx_.resolve(prio, asset);
        std::shared_ptr<const Track> tr;
        if (!resolved.empty()) tr = idx_.find(prio, resolved);
        lru_.push_front({k, tr});
        map_[k] = lru_.begin();
        if (lru_.size() > kMaxEntries) {
            map_.erase(lru_.back().key);
            lru_.pop_back();
        }
        return tr;
    }
};

// ---- Live Radio Manager Reader (0x0e0ec6c0) + Native Track/Clock Reader (0x1f482b0 / 0x6ed1430 / 0x6ed9b20) ----
struct RadioCheck {
    bool active = false;
    bool is_tuned = false;
    float recv_level = 0.0f;
};

struct ActiveSong {
    bool active = false;
    bool is_tuned = false;
    uint16_t ctrl = 0xffff;
    uint32_t station_hash = 0;
    uint32_t track_id = 0;
    uint32_t pos_ms = 0;
    uint32_t dur_ms = 0;
    float gain = 0.0f;
};

struct StationProbeDiag {
    uint64_t tuned_sp = 0;
    uint8_t radio_on = 0;
    uint16_t ctrl = 0xffff;
    uint32_t st_hash = 0;
    uint32_t tcnt = 0;
    uint32_t tid = 0;
    uint32_t pos_ms = 0;
    uint32_t dur_ms = 0;
    bool in_vhi = false;
};

class RadioMonitor {
    uint64_t mgr_ = 0;
    uint32_t count_ = 0;
    uint64_t tuned_ = 0;
    uint64_t vehicle_ = 0;
    uint64_t veh_station_ = 0;
    uint16_t tuned_ctrl_ = 0xffff;
    uint16_t veh_ctrl_ = 0xffff;
    uint8_t radio_on_ = 0;
    uint64_t last_logged_passenger_sp_ = 0;
    uint64_t last_passenger_seen_ms_ = 0;
    std::array<uint64_t, 256> ctrl_to_station_{};
    std::vector<uint64_t> stations_;

    bool probe_station_song(const GameMem& mem, uint64_t sp, bool is_tuned, float gain,
                            uint64_t audio_engine, uint32_t ae_tick,
                            const uint64_t* ae_routes, bool have_routes,
                            TrackCache& track_cache, ActiveSong& out,
                            std::shared_ptr<const Track>& out_track,
                            StationProbeDiag* diag = nullptr) const {
        if (sp < 0x10000000ULL) return false;

        uint8_t shdr[0x18]{};
        if (!mem.read(sp + 0x08, shdr, sizeof(shdr))) return false;
        uint16_t ctrl = 0xffff;
        uint32_t tcnt = 0;
        uint64_t tarr = 0;
        std::memcpy(&ctrl, shdr + 0x00, 2);
        std::memcpy(&tcnt, shdr + 0x0c, 4);
        std::memcpy(&tarr, shdr + 0x10, 8);
        uint64_t asset = 0;
        uint32_t st_hash = 0;
        if (mem.get(sp + 0x368, asset) && asset >= 0x10000000ULL) {
            mem.get(asset + 8, st_hash);
        }
        if (diag) {
            diag->ctrl = ctrl;
            diag->st_hash = st_hash;
            diag->tcnt = tcnt;
        }
        if (tcnt == 0 || tcnt > 64 || tarr < 0x10000000ULL) return false;

        uint64_t tptrs[64]{};
        if (!mem.read(tarr, tptrs, static_cast<size_t>(tcnt) * 8)) return false;

        uint8_t tb[0x360]{};
        for (int k = static_cast<int>(tcnt) - 1; k >= 0; --k) {
            uint64_t tr = tptrs[k];
            if (tr < 0x10000000ULL) continue;
            if (!mem.read(tr, tb, sizeof(tb))) continue;
            uint32_t flags = 0, state = 0;
            std::memcpy(&flags, tb + 0x90, 4);
            if ((flags & 0x1fu) != 1u) continue;
            std::memcpy(&state, tb + 0x54, 4);
            uint8_t b62 = tb[0x62];
            bool ok = (state == 5u) || (state >= 2u && state <= 5u && b62 != 0);
            if (!ok && state == 4u && have_routes) {
                uint16_t rslot = 0xffff;
                std::memcpy(&rslot, tb + 0x50, 2);
                if (rslot <= 0x2ffu) {
                    uint32_t r0 = static_cast<uint32_t>(ae_routes[rslot] & 0xffffffffu);
                    uint32_t r1 = static_cast<uint32_t>((ae_routes[rslot] >> 32) & 0xffffffffu);
                    if (((~r1) & 0x7fffu) != 0u && ae_tick >= r0) ok = true;
                }
            }
            if (!ok) continue;

            uint64_t meta = 0;
            std::memcpy(&meta, tb + 0x2f8, 8);
            if (meta < 0x10000000ULL) return false;
            uint32_t tid = 0;
            if (!mem.get(meta + 8, tid) || tid == 0) return false;
            if (diag) diag->tid = tid;

            double start_clk = 0.0, off_sec = 0.0, dur_sec = 0.0;
            std::memcpy(&start_clk, tb + 0x80, 8);
            std::memcpy(&off_sec,   tb + 0x88, 8);
            std::memcpy(&dur_sec,   tb + 0x350, 8);
            double t_sec = -1.0;
            if (std::isfinite(start_clk) && start_clk >= 0.0 && ctrl <= 0xccu) {
                uint8_t clk_ok = 0;
                uint64_t cbase = audio_engine + static_cast<uint64_t>(ctrl) * 0x468ULL;
                if (mem.get(cbase + 0x4a08ULL, clk_ok) && clk_ok == 1) {
                    double cur_clk = 0.0;
                    if (mem.get(cbase + 0x45a8ULL, cur_clk) && std::isfinite(cur_clk)) {
                        t_sec = std::max(0.0, (cur_clk - start_clk) + off_sec);
                    }
                }
            }
            if (t_sec < 0.0 && std::isfinite(off_sec) && off_sec >= 0.0) {
                t_sec = off_sec;
            }
            uint32_t pos_ms = (t_sec >= 0.0 && std::isfinite(t_sec) && t_sec < 86400.0)
                                  ? static_cast<uint32_t>(t_sec * 1000.0) : 0u;
            uint32_t dur_ms = (std::isfinite(dur_sec) && dur_sec > 0.0 && dur_sec < 86400.0)
                                  ? static_cast<uint32_t>(dur_sec * 1000.0) : 0u;
            if (diag) {
                diag->pos_ms = pos_ms;
                diag->dur_ms = dur_ms;
            }

            char tid_hex[16];
            std::snprintf(tid_hex, sizeof(tid_hex), "%08x", tid);
            auto tr_ptr = track_cache.find(3, tid_hex);
            if (!tr_ptr || tr_ptr->cues.empty()) return false;
            if (diag) diag->in_vhi = true;
            if (t_sec < 0.0 || !std::isfinite(t_sec) || t_sec >= 86400.0) return false;

            out.active = true;
            out.is_tuned = is_tuned;
            out.ctrl = ctrl;
            out.station_hash = st_hash;
            out.track_id = tid;
            out.pos_ms = pos_ms;
            out.dur_ms = dur_ms;
            out.gain = gain;
            out_track = std::move(tr_ptr);
            return true;
        }
        return false;
    }

public:
    void begin_tick(const GameMem& mem) {
        uint64_t m = 0;
        uint32_t cnt = 0;
        if (!mem.get(kAddrRadioMgrPtr, m) || m < 0x10000000ULL ||
            !mem.get(m + 0x840, cnt) || cnt == 0 || cnt > 256) {
            mgr_ = 0;
            count_ = 0;
            tuned_ = 0;
            vehicle_ = 0;
            veh_station_ = 0;
            tuned_ctrl_ = 0xffff;
            veh_ctrl_ = 0xffff;
            radio_on_ = 0;
            stations_.clear();
            return;
        }
        mem.get(m + 0xf68, tuned_);
        mem.get(m + 0xf98, vehicle_);
        mem.get(m + 0x1008, radio_on_);
        tuned_ctrl_ = 0xffff;
        if (tuned_ >= 0x10000000ULL) {
            mem.get(tuned_ + 8, tuned_ctrl_);
        }
        // Clear passenger-seat station whenever player is driving/tuned, on foot, or car radio is off
        if (tuned_ >= 0x10000000ULL || vehicle_ < 0x10000000ULL || radio_on_ == 0) {
            veh_station_ = 0;
            veh_ctrl_ = 0xffff;
            last_logged_passenger_sp_ = 0;
            last_passenger_seen_ms_ = 0;
        }
        if (m != mgr_ || cnt != count_) {
            mgr_ = m;
            count_ = cnt;
            ctrl_to_station_.fill(0);
            stations_.clear();
            uint64_t ptrs[256]{};
            if (mem.read(m + 0x40, ptrs, cnt * 8)) {
                stations_.reserve(cnt);
                for (uint32_t i = 0; i < cnt; ++i) {
                    if (ptrs[i] < 0x10000000ULL) continue;
                    stations_.push_back(ptrs[i]);
                    uint16_t cid = 0xffff;
                    if (mem.get(ptrs[i] + 8, cid) && cid < ctrl_to_station_.size()) {
                        ctrl_to_station_[cid] = ptrs[i];
                    }
                }
            }
        }
    }

    uint64_t tuned_station() const { return tuned_; }
    uint8_t radio_on() const { return radio_on_; }
    bool needs_passenger_resolve() const {
        return mgr_ != 0 && tuned_ < 0x10000000ULL && vehicle_ >= 0x10000000ULL && radio_on_ != 0;
    }
    void resolve_passenger_station(const GameMem& mem, const float lane_out[8], uint64_t now) {
        if (!needs_passenger_resolve()) return;
        // Live-verified on PS5 (01.002.001 + 01.003.001):
        // RadioMgr + 0x980 holds 8 active streaming slots: { RadioStation* sp; int32_t lane; uint32_t pad; }[8].
        // When sitting in the passenger seat (tuned_==0, vehicle_!=0, radio_on_==1), silent pre-cached lanes have
        // mixer gain 0.0 while the car's live audible radio lane has gain ~0.25-0.45+.
        uint8_t raw[8 * 16]{};
        if (!mem.read(mgr_ + 0x980, raw, sizeof(raw))) return;
        uint64_t best_sp = 0;
        float best_gain = 0.015f; // low threshold so phone-call / dialogue ducking never drops passenger lyrics
        int best_lane = -1;
        bool prev_still_in_slots = false;
        for (int i = 0; i < 8; ++i) {
            uint64_t sp = 0;
            int32_t lane = -1;
            std::memcpy(&sp, raw + i * 16, 8);
            std::memcpy(&lane, raw + i * 16 + 8, 4);
            if (sp < 0x10000000ULL || lane < 0 || lane >= 8) continue;
            if (sp == veh_station_) prev_still_in_slots = true;
            float g = lane_out[lane];
            if (g >= best_gain) {
                best_gain = g;
                best_sp = sp;
                best_lane = lane;
            }
        }
        if (best_sp >= 0x10000000ULL) {
            uint16_t ctrl = 0xffff;
            if (mem.get(best_sp + 8, ctrl) && ctrl < 256u) {
                veh_station_ = best_sp;
                veh_ctrl_ = ctrl;
                last_passenger_seen_ms_ = now;
                if (best_sp != last_logged_passenger_sp_) {
                    last_logged_passenger_sp_ = best_sp;
                    uint64_t asset = 0;
                    uint32_t st_hash = 0;
                    if (mem.get(best_sp + 0x368, asset) && asset >= 0x10000000ULL) {
                        mem.get(asset + 8, st_hash);
                    }
                    logf("RADIO PASSENGER lane=%d gain=%.3f st=0x%08x ctrl=%u",
                         best_lane, best_gain, st_hash, static_cast<unsigned>(ctrl));
                }
            }
        } else if (veh_station_ >= 0x10000000ULL) {
            // Keep locked onto current passenger radio station while its slot stays active in RadioMgr+0x980
            // (even when phone calls / story dialogue temporarily duck mixer gain near 0).
            // Leaving the car or turning radio off clears veh_station_ immediately in begin_tick().
            if (!prev_still_in_slots) {
                veh_station_ = 0;
                veh_ctrl_ = 0xffff;
                last_logged_passenger_sp_ = 0;
            }
        }
    }
    uint64_t station_for_ctrl(uint16_t ctrl) const {
        return (ctrl < ctrl_to_station_.size()) ? ctrl_to_station_[ctrl] : 0ULL;
    }

    RadioCheck check(const GameMem& /*mem*/, uint16_t ctrl, float mixer_radio_gain,
                     float min_world_gain = kMinGainWorldRadio) const {
        RadioCheck r{};
        if (!mgr_ || ctrl == 0xffff) return r;
        if ((tuned_ >= 0x10000000ULL && radio_on_ != 0 && ctrl == tuned_ctrl_) ||
            (vehicle_ >= 0x10000000ULL && veh_station_ >= 0x10000000ULL && ctrl == veh_ctrl_) ||
            (vehicle_ >= 0x10000000ULL && tuned_ >= 0x10000000ULL && ctrl == tuned_ctrl_)) {
            r.active = true;
            r.is_tuned = true;
            r.recv_level = 1.0f;
            return r;
        }
        if (mixer_radio_gain >= min_world_gain) {
            r.active = true;
            r.is_tuned = false;
            r.recv_level = mixer_radio_gain;
        }
        return r;
    }

    ActiveSong detect_active_song(const GameMem& mem, uint64_t audio_engine,
                                  const uint64_t* ae_routes, bool have_routes,
                                  TrackCache& track_cache,
                                  std::shared_ptr<const Track>& out_track,
                                  StationProbeDiag* out_diag = nullptr) const {
        ActiveSong best{};
        out_track.reset();
        if (out_diag) {
            *out_diag = StationProbeDiag{};
            out_diag->tuned_sp = tuned_;
            out_diag->radio_on = radio_on_;
        }
        if (!mgr_ || stations_.empty() || audio_engine < 0x10000000ULL) return best;

        uint32_t ae_tick = 0;
        mem.get(audio_engine + 0x1548, ae_tick);

        // Player's active radio: car driver OR in-game headphones ([radio_mgr+0xf68] & [radio_mgr+0x1008]==1),
        // OR passenger seat when AI partner drives ([radio_mgr+0xf98] vehicle + [vehicle+0x1c0] station, gated by live WavePool audio).
        uint64_t active_sp = 0;
        if (tuned_ >= 0x10000000ULL && radio_on_ != 0) {
            active_sp = tuned_;
        } else if (vehicle_ >= 0x10000000ULL && veh_station_ >= 0x10000000ULL) {
            active_sp = veh_station_;
        } else if (vehicle_ >= 0x10000000ULL && tuned_ >= 0x10000000ULL) {
            active_sp = tuned_;
        }
        if (active_sp >= 0x10000000ULL) {
            ActiveSong cand{};
            std::shared_ptr<const Track> tr;
            if (probe_station_song(mem, active_sp, true, 1.0f, audio_engine, ae_tick,
                                   ae_routes, have_routes, track_cache, cand, tr, out_diag)) {
                out_track = std::move(tr);
                return cand;
            }
        }
        return best;
    }
};

// ---- Live PS5 Audio Engine Mixer Graph Snapshot (0x0ebbb860 + EDGE_TABLE 0x0e10a530) ----
struct BusInfo {
    bool valid = false;
    uint32_t hash = 0;
    bool blocked = false;
    bool phase_closed = false;
    bool idle = false;
};

struct VoiceMixInfo {
    bool in_mixer = false;
    bool has_fe = false;
    bool has_speech = false;
    bool has_pos = false;
    bool has_spchdsp = false;
    bool pos_blocked_or_closed = false;
    float gain_fe = 0.0f;
    float gain_speech = 0.0f;
    float gain_pos = 0.0f;
    float gain_spchdsp = 0.0f;
    float gain_radio = 0.0f;
    uint32_t top_other_bus = 0;
    float top_other_gain = 0.0f;
    const char* primary_bus = "none";
};

class MixerSnapshot {
    uint64_t ae_ = 0;
    uint32_t bus_cnt_ = 0;
    uint64_t outputs_ = 0;
    uint64_t inputs_ = 0;
    uint8_t n_in_ = 0;
    bool valid_ = false;

    std::array<BusInfo, 256> buses_{};
    struct InputRef {
        uint8_t inp_idx = 0;
        uint8_t lane = 0;
        uint16_t out_buf = 0xffff;
    };
    struct NodeInputs {
        uint8_t count = 0;
        InputRef refs[4]{};
    };
    std::vector<NodeInputs> node_to_in_;

    float spchdsp_to_fe_[8]{};
    float spchdsp_to_pos_[8]{};
    bool spchdsp_pos_closed_[8]{};
    float scannerpos_to_sfx_ = 0.0f;
    bool scannerpos_has_sfx_route_ = false;
    float radio_lane_out_[8]{};

    static float read_max_gain(const uint8_t* send_bytes, uint32_t ch) {
        uint32_t n = std::min(ch, 16u);
        float mg = 0.0f;
        for (uint32_t c = 0; c < n; ++c) {
            float g = 0.0f, p = 0.0f;
            std::memcpy(&g, send_bytes + c * 4, 4);
            std::memcpy(&p, send_bytes + 64 + c * 4, 4);
            if (std::isfinite(g) && std::fabs(g) > mg) mg = std::fabs(g);
            if (std::isfinite(p) && std::fabs(p) > mg) mg = std::fabs(p);
        }
        return mg;
    }

    const BusInfo& get_bus(const GameMem& mem, uint32_t bi) {
        static const BusInfo kEmpty{};
        if (bi >= bus_cnt_ || bi >= buses_.size()) return kEmpty;
        auto& b = buses_[bi];
        if (b.valid) return b;
        uint8_t info[0x50]{};
        if (!mem.read(outputs_ + static_cast<uint64_t>(bi) * 0x820 + 0x7d0, info, sizeof(info)))
            return kEmpty;
        int32_t blk = 0;
        std::memcpy(&blk, info + 20, 4);
        std::memcpy(&b.hash, info + 64, 4);
        b.blocked = (blk < 0);
        b.phase_closed = (info[50] != 0);
        b.idle = (info[58] != 0);
        b.valid = true;
        return b;
    }

    struct RawSend {
        uint32_t dst_bus;
        float gain;
    };

    bool read_input_sends(const GameMem& mem, uint8_t inp_i, std::vector<RawSend>& out) const {
        out.clear();
        uint64_t inp = inputs_ + static_cast<uint64_t>(inp_i) * 0x600;
        uint32_t state = 0;
        if (!mem.get(inp + 0x5b0, state) || state == 0 || state == 3 || state == 4) return false;
        uint32_t routes = 0;
        uint64_t table = 0;
        if (!mem.get(inp + 0x234, routes) || routes == 0 || routes > 32 ||
            !mem.get(inp + 0x240, table) || table < 0x10000000ULL) return true;
        for (uint32_t r = 0; r < routes; ++r) {
            uint8_t sb[132]{};
            if (!mem.read(table + static_cast<uint64_t>(r) * 144, sb, sizeof(sb))) break;
            uint16_t edge_id = 0;
            std::memcpy(&edge_id, sb + 128, 2);
            edge_id &= 0x7fffu;
            if (edge_id >= 4096) continue;
            uint32_t w = 0;
            if (!mem.get(kAddrEdgeTable + static_cast<uint64_t>(edge_id) * 32 + 24, w)) continue;
            if ((w & 0xffffu) != inp_i) continue;
            uint32_t dst_bus = (w >> 16) & 0xffu;
            uint32_t ch = 1u + ((w >> 24) & 0x3fu);
            if (dst_bus >= bus_cnt_) continue;
            out.push_back({dst_bus, read_max_gain(sb, ch)});
        }
        return true;
    }

public:
    bool build(const GameMem& mem, uint64_t pool_base, uint32_t pool_cnt, uint32_t pool_stride,
               const uint8_t* mask, const uint8_t* kinds) {
        valid_ = false;
        if (!mem.get(kAddrAudioEngine, ae_) || ae_ < 0x10000000ULL) return false;
        if (!mem.get(ae_ + 0x14, bus_cnt_) || bus_cnt_ == 0 || bus_cnt_ > 256 ||
            !mem.get(ae_ + 0x18, outputs_) || outputs_ < 0x10000000ULL ||
            !mem.get(ae_ + 0x28, inputs_) || inputs_ < 0x10000000ULL ||
            !mem.get(ae_ + 0x1540, n_in_) || n_in_ == 0) {
            return false;
        }

        for (uint32_t i = 0; i < bus_cnt_; ++i) buses_[i].valid = false;
        node_to_in_.assign(pool_cnt, NodeInputs{});
        std::fill(std::begin(spchdsp_to_fe_), std::end(spchdsp_to_fe_), 0.0f);
        std::fill(std::begin(spchdsp_to_pos_), std::end(spchdsp_to_pos_), 0.0f);
        std::fill(std::begin(spchdsp_pos_closed_), std::end(spchdsp_pos_closed_), false);
        std::fill(std::begin(radio_lane_out_), std::end(radio_lane_out_), 0.0f);
        scannerpos_to_sfx_ = 0.0f;
        scannerpos_has_sfx_route_ = false;

        for (uint32_t i = 0; i < n_in_; ++i) {
            uint8_t tail[16]{};
            if (!mem.read(inputs_ + static_cast<uint64_t>(i) * 0x600 + 0x5f0, tail, 16)) continue;
            uint32_t out_buf = 0;
            uint16_t nidx = 0, lane = 0;
            std::memcpy(&out_buf, tail + 4, 4);
            std::memcpy(&nidx, tail + 8, 2);
            std::memcpy(&lane, tail + 10, 2);
            uint8_t flg = tail[12];
            if (nidx < pool_cnt && out_buf < 65535u && lane < 4 && (flg & 1u) == 0) {
                auto& ni = node_to_in_[nidx];
                if (ni.count < 4) {
                    ni.refs[ni.count++] = {static_cast<uint8_t>(i), static_cast<uint8_t>(lane), static_cast<uint16_t>(out_buf)};
                }
            }
        }

        std::vector<RawSend> sends;
        sends.reserve(8);
        for (uint32_t j = 0; j < pool_cnt; ++j) {
            if (!(mask[j >> 3] & (1u << (j & 7u))) || kinds[j] != 3) continue;
            if (node_to_in_[j].count == 0) continue;
            uint8_t rhead[0x50]{};
            if (!mem.read(pool_base + static_cast<uint64_t>(j) * pool_stride, rhead, sizeof(rhead))) continue;
            uint64_t vt = 0;
            std::memcpy(&vt, rhead, 8);
            if (vt != kAddrRecvVtable) continue;
            uint16_t rout_bufs[4]{};
            std::memcpy(rout_bufs, rhead + 8, 8);
            uint16_t src_bus = 0xffff;
            std::memcpy(&src_bus, rhead + 0x4a, 2);
            if (src_bus >= bus_cnt_) continue;
            const auto& sb = get_bus(mem, src_bus);
            if (!sb.valid) continue;

            int dsp_lane = spch_dsp_lane(sb.hash);
            int rad_lane = radio_ms_lane(sb.hash);
            bool from_pos = is_scanner_pos(sb.hash);
            if (dsp_lane < 0 && rad_lane < 0 && !from_pos) continue;

            for (uint8_t k = 0; k < node_to_in_[j].count; ++k) {
                const auto& ref = node_to_in_[j].refs[k];
                if (rout_bufs[ref.lane] != ref.out_buf) continue;
                if (!read_input_sends(mem, ref.inp_idx, sends)) continue;
                for (const auto& s : sends) {
                    const auto& db = get_bus(mem, s.dst_bus);
                    if (!db.valid || db.blocked) continue;
                    if (dsp_lane >= 0) {
                        if (is_scanner_fe(db.hash) || is_bed_bus(db.hash)) {
                            spchdsp_to_fe_[dsp_lane] = std::max(spchdsp_to_fe_[dsp_lane], s.gain);
                        } else if (is_scanner_pos(db.hash)) {
                            if (db.phase_closed)
                                spchdsp_pos_closed_[dsp_lane] = true;
                            else
                                spchdsp_to_pos_[dsp_lane] = std::max(spchdsp_to_pos_[dsp_lane], s.gain);
                        }
                    } else if (from_pos) {
                        if (is_sfx_mix(db.hash)) {
                            scannerpos_has_sfx_route_ = true;
                            if (!sb.phase_closed && !sb.blocked)
                                scannerpos_to_sfx_ = std::max(scannerpos_to_sfx_, s.gain);
                        }
                    } else if (rad_lane >= 0) {
                        if (!sb.phase_closed && !sb.blocked && !db.phase_closed) {
                            radio_lane_out_[rad_lane] = std::max(radio_lane_out_[rad_lane], s.gain);
                        }
                    }
                }
            }
        }

        valid_ = true;
        return true;
    }

    VoiceMixInfo query_voice(const GameMem& mem, uint32_t node_idx, const uint16_t node_out_bufs[4]) {
        VoiceMixInfo out{};
        if (!valid_ || node_idx >= node_to_in_.size()) return out;
        const auto& ni = node_to_in_[node_idx];
        if (ni.count == 0) return out;

        std::vector<RawSend> sends;
        sends.reserve(8);
        for (uint8_t k = 0; k < ni.count; ++k) {
            const auto& ref = ni.refs[k];
            if (node_out_bufs[ref.lane] != ref.out_buf) continue;
            if (!read_input_sends(mem, ref.inp_idx, sends)) continue;
            out.in_mixer = true;
            for (const auto& s : sends) {
                const auto& db = get_bus(mem, s.dst_bus);
                if (!db.valid) continue;

                if (is_scanner_fe(db.hash) || is_bed_bus(db.hash)) {
                    if (!db.blocked) {
                        out.has_fe = true;
                        out.gain_fe = std::max(out.gain_fe, s.gain);
                    }
                } else if (is_speech_bus(db.hash) || is_bandpass(db.hash)) {
                    if (!db.blocked) {
                        out.has_speech = true;
                        out.gain_speech = std::max(out.gain_speech, s.gain);
                    }
                } else if (is_scanner_pos(db.hash)) {
                    out.has_pos = true;
                    if (db.blocked || db.phase_closed) {
                        out.pos_blocked_or_closed = true;
                    } else {
                        float mult = scannerpos_has_sfx_route_ ? scannerpos_to_sfx_ : 1.0f;
                        out.gain_pos = std::max(out.gain_pos, s.gain * mult);
                    }
                } else {
                    int dl = spch_dsp_lane(db.hash);
                    if (dl >= 0 && !db.blocked) {
                        out.has_spchdsp = true;
                        out.gain_spchdsp = std::max(out.gain_spchdsp, s.gain);
                        if (spchdsp_to_fe_[dl] > 0.0f) {
                            out.has_fe = true;
                            out.gain_fe = std::max(out.gain_fe, s.gain * spchdsp_to_fe_[dl]);
                        }
                        if (spchdsp_pos_closed_[dl]) {
                            out.has_pos = true;
                            out.pos_blocked_or_closed = true;
                        }
                        if (spchdsp_to_pos_[dl] > 0.0f) {
                            out.has_pos = true;
                            float mult = scannerpos_has_sfx_route_ ? scannerpos_to_sfx_ : 1.0f;
                            out.gain_pos = std::max(out.gain_pos, s.gain * spchdsp_to_pos_[dl] * mult);
                        }
                    } else {
                        int rl = radio_dj_lane(db.hash);
                        if (rl >= 0 && !db.blocked) {
                            out.gain_radio = std::max(out.gain_radio, radio_lane_out_[rl]);
                        } else if (is_radio_bus(db.hash) && !db.blocked && !db.phase_closed) {
                            out.gain_radio = std::max(out.gain_radio, s.gain);
                        } else if (!db.blocked && s.gain > out.top_other_gain) {
                            out.top_other_gain = s.gain;
                            out.top_other_bus = db.hash;
                        }
                    }
                }
            }
        }

        if (out.has_fe && out.gain_fe >= kMinGainScannerFE) out.primary_bus = "ScannerFE";
        else if (out.has_speech && out.gain_speech > 0.0f) out.primary_bus = "Speech";
        else if (out.has_pos) out.primary_bus = "ScannerPos";
        else if (out.has_spchdsp) out.primary_bus = "SpchDsp";
        else if (out.gain_radio > 0.0f) out.primary_bus = "Radio";
        return out;
    }

    const float* radio_lane_gains() const { return radio_lane_out_; }
};

// ---- Native 4K HDR GFx Tactical Police Radio Card Bridge (CAVE_B04 + CAVE_A13 + OnAcquire chain) ----
using vicehud_html::html_escape;
using vicehud_html::is_scaleform_safe_text;
using vicehud_html::truncate_utf8;

bool is_stage_direction_cue(const Cue& c) {
    if (c.text.empty() && c.original.empty()) return true;
    if (c.text.find("纯音乐") != std::string::npos) return true;
    if (c.text.size() >= 2 && c.text.front() == '[' && c.text.back() == ']') return true;
    return false;
}

// ---- Localized In-Game Station Name Lookup (via GTA VI text_store Swiss tables, cached per hash) ----
class StationNameCache {
    std::unordered_map<uint32_t, std::string> cache_;

    static std::string probe_text_store(const GameMem& mem, uint32_t hash) {
        if (hash == 0) return {};
        uint32_t count = 0, stride = 0;
        uint64_t pool = 0, bitmap = 0;
        if (!mem.get(kAddrTextStoreCnt, count) || !mem.get(kAddrTextStoreStrd, stride) ||
            !mem.get(kAddrTextStorePool, pool) || !mem.get(kAddrTextStoreBmp, bitmap))
            return {};
        if (!count || count > 65536u || !stride || stride >= 0x1000u ||
            pool < 0x10000000ULL || bitmap < 0x10000000ULL)
            return {};

        std::vector<uint8_t> bits((count + 7u) / 8u, 0);
        if (!mem.read(bitmap, bits.data(), bits.size())) return {};

        const uint8_t h7 = static_cast<uint8_t>(hash & 0x7Fu);
        uint8_t grp[0x110]{};
        for (uint32_t idx = 0; idx < count; ++idx) {
            if (!((bits[idx >> 3] >> (idx & 7u)) & 1u)) continue;
            uint64_t store = 0, table = 0, groups = 0;
            uint32_t gcnt = 0;
            if (!mem.get(pool + static_cast<uint64_t>(idx) * stride, store) || store < 0x10000000ULL) continue;
            if (!mem.get(store, table) || table < 0x10000000ULL) continue;
            if (!mem.get(table, gcnt) || !gcnt || gcnt > 0x10000u || (gcnt & (gcnt - 1u)) != 0) continue;
            if (!mem.get(table + 8, groups) || groups < 0x10000000ULL) continue;

            uint32_t g = (hash >> 7) & (gcnt - 1u);
            for (uint32_t probes = 0; probes < gcnt; ++probes, g = (g + 1u) & (gcnt - 1u)) {
                if (!mem.read(groups + static_cast<uint64_t>(g) * 0x110ULL, grp, sizeof(grp))) break;
                bool empty = false, hit = false;
                for (int i = 0; i < 16; ++i) {
                    if (grp[i] & 0x80u) empty = true;
                    uint32_t key = 0;
                    std::memcpy(&key, grp + 0x10 + i * 16, 4);
                    if (grp[i] != h7 || key != hash) continue;
                    hit = true;
                    uint64_t obj = 0;
                    std::memcpy(&obj, grp + 0x10 + i * 16 + 8, 8);
                    if (obj < 0x10000000ULL) continue;
                    uint64_t vt = 0, str_ptr = 0;
                    if (!mem.get(obj, vt) || vt != kAddrTextObjVtable) continue;
                    if (!mem.get(obj + 8, str_ptr) || str_ptr < 0x10000000ULL) continue;
                    char buf[128]{};
                    if (!mem.read(str_ptr, buf, sizeof(buf) - 1)) continue;
                    std::string s(buf);
                    size_t nl = s.find("~n~");
                    if (nl != std::string::npos) s.resize(nl);
                    // Strip RAGE GXT2 inline markup tags such as ~fo|FontName=$font7~ ... ~fo~
                    std::string clean;
                    clean.reserve(s.size());
                    for (size_t k = 0; k < s.size();) {
                        if (s[k] == '~') {
                            size_t end = s.find('~', k + 1);
                            if (end != std::string::npos) {
                                k = end + 1;
                                continue;
                            }
                        }
                        clean.push_back(s[k++]);
                    }
                    while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\r' || clean.back() == '\n')) clean.pop_back();
                    size_t lead = 0;
                    while (lead < clean.size() && clean[lead] == ' ') ++lead;
                    if (lead > 0) clean.erase(0, lead);
                    if (!clean.empty() && vicehud_html::is_valid_native_bmp_text(clean)) return clean;
                }
                if (hit || empty) break;
            }
        }
        return {};
    }

public:
    std::string resolve(const GameMem& mem, uint32_t station_hash) {
        if (station_hash == 0) return {};
        auto it = cache_.find(station_hash);
        if (it != cache_.end()) return it->second;
        std::string name = probe_text_store(mem, station_hash);
        cache_[station_hash] = name;
        if (!name.empty()) {
            logf("STATION 0x%08x -> %s", station_hash, name.c_str());
        }
        return name;
    }
};

enum class PoliceRoleKind : uint8_t {
    Police = 0,
    Dispatch,
    Air,
    Military,
    Pa,
    Tower,
    Radio,
    Custom,
};

inline const std::string& resolve_police_role_tag(PoliceRoleKind kind, const std::string& custom_tag,
                                                  const vicehud_lang::ViceLang& lang) {
    switch (kind) {
        case PoliceRoleKind::Military: return lang.tag_military;
        case PoliceRoleKind::Air:      return lang.tag_air;
        case PoliceRoleKind::Dispatch: return lang.tag_dispatch;
        case PoliceRoleKind::Pa:       return lang.tag_pa;
        case PoliceRoleKind::Tower:    return lang.tag_tower;
        case PoliceRoleKind::Radio:    return lang.tag_radio;
        case PoliceRoleKind::Custom:   return custom_tag;
        case PoliceRoleKind::Police:
        default:                       return lang.tag_police;
    }
}

struct PoliceCardEntry {
    uint64_t uid = 0;
    PoliceRoleKind role_kind = PoliceRoleKind::Police;
    std::string custom_tag;
    std::string text;
    std::string en;
    std::string tag_hex;
    uint32_t bar_rgb = 0x38BDF8u;
    int urgency = 1; // 1 = normal/cyan, 2 = amber support, 3 = red roadblock/officer down/military
    uint64_t expire_ms = 0;
};

struct LyricCueInput {
    bool active = false;
    size_t cue_idx = static_cast<size_t>(-1);
    std::string zh;
    std::string en;
};

class PoliceCardBridge {
    static constexpr uint32_t kLyricScrollMs  = 280u;
    static constexpr uint32_t kSongFadeOutMs  = 500u;
    static constexpr uint32_t kBannerFadeInMs = 380u;
    static constexpr float kClipX = 2480.0f;
    static constexpr float kClipY = 824.0f;
    static constexpr float kClipW = 1284.0f;
    static constexpr float kClipH = 620.0f;
    static constexpr float kLyrW  = 1280.0f;
    static constexpr float kCurAnchorY = 112.0f;
    static constexpr float kBannerX = 2480.0f;
    static constexpr float kBannerY = 736.0f;

    struct LyricPoolSlot {
        int slot_idx = 0; // VH_LYRIC_SLOT_MIN..VH_LYRIC_SLOT_MAX (3..7)
        uint32_t track_id = 0;
        size_t cue_idx = static_cast<size_t>(-1);
        int role = -1; // -1=free, 0=exiting, 1=prev, 2=cur, 3=nxt
        uint32_t html_seq = 0;
        uint32_t anim_seq = 0;
        float est_h = 68.0f;
        float primary_only_h = 34.0f;
        bool measured_done = false;
        float target_y = 0.0f;
        float target_a = 0.0f;
        uint64_t free_after_ms = 0;
        std::string last_html;
    };

    static constexpr int kTacticalSlot = 9; // Tactical status pill (bg_rect=6, bar_rect=7)
    static constexpr int kNpcHeadSlots[2] = {10, 11}; // v0.11.0-m2 Dual-NPC Overhead Subtitles (0 B added to card_stub.c)
    static constexpr uint32_t kPoliceSlideMs = 260u;
    static constexpr uint32_t kPoliceFadeMs  = 400u;

    GameMem& mem_;
    const ViceConfig& cfg_;
    uint64_t hud_obj_ = 0;
    uint64_t orig_acq_ = 0;
    uint32_t rev_ = 0;
    uint32_t last_ticks_ = 0;
    uint64_t last_tick_ok_ms_ = 0;
    bool cur_master_vis_ = false;
    bool dirty_ = false;
    bool codehook_ = false;   // installed via Acquire-prologue code hook (OnAcquire slot untouched)

    VhMailbox shadow_mb_{};
    VhMailbox last_flushed_mb_{};
    bool have_last_flushed_ = false;
    std::deque<PoliceCardEntry> entries_;
    uint64_t next_police_uid_ = 1;
    uint64_t police_slot_uid_[3] = {0, 0, 0};
    uint64_t police_fade_until_[3] = {0, 0, 0};
    std::string police_last_html_[3];
    float police_h_[3] = {44.0f, 44.0f, 44.0f};

    // v0.7.0 Tactical Status Pill state (slot 9)
    PoliceTacticalKind tactical_kind_ = PoliceTacticalKind::None;
    uint32_t tactical_bar_rgb_ = 0xE2E8F0u;
    std::string tactical_html_;
    bool tactical_visible_ = false;
    bool tactical_breathing_ = false;
    bool tactical_breath_high_ = true;
    uint64_t tactical_breath_next_ms_ = 0;
    uint64_t tactical_expire_ms_ = 0;
    uint64_t tactical_fade_until_ms_ = 0;

    std::array<LyricPoolSlot, 5> pool_{};
    uint32_t active_track_id_ = 0;
    size_t last_prev_idx_ = static_cast<size_t>(-1);
    size_t last_cur_idx_  = static_cast<size_t>(-1);
    size_t last_nxt_idx_  = static_cast<size_t>(-1);
    uint64_t last_vocal_ms_ = 0;

    // Song / Artist / Station banner state (slot VH_BANNER_SLOT = 8)
    std::string banner_title_;
    std::string banner_artist_;
    std::string banner_station_;
    bool banner_visible_ = false;
    bool banner_interlude_mode_ = false;
    uint64_t banner_hide_at_ms_ = 0;

    // In-game native GFx settings menu state (17 text slots + 16 rect slots, zero slot collision)
    bool menu_mode_ = false;
    std::array<std::string, VH_MAX_TEXTS> menu_last_html_{};
    std::string install_warning_;
    vicehud_bar::MenuLineHeightCalibrator menu_cal_{};
    vicehud_bar::MenuAvoidanceState menu_avoid_state_{};
    vicehud_bar::MenuAnimTracker menu_anim_tracker_{};

    // Menu-only police tactical pill preview: cycles through the 6 real tactical events
    bool last_menu_show_pol_prev_ = false;
    int pill_sample_idx_ = 0;
    uint64_t pill_sample_next_ms_ = 0;

    // Real lines captured during the session (police radio / dialogue bar) for live menu previews
    struct RealLine {
        std::string zh;
        std::string en;
        vicehud_bar::CachedDialogueHeight cached_h{};
    };
    std::vector<RealLine> recent_police_;
    std::vector<RealLine> recent_npc_;
    int menu_line_police_ = -1;
    int menu_line_npc_ = -1;
    int menu_line_npc2_ = -1;
    uint32_t rng_state_ = 0x12345678u;

    static constexpr int kFallbackCount = 4;
    static constexpr const char* kFbPoliceHans[kFallbackCount] = {
        "2-L-4 收到，前方路口已封锁，注意来车。",
        "所有单位注意，目标车辆正沿主路向东行驶。",
        "空中单位报告，目标停在海滩停车场。",
        "请求增援，现场警力不足以控制局面。"
    };
    static constexpr const char* kFbPoliceHant[kFallbackCount] = {
        "2-L-4 收到，前方路口已封鎖，注意來車。",
        "所有單位注意，目標車輛正沿主路向東行駛。",
        "空中單位報告，目標停在海灘停車場。",
        "請求增援，現場警力不足以控制局面。"
    };
    static constexpr const char* kFbPoliceEn[kFallbackCount] = {
        "2-L-4 copy, intersection blocked, watch for traffic.",
        "All units, the vehicle is heading east on the main road.",
        "Air unit reports the vehicle stopped at the beach lot.",
        "Requesting backup, we can't hold the scene."
    };
    static constexpr const char* kFbNpcHans[kFallbackCount] = {
        "这条路今天怎么这么堵，我都迟到半小时了。",
        "听说海滩那边出事了，警车一辆接一辆。",
        "你看见刚才那辆车了吗？开得跟飞一样。",
        "别急，等我拍张照发朋友圈。"
    };
    static constexpr const char* kFbNpcHant[kFallbackCount] = {
        "這條路今天怎麼這麼堵，我都遲到半小時了。",
        "聽說海灘那邊出事了，警車一輛接一輛。",
        "你看見剛才那輛車了嗎？開得跟飛一樣。",
        "別急，等我拍張照發動態。"
    };
    static constexpr const char* kFbNpcEn[kFallbackCount] = {
        "Traffic is insane today, I'm half an hour late.",
        "Something happened at the beach - cops everywhere.",
        "Did you see that car? It was flying.",
        "Hold on, let me get a picture for my feed."
    };
    int fb_police_ = 0;
    int fb_npc_ = 0;
    int fb_npc2_ = 1;

    uint32_t rnd() {
        rng_state_ ^= rng_state_ << 13;
        rng_state_ ^= rng_state_ >> 17;
        rng_state_ ^= rng_state_ << 5;
        return rng_state_;
    }

    static void remember_line(std::vector<RealLine>& vec, const std::string& zh, const std::string& en) {
        if (zh.empty() && en.empty()) return;
        for (const auto& e : vec) {
            if (e.zh == zh && e.en == en) return;
        }
        vec.push_back({zh, en, {}});
        if (vec.size() > 24u) vec.erase(vec.begin());
    }

    void remember_dialogue_height(const std::string& raw_zh,
                                  const std::string& raw_en,
                                  const vicehud_bar::DialogueHeightCacheKey& layout_key,
                                  float h) {
        if ((raw_zh.empty() && raw_en.empty()) || !vicehud_lyric::is_valid_measured_height(h)) return;
        for (auto& e : recent_npc_) {
            if (e.zh == raw_zh && e.en == raw_en) {
                e.cached_h.valid = true;
                e.cached_h.height = h;
                e.cached_h.key = layout_key;
                return;
            }
        }
    }

    struct PolicePillSample {
        const std::string* title;
        const std::string* detail;
        uint32_t bar_rgb;
        const char* hex;
        const char* card_hans;
        const char* card_hant;
        const char* card_en;
    };

    PolicePillSample current_police_pill_sample() const {
        const vicehud_lang::ViceLang& L = g_lang;
        switch (pill_sample_idx_ % 6) {
            case 1: return {&L.tac_officer_down_title, &L.tac_officer_down_detail, 0xEF4444u, "#FCA5A5",
                            "警员倒地！请求紧急支援，所有单位立刻响应！",
                            "警員倒地！請求緊急支援，所有單位立刻響應！",
                            "Officer down! Requesting immediate backup, all units respond!"};
            case 2: return {&L.tac_target_lost_title,  &L.tac_target_lost_detail,  0xF59E0Bu, "#FCD34D",
                            "目标脱离视线，正在搜索最后目击区域。",
                            "目標脫離視線，正在搜尋最後目擊區域。",
                            "Lost visual on the suspect, searching the last known area."};
            case 3: return {&L.tac_regained_title,    &L.tac_regained_detail,     0x38BDF8u, "#7DD3FC",
                            "重新发现目标，正在尾随，请求空中支援。",
                            "重新發現目標，正在尾隨，請求空中支援。",
                            "Visual reacquired, following the vehicle, requesting air support."};
            case 4: return {&L.tac_backup_title,      &L.tac_backup_detail,       0xF59E0Bu, "#FCD34D",
                            "增援单位已出发，预计两分钟内抵达现场。",
                            "增援單位已出發，預計兩分鐘內抵達現場。",
                            "Backup units rolling, ETA two minutes to your location."};
            case 5: return {&L.tac_air_title,         &L.tac_air_detail,          0x38BDF8u, "#7DD3FC",
                            "空中单位就位，正在高空跟踪目标车辆。",
                            "空中單位就位，正在高空跟蹤目標車輛。",
                            "Air unit on station, tracking the target from above."};
            default: return {&L.tac_roadblock_title,  &L.tac_roadblock_detail,   0xEF4444u, "#FCA5A5",
                             "2-L-4 收到，前方设卡，所有单位减速通过。",
                             "2-L-4 收到，前方設卡，所有單位減速通過。",
                             "2-L-4 copy, roadblock ahead, all units slow it down."};
        }
    }

    // v0.11.0-m2 Dual-NPC Overhead Subtitle state (reuses unused gameplay root text slots 10 & 11)
    struct NpcHeadSlotState {
        bool visible = false;
        uint64_t gen = 0; // monotonic generation counter guarding 60Hz HeadTracker commits/hides
        std::string last_html;
        float w = 0.0f;
        vicehud::npc::CueKey cue_key{};
        int locked_sz = 0;
        void reset() {
            ++gen;
            visible = false;
            last_html.clear();
            w = 0.0f;
            cue_key = {};
            locked_sz = 0;
        }
    };
    mutable pthread_mutex_t mb_mtx_ = PTHREAD_MUTEX_INITIALIZER;
    NpcHeadSlotState npc_heads_[2]{};

    // v0.13.0 Unified Standalone 4K Dialogue Bar (slots 12..13, backdrop rects 8..9 on 01.003.001+)
    static constexpr int kBilSlots[2] = {VH_BILINGUAL_SLOT, VH_BILINGUAL_SLOT2};
    static constexpr int kBilBgRect[2] = {8, 9};
    vicehud_bar::DialogueBarTracker dlg_bar_{};
    uint64_t bil_expire_ms_ = 0;
    uint64_t bil_fade_until_ms_[2] = {0, 0};
    float bil_bg_sig_last_ = -1.0f;
    vicehud_dialogue::EffectiveDialogueConfig active_dlg_eff_{};

    void layout_dialogue_bar_slots(const vicehud_dialogue::EffectiveDialogueConfig& eff,
                                   bool animate_pos, bool allow_reveal) {
        const bool vis[2] = {dlg_bar_.slots[0].visible, dlg_bar_.slots[1].visible};
        const float hs[2] = {dlg_bar_.slots[0].active_h, dlg_bar_.slots[1].active_h};
        const auto lay = vicehud_bar::solve_dialogue_bar_layout(
            eff.effective_anchor, eff.effective_y,
            cfg_.bilingual_font_scale, cfg_.bilingual_line_gap, vis, hs);

        for (int i = 0; i < 2; ++i) {
            if (!vis[i]) continue;
            auto& s = shadow_mb_.texts[kBilSlots[i]];
            if (std::fabs(s.x - lay.x) > 0.5f || std::fabs(s.w - lay.w) > 0.5f || std::fabs(s.y - lay.y[i]) > 1.0f) {
                s.x = lay.x;
                s.w = lay.w;
                s.y = lay.y[i];
                s.flags &= ~VH_TF_FROM_EXPLICIT;
                s.anim_dur_ms = (animate_pos && eff.anim_effective) ? vicehud_bar::kEntranceDurMs : 0u;
                s.anim_seq++;
                dirty_ = true;
            }
        }

        if (allow_reveal) {
            bool reveal[2] = {false, false};
            if (dlg_bar_.compute_reveal_mask(reveal)) {
                for (int i = 0; i < 2; ++i) {
                    if (!reveal[i]) continue;
                    auto& s = shadow_mb_.texts[kBilSlots[i]];
                    s.alpha = 1.0f;
                    if (eff.anim_effective) {
                        s.flags |= VH_TF_FROM_EXPLICIT;
                        s.from_x = s.x;
                        s.from_y = s.y + lay.entrance_dy;
                        s.from_alpha = 0.0f;
                        s.anim_dur_ms = vicehud_bar::kEntranceDurMs;
                    } else {
                        s.flags &= ~VH_TF_FROM_EXPLICIT;
                        s.anim_dur_ms = 0u;
                    }
                    s.anim_seq++;
                    dirty_ = true;
                }
            }
        }
    }

    uint64_t find_hud() const {
        uint64_t lst = 0;
        if (!mem_.get(kAddrHudList, lst) || lst < 0x400000ULL) return 0;
        uint32_t cnt = 0;
        uint64_t ent_arr = 0;
        if (!mem_.get(lst + 0x1c, cnt) || cnt == 0 || !mem_.get(lst + 0x20, ent_arr) || ent_arr < 0x400000ULL)
            return 0;
        uint32_t best = 0;
        uint64_t hud = 0;
        for (uint32_t i = 0; i < cnt && i < 64; ++i) {
            uint64_t ent = 0;
            if (!mem_.get(ent_arr + static_cast<uint64_t>(i) * 8, ent) || ent < 0x400000ULL) continue;
            uint64_t obj = 0;
            if (!mem_.get(ent + 0x1348, obj) || obj < 0x400000ULL) continue;
            uint64_t desc = 0, info = 0, nptr = 0;
            if (!mem_.get(obj + 0xc0, desc) || desc < 0x400000ULL) continue;
            if (!mem_.get(desc + 0x48, info) || info < 0x400000ULL) continue;
            if (!mem_.get(info + 0x68, nptr) || nptr < 0x400000ULL) continue;
            char nm[128]{};
            if (!mem_.read(nptr, nm, sizeof(nm) - 1)) continue;
            if (!std::strstr(nm, ",824569,")) continue;
            uint32_t score = 0;
            uint64_t p58 = 0, pd8 = 0, p = 0;
            if (mem_.get(desc + 0x58, p58) && p58 >= 0x400000ULL &&
                mem_.get(p58 + 0xd8, pd8) && pd8 >= 0x400000ULL &&
                mem_.get(pd8, p) && p >= 0x400000ULL) {
                mem_.get(p + 0xe0, score);
            }
            if (score >= best) {
                best = score;
                hud = obj;
            }
        }
        return best >= 10 ? hud : 0;
    }

    static void copy_cstr(char* dst, size_t cap, const std::string& src) {
        size_t n = std::min(src.size(), cap - 1);
        if (n < src.size()) {
            while (n > 0 && (static_cast<uint8_t>(src[n]) & 0xc0u) == 0x80u) --n;
        }
        std::memcpy(dst, src.data(), n);
        dst[n] = '\0';
    }

    static float estimate_lyric_height(const std::string& zh, const std::string& en, int zh_sz, int en_sz, bool bold = false) {
        const bool en_ok = !en.empty() && en != zh && is_scaleform_safe_text(en, g_game_script_locale);
        return vicehud_lyric::estimate_lyric_block_height(zh, en_ok ? en : std::string{}, zh_sz, en_sz, bold, kLyrW);
    }

    static float estimate_police_height(const std::string& tag, const std::string& text, const std::string& en = "") {
        size_t chars = 0;
        for (unsigned char c : tag) if ((c & 0xc0u) != 0x80u) ++chars;
        for (unsigned char c : text) if ((c & 0xc0u) != 0x80u) ++chars;
        chars += 2;
        int lines = std::max(1, static_cast<int>((chars * 29 + 680) / 700));
        float h = static_cast<float>(lines) * 38.0f;
        if (!en.empty() && en != text && is_scaleform_safe_text(en, g_game_script_locale)) {
            int elines = std::max(1, static_cast<int>((en.size() * 14 + 680) / 700));
            h += static_cast<float>(elines) * 28.0f + 4.0f;
        }
        return h;
    }

    static std::string format_lyric_html(const std::string& zh, const std::string& en,
                                         int zh_sz, int en_sz, bool bold,
                                         const char* zh_col, const char* en_col) {
        return vicehud_html::build_lyric_html(zh, en, zh_sz, en_sz, bold, zh_col, en_col,
                                              VH_HTML_CAP - 1, g_game_script_locale);
    }

    static int scale_sz(int base, float s) {
        return std::clamp(static_cast<int>(std::lround(static_cast<float>(base) * s)), 12, 96);
    }

    float lyric_anchor_y() const {
        return vicehud_lyric::compute_cur_anchor_y(cfg_.lyrics_font_scale, shadow_mb_.clip_h);
    }

    float police_strip_w() const {
        return std::min(1500.0f, 728.0f * std::max(1.0f, cfg_.police_font_scale));
    }

    std::string format_banner_html() const {
        if (banner_title_.empty() && banner_artist_.empty() && banner_station_.empty()) return {};
        int t_sz = scale_sz(26, cfg_.lyrics_font_scale);
        int s_sz = scale_sz(20, cfg_.lyrics_font_scale);
        return vicehud_html::build_song_banner_html(
            banner_title_, banner_artist_, banner_station_, t_sz, s_sz, VH_HTML_CAP - 1);
    }

    void poll_measured_heights(uint64_t now) {
        if (!installed) return;
        bool need_reflow = false;
        // Check police rows 0..2
        for (int i = 0; i < 3; ++i) {
            auto& s = shadow_mb_.texts[i];
            if ((s.flags & VH_TF_VISIBLE) && s.html_seq > s.measured_seq) {
                uint64_t base = kCardMboxAddr + offsetof(VhMailbox, texts) + static_cast<uint64_t>(i) * sizeof(VhTextSlot);
                uint32_t mseq = 0;
                float mh = 0.0f;
                if (mem_.get(base + offsetof(VhTextSlot, measured_seq), mseq) && mseq == s.html_seq &&
                    mem_.get(base + offsetof(VhTextSlot, measured_h), mh)) {
                    s.measured_seq = mseq;
                    if (vicehud_lyric::is_valid_measured_height(mh)) {
                        s.measured_h = mh;
                        if (std::fabs(mh - police_h_[i]) > 3.0f) {
                            police_h_[i] = mh;
                            dirty_ = true;
                        }
                    }
                }
            }
        }
        // Check lyric pool slots 3..7 (at most one reflow adoption per html_seq to prevent jitter)
        for (int p = 0; p < 5; ++p) {
            auto& ps = pool_[p];
            if (ps.role < 1 || ps.measured_done) continue;
            auto& s = shadow_mb_.texts[ps.slot_idx];
            if (s.html_seq > s.measured_seq) {
                uint64_t base = kCardMboxAddr + offsetof(VhMailbox, texts) + static_cast<uint64_t>(ps.slot_idx) * sizeof(VhTextSlot);
                uint32_t mseq = 0;
                float mh = 0.0f;
                if (mem_.get(base + offsetof(VhTextSlot, measured_seq), mseq) && mseq == s.html_seq &&
                    mem_.get(base + offsetof(VhTextSlot, measured_h), mh)) {
                    s.measured_seq = mseq;
                    if (vicehud_lyric::is_valid_measured_height(mh)) {
                        s.measured_h = mh;
                        if (vicehud_lyric::adopt_lyric_measurement(ps.est_h, ps.measured_done, mh)) {
                            need_reflow = true;
                        }
                    }
                }
            }
        }
        // Check standalone dialogue bar slots 12..13 (measure-before-reveal + stale-seq guard + 250ms fallback)
        bool need_dlg_reflow = false;
        for (int i = 0; i < 2; ++i) {
            if (!dlg_bar_.slots[i].visible) continue;
            auto& s = shadow_mb_.texts[kBilSlots[i]];
            if ((s.flags & VH_TF_VISIBLE) && s.html_seq > s.measured_seq) {
                uint64_t base = kCardMboxAddr + offsetof(VhMailbox, texts) +
                                static_cast<uint64_t>(kBilSlots[i]) * sizeof(VhTextSlot);
                uint32_t mseq = 0;
                float mh = 0.0f;
                if (mem_.get(base + offsetof(VhTextSlot, measured_seq), mseq) && mseq == s.html_seq &&
                    mem_.get(base + offsetof(VhTextSlot, measured_h), mh)) {
                    s.measured_seq = mseq;
                    s.measured_h = mh;
                    bool valid_h = false;
                    if (dlg_bar_.on_measurement(i, mseq, mh, valid_h)) {
                        need_dlg_reflow = true;
                    }
                    if (valid_h) {
                        remember_dialogue_height(dlg_bar_.slots[i].last_raw_zh,
                                                 dlg_bar_.slots[i].last_raw_en,
                                                 dlg_bar_.slots[i].last_layout_key, mh);
                    }
                }
            }
        }
        bool timed_out[2] = {false, false};
        if (dlg_bar_.check_timeouts(now, timed_out)) {
            need_dlg_reflow = true;
            for (int i = 0; i < 2; ++i) {
                if (timed_out[i]) logf("DLG_MEASURE_TIMEOUT slot=%d (fallback est=%.1f)", i, dlg_bar_.slots[i].active_h);
            }
        }
        if (need_dlg_reflow) {
            layout_dialogue_bar_slots(active_dlg_eff_, false, true);
        }
        if (need_reflow) reflow_lyric_targets(160u, now);
    }

    void reflow_lyric_targets(uint32_t dur_ms, uint64_t now) {
        int prev_p = -1, cur_p = -1, nxt_p = -1;
        for (int p = 0; p < 5; ++p) {
            if (pool_[p].role == 1) prev_p = p;
            else if (pool_[p].role == 2) cur_p = p;
            else if (pool_[p].role == 3) nxt_p = p;
        }
        vicehud_lyric::LyricLayoutInput lin{};
        lin.font_scale = cfg_.lyrics_font_scale;
        lin.lyrics_y   = cfg_.lyrics_y;
        lin.has_prev   = (prev_p >= 0);
        lin.has_cur    = (cur_p >= 0);
        lin.has_nxt    = (nxt_p >= 0);
        lin.prev_h     = (prev_p >= 0) ? pool_[prev_p].est_h : 0.0f;
        lin.cur_h      = (cur_p >= 0)  ? pool_[cur_p].est_h  : 0.0f;
        lin.cur_primary_only_h = (cur_p >= 0) ? pool_[cur_p].primary_only_h : 0.0f;
        lin.nxt_h      = (nxt_p >= 0)  ? pool_[nxt_p].est_h  : 0.0f;
        lin.prev_was_visible = (prev_p >= 0);
        lin.nxt_was_visible  = (nxt_p >= 0);
        lin.has_cur_y_actual = (cur_p >= 0);
        lin.cur_y_actual     = (cur_p >= 0) ? pool_[cur_p].target_y : 0.0f;
        lin.is_reflow = true;

        const auto lay = vicehud_lyric::solve_lyric_vertical_layout(lin);

        const vicehud_lyric::AppliedRowState old_prev{prev_p >= 0, prev_p >= 0 ? pool_[prev_p].target_y : 0.0f, lin.prev_h};
        const vicehud_lyric::AppliedRowState old_cur {cur_p >= 0,  cur_p >= 0  ? pool_[cur_p].target_y  : 0.0f, lin.cur_h};
        const vicehud_lyric::AppliedRowState old_nxt {nxt_p >= 0,  nxt_p >= 0  ? pool_[nxt_p].target_y  : 0.0f, lin.nxt_h};
        const auto applied = vicehud_lyric::apply_lyric_reflow_state(old_prev, old_cur, old_nxt, lay);

        auto fade_degraded = [&](int p) {
            auto& s = shadow_mb_.texts[pool_[p].slot_idx];
            s.flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_FADE_HIDE;
            s.alpha = 0.0f;
            s.anim_dur_ms = dur_ms;
            s.anim_seq = ++pool_[p].anim_seq;
            pool_[p].role = 0;
            pool_[p].target_a = 0.0f;
            pool_[p].free_after_ms = now + dur_ms + 80u;
            dirty_ = true;
        };

        auto move_row = [&](int p, float new_y) {
            pool_[p].target_y = new_y;
            auto& s = shadow_mb_.texts[pool_[p].slot_idx];
            s.flags &= ~VH_TF_FROM_EXPLICIT;
            s.y = new_y;
            s.anim_dur_ms = dur_ms;
            s.anim_seq = ++pool_[p].anim_seq;
            dirty_ = true;
        };

        if (cur_p >= 0 && applied.cur_moved) {
            move_row(cur_p, applied.cur.y);
        }
        if (prev_p >= 0) {
            if (applied.prev_faded) fade_degraded(prev_p);
            else if (applied.prev_moved) move_row(prev_p, applied.prev.y);
        }
        if (nxt_p >= 0) {
            if (applied.nxt_faded) fade_degraded(nxt_p);
            else if (applied.nxt_moved) move_row(nxt_p, applied.nxt.y);
        }
    }

    // Flush payload-owned fields only, strictly skipping stub-written measured_seq / measured_w / measured_h.
    // Returns false and invalidates incremental cache on any write failure so caller keeps dirty_=true and retries.
    bool flush_shadow_mailbox() {
        const auto stats = vicehud_lyric::flush_mailbox_payload(
            shadow_mb_, last_flushed_mb_, have_last_flushed_,
            [&](size_t mbox_off, const void* src, size_t len) -> bool {
                return mem_.write(kCardMboxAddr + static_cast<uint64_t>(mbox_off), src, len);
            });
        return stats.ok;
    }

    void reset_pool_slots() {
        for (int p = 0; p < 5; ++p) {
            pool_[p] = LyricPoolSlot{};
            pool_[p].slot_idx = VH_LYRIC_SLOT_MIN + p;
        }
        active_track_id_ = 0;
        last_prev_idx_ = static_cast<size_t>(-1);
        last_cur_idx_  = static_cast<size_t>(-1);
        last_nxt_idx_  = static_cast<size_t>(-1);
    }

public:
    bool installed = false;
    const std::string& install_warning() const { return install_warning_; }
    explicit PoliceCardBridge(GameMem& m, const ViceConfig& cfg) : mem_(m), cfg_(cfg) {
        reset_pool_slots();
    }

    // ---- Code-hook mode: leave the OnAcquire slot alone; patch the Acquire routine prologue ----
    // Used when another menu owns the slot. The slot is not ours then; instead the game's Acquire
    // routine (kAddrAcqOrig) gets a 6-byte jmp into our card-stub cave. Whatever sits in the slot
    // (the game's original pointer, or a menu that chains to the original routine) still reaches
    // the original routine, i.e. our jmp, so both menus draw.
    bool install_code_hook(bool pad_blocks_card_install = false) {
        (void)pad_blocks_card_install;
        install_warning_.clear();
        if (g_gp->acq_prologue_off == 0) return false;
        uint32_t gt_chk = 0;
        if (vicehud_dialogue::probe_process_confirmed_gone([&]() { return kill(mem_.pid, 0); }) ||
            !mem_.get(kAddrGameTimeMs, gt_chk)) return false;
        hud_obj_ = find_hud();
        if (!hud_obj_) {
            logf("PoliceCard: HUD movie not found yet (will use bottom bar fallback)");
            return false;
        }
        uint8_t pro[6]{};
        if (!mem_.read(kAddrAcqOrig, pro, 6)) return false;
        uint8_t patch[6] = {0xE9, 0, 0, 0, 0, 0x90};
        const uint64_t entry = kCardCaveAddr + g_gp->acq_prologue_off;
        int32_t rel = static_cast<int32_t>(entry - (kAddrAcqOrig + 5ULL));
        std::memcpy(patch + 1, &rel, 4);
        const bool is_orig = (std::memcmp(pro, kOrigPlayerPedPrologue, 6) == 0);
        const bool is_ours = (std::memcmp(pro, patch, 6) == 0);
        if (!is_orig && !is_ours) {
            logf("PoliceCard acq-hook: unexpected Acquire prologue at 0x%llx: %02x %02x %02x %02x %02x %02x",
                 static_cast<unsigned long long>(kAddrAcqOrig), pro[0], pro[1], pro[2], pro[3], pro[4], pro[5]);
            return false;
        }
        if (kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kCardCaveAddr & ~0x3fffULL), 0x8000, 7) != 0 ||
            kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kAddrAcqOrig & ~0x3fffULL), 0x4000, 7) != 0) {
            logf("PoliceCard acq-hook: vmem_protection failed");
            return false;
        }
        // Initialize fresh 16 KiB RW mailbox & 16 KiB RW state in BSS_MODLOADER_ARENA tail
        std::memset(&shadow_mb_, 0, sizeof(shadow_mb_));
        shadow_mb_.magic = VH_MBOX_MAGIC;
        shadow_mb_.hud_obj = hud_obj_;
        shadow_mb_.orig_acq = 0;   // code-hook mode: acq_entry is never reached
        shadow_mb_.revision = 1;
        shadow_mb_.applied_rev = 0;
        shadow_mb_.master_visible = 0;
        shadow_mb_.embed_fonts = 1;
        shadow_mb_.clip_seq = 1;
        shadow_mb_.clip_x = cfg_.lyrics_x;
        shadow_mb_.clip_y = cfg_.lyrics_y;
        shadow_mb_.clip_w = kClipW;
        shadow_mb_.clip_h = vicehud_lyric::compute_clip_height(cfg_.lyrics_font_scale, cfg_.lyrics_y);
        for (int i = 0; i < VH_MAX_TEXTS; ++i) {
            shadow_mb_.texts[i].bg_rect_idx = -1;
            shadow_mb_.texts[i].bar_rect_idx = -1;
            shadow_mb_.texts[i].shadow_dx = 2.5f;
            shadow_mb_.texts[i].shadow_dy = 2.5f;
            shadow_mb_.texts[i].shadow_alpha_mul = 0.88f;
        }
        // Mark rects 0..7 as owned by police/tactical text slots; rects 8..9 by standalone dialogue bar
        // (if supported); rects 10..11 by menu tactical pill preview slot 14.
        const bool init_supports_bg = build_supports_dialogue_backdrop();
        for (int i = 0; i < VH_MAX_RECTS; ++i) {
            if (i < 8) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else if ((i == 8 || i == 9) && init_supports_bg) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else if (i == 10 || i == 11) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else {
                shadow_mb_.rects[i].flags = 0u;
            }
        }
        for (int i = 0; i < 3; ++i) {
            shadow_mb_.texts[i].bg_rect_idx = static_cast<int16_t>(i);
            shadow_mb_.texts[i].bar_rect_idx = static_cast<int16_t>(3 + i);
            police_last_html_[i].clear();
            police_slot_uid_[i] = 0;
            police_fade_until_[i] = 0;
            police_h_[i] = 44.0f;
        }
        shadow_mb_.texts[kTacticalSlot].bg_rect_idx = 6;
        shadow_mb_.texts[kTacticalSlot].bar_rect_idx = 7;
        if (init_supports_bg) {
            shadow_mb_.texts[VH_BILINGUAL_SLOT].bg_rect_idx  = static_cast<int16_t>(kBilBgRect[0]);
            shadow_mb_.texts[VH_BILINGUAL_SLOT2].bg_rect_idx = static_cast<int16_t>(kBilBgRect[1]);
        }
        shadow_mb_.texts[VH_PILL_SLOT].bg_rect_idx  = 10;
        shadow_mb_.texts[VH_PILL_SLOT].bar_rect_idx = 11;
        tactical_kind_ = PoliceTacticalKind::None;
        tactical_visible_ = false;
        tactical_breathing_ = false;
        tactical_fade_until_ms_ = 0;
        tactical_html_.clear();
        reset_pool_slots();
        banner_visible_ = false;
        banner_interlude_mode_ = false;
        banner_hide_at_ms_ = 0;
        npc_heads_[0].reset();
        npc_heads_[1].reset();
        dlg_bar_.reset_all();
        bil_bg_sig_last_ = -1.0f;
        bil_fade_until_ms_[0] = bil_fade_until_ms_[1] = 0;
        bil_expire_ms_ = 0;
        active_dlg_eff_ = cfg_.effective_dialogue(true, build_supports_dialogue_backdrop());

        // Zero state header (magic = 0 forces fresh GFx widget init on first tick)
        uint8_t state_zeros[256]{};
        if (!mem_.write(kCardStateAddr, state_zeros, sizeof(state_zeros))) {
            logf("PoliceCard: failed to fault/write RW state at 0x%llx",
                 static_cast<unsigned long long>(kCardStateAddr));
            return false;
        }
        if (!mem_.write(kCardMboxAddr, &shadow_mb_, sizeof(shadow_mb_))) {
            logf("PoliceCard: failed to fault/write RW mailbox at 0x%llx",
                 static_cast<unsigned long long>(kCardMboxAddr));
            return false;
        }
        last_flushed_mb_ = shadow_mb_;
        have_last_flushed_ = true;
        uint64_t verify_magic = 0;
        if (!mem_.get(kCardMboxAddr, verify_magic) || verify_magic != VH_MBOX_MAGIC) {
            logf("PoliceCard: RW mailbox readback failed (got 0x%llx)",
                 static_cast<unsigned long long>(verify_magic));
            return false;
        }
        if (!mem_.write(kCardCaveAddr, kCardStubBytes, g_gp->card_stub_size)) return false;
        if (!mem_.write(kAddrAcqOrig, patch, 6)) return false;

        codehook_ = true;
        rev_ = 1;
        last_ticks_ = 0;
        last_tick_ok_ms_ = mono_ms();
        cur_master_vis_ = false;
        dirty_ = false;
        installed = true;
        logf("PoliceCard v0.14.0 [%s]: Installed GFx Microkernel in ACQUIRE CODE-HOOK mode (%zu B entry=0x%llx) @ 0x%llx; slot 0x%llx untouched",
             g_gp->version_name, g_gp->card_stub_size, static_cast<unsigned long long>(entry),
             static_cast<unsigned long long>(kCardCaveAddr), static_cast<unsigned long long>(kAddrAcqSlot));
        return true;
    }

    bool install(bool pad_blocks_card_install = false, bool code_hook = false) {
        if (code_hook) return install_code_hook(pad_blocks_card_install);
        install_warning_.clear();
        uint32_t gt_chk = 0;
        if (vicehud_dialogue::probe_process_confirmed_gone([&]() { return kill(mem_.pid, 0); }) ||
            !mem_.get(kAddrGameTimeMs, gt_chk)) return false;
        hud_obj_ = find_hud();
        if (!hud_obj_) {
            logf("PoliceCard: HUD movie not found yet (will use bottom bar fallback)");
            return false;
        }
        uint8_t b04[8]{};
        if (!mem_.read(kCardCaveAddr, b04, 8)) return false;

        vicehud_recovery::CardRecoveryInput rec_in{};
        rec_in.pad_blocks_card_install = pad_blocks_card_install;
        rec_in.cave_is_orig = (std::memcmp(b04, kOrigCaveB04, 8) == 0);
        rec_in.cave_matches_stub = (std::memcmp(b04, kCardStubBytes, 8) == 0);
        rec_in.cave_card_addr = kCardCaveAddr;
        mem_.get(kCardMboxAddr, rec_in.mbox_magic);
        mem_.get(kCardMboxAddr + offsetof(VhMailbox, orig_acq), rec_in.mbox_orig_acq);
        if (g_gp->old_state_addr) mem_.get(g_gp->old_state_addr, rec_in.old_state_magic);
        if (g_gp->old_mbox_addr) mem_.get(g_gp->old_mbox_addr + 8, rec_in.old_mbox_orig_acq);
        if (!mem_.get(kAddrAcqSlot, rec_in.cur_acq)) return false;
        rec_in.acq_points_to_cave = (rec_in.cur_acq == kCardCaveAddr);

        const auto plan = vicehud_recovery::plan_card_recovery(rec_in);
        if (!plan.allow_install) {
            if (plan.action == vicehud_recovery::CardInstallAction::RefusePadOverlapRisk) {
                install_warning_ = "Legacy pad hook could not be confirmed; restart game to enable 4K HUD";
                logf("PoliceCard: Refusing VHMBOX07 install (%s)", install_warning_.c_str());
            } else if (plan.action == vicehud_recovery::CardInstallAction::RefuseCaveOccupied) {
                install_warning_ = "GFx code cave occupied by another mod; restart game";
                logf("PoliceCard: card cave occupied by another mod!");
            } else {
                install_warning_ = "Unconfirmed previous GFx hook state; restart game to restore 4K HUD";
                logf("PoliceCard: Refusing install due to unconfirmed hook state (acq=0x%llx magic=0x%llx); restart game",
                     static_cast<unsigned long long>(rec_in.cur_acq),
                     static_cast<unsigned long long>(rec_in.mbox_magic));
            }
            return false;
        }
        orig_acq_ = plan.orig_acq;

        // Protect card cave (RX/RW for write) & AcqSlot
        if (kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kCardCaveAddr & ~0x3fffULL), 0x8000, 7) != 0 ||
            kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kAddrAcqSlot  & ~0x3fffULL), 0x4000, 7) != 0) {
            logf("PoliceCard: vmem_protection failed");
            return false;
        }

        // Seamless hot-upgrade / unclean recovery (supports VHMBOX08, legacy VHMBOX07, legacy VHMBOX06, and v0.5.3)
        if (rec_in.acq_points_to_cave) {
            if (plan.action == vicehud_recovery::CardInstallAction::HotUpgradeV7 ||
                plan.action == vicehud_recovery::CardInstallAction::HotUpgradeLegacyV7 ||
                plan.action == vicehud_recovery::CardInstallAction::HotUpgradeLegacyV6) {
                // Header offsets +0x18 (revision), +0x1C (applied_rev) and +0x28 (master_visible) are identical across V6, V7 & V8
                uint32_t z = 0, r = 0;
                mem_.get(kCardMboxAddr + offsetof(VhMailbox, revision), r);
                ++r;
                mem_.put(kCardMboxAddr + offsetof(VhMailbox, master_visible), z);
                mem_.put(kCardMboxAddr + offsetof(VhMailbox, revision), r);
                // Bounded applied_rev handshake (up to 25 * 8ms = 200ms) so legacy hook confirms hide_all() cleanly (R1 P2-05)
                const auto hw = vicehud_recovery::wait_legacy_hide_confirmed(
                    r, 25,
                    [&](uint32_t& out_app) {
                        return mem_.get(kCardMboxAddr + offsetof(VhMailbox, applied_rev), out_app);
                    },
                    []() { usleep(8000); });
                const char* legacy_tag =
                    (plan.action == vicehud_recovery::CardInstallAction::HotUpgradeLegacyV7) ? "VHMBOX07"
                    : ((plan.action == vicehud_recovery::CardInstallAction::HotUpgradeLegacyV6) ? "VHMBOX06" : "VHMBOX08");
                if (hw.confirmed) {
                    logf("PoliceCard: Legacy %s confirmed hide_all (applied_rev=%u in %d polls, orig_acq=0x%llx)",
                         legacy_tag, static_cast<unsigned>(hw.last_applied_rev), hw.polls,
                         static_cast<unsigned long long>(orig_acq_));
                } else {
                    logf("PoliceCard: WARNING legacy %s did not confirm hide_all within 200ms (applied_rev=%u expected=%u; game may be paused/loading) -> unhooking safely (orig_acq=0x%llx)",
                         legacy_tag, static_cast<unsigned>(hw.last_applied_rev), static_cast<unsigned>(r),
                         static_cast<unsigned long long>(orig_acq_));
                }
            } else if (plan.action == vicehud_recovery::CardInstallAction::HotUpgradeLegacyV053 && g_gp->old_mbox_addr) {
                uint32_t z = 0, r = 0;
                mem_.get(g_gp->old_mbox_addr + 0x10, r);
                ++r;
                mem_.put(g_gp->old_mbox_addr + 0x20, z);
                mem_.put(g_gp->old_mbox_addr + 0x28, z);
                mem_.put(g_gp->old_mbox_addr + 0x10, r);
                usleep(60000);
            }
            mem_.put(kAddrAcqSlot, orig_acq_);
            usleep(40000);
        }

        // Initialize fresh 16 KiB RW mailbox & 16 KiB RW state in BSS_MODLOADER_ARENA tail
        std::memset(&shadow_mb_, 0, sizeof(shadow_mb_));
        shadow_mb_.magic = VH_MBOX_MAGIC;
        shadow_mb_.hud_obj = hud_obj_;
        shadow_mb_.orig_acq = orig_acq_;
        shadow_mb_.revision = 1;
        shadow_mb_.applied_rev = 0;
        shadow_mb_.master_visible = 0;
        shadow_mb_.embed_fonts = 1;
        shadow_mb_.clip_seq = 1;
        shadow_mb_.clip_x = cfg_.lyrics_x;
        shadow_mb_.clip_y = cfg_.lyrics_y;
        shadow_mb_.clip_w = kClipW;
        shadow_mb_.clip_h = vicehud_lyric::compute_clip_height(cfg_.lyrics_font_scale, cfg_.lyrics_y);
        for (int i = 0; i < VH_MAX_TEXTS; ++i) {
            shadow_mb_.texts[i].bg_rect_idx = -1;
            shadow_mb_.texts[i].bar_rect_idx = -1;
            shadow_mb_.texts[i].shadow_dx = 2.5f;
            shadow_mb_.texts[i].shadow_dy = 2.5f;
            shadow_mb_.texts[i].shadow_alpha_mul = 0.88f;
        }
        // Mark rects 0..7 as owned by police/tactical text slots; rects 8..9 by standalone dialogue bar (if supported);
        // rects 10..11 by menu tactical pill preview slot 14 (owned cleanly so hide_text_slot can always hide them);
        // rects 12..15 are menu-only chrome slots (start hidden!).
        const bool init_supports_bg = build_supports_dialogue_backdrop();
        for (int i = 0; i < VH_MAX_RECTS; ++i) {
            if (i < 8) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else if ((i == 8 || i == 9) && init_supports_bg) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else if (i == 10 || i == 11) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else {
                shadow_mb_.rects[i].flags = 0u;
            }
        }
        for (int i = 0; i < 3; ++i) {
            shadow_mb_.texts[i].bg_rect_idx = static_cast<int16_t>(i);
            shadow_mb_.texts[i].bar_rect_idx = static_cast<int16_t>(3 + i);
            police_last_html_[i].clear();
            police_slot_uid_[i] = 0;
            police_fade_until_[i] = 0;
            police_h_[i] = 44.0f;
        }
        shadow_mb_.texts[kTacticalSlot].bg_rect_idx = 6;
        shadow_mb_.texts[kTacticalSlot].bar_rect_idx = 7;
        if (init_supports_bg) {
            shadow_mb_.texts[VH_BILINGUAL_SLOT].bg_rect_idx  = static_cast<int16_t>(kBilBgRect[0]);
            shadow_mb_.texts[VH_BILINGUAL_SLOT2].bg_rect_idx = static_cast<int16_t>(kBilBgRect[1]);
        }
        shadow_mb_.texts[VH_PILL_SLOT].bg_rect_idx  = 10;
        shadow_mb_.texts[VH_PILL_SLOT].bar_rect_idx = 11;
        tactical_kind_ = PoliceTacticalKind::None;
        tactical_visible_ = false;
        tactical_breathing_ = false;
        tactical_fade_until_ms_ = 0;
        tactical_html_.clear();
        reset_pool_slots();
        banner_visible_ = false;
        banner_interlude_mode_ = false;
        banner_hide_at_ms_ = 0;
        npc_heads_[0].reset();
        npc_heads_[1].reset();
        dlg_bar_.reset_all();
        bil_bg_sig_last_ = -1.0f;
        bil_fade_until_ms_[0] = bil_fade_until_ms_[1] = 0;
        bil_expire_ms_ = 0;
        active_dlg_eff_ = cfg_.effective_dialogue(true, build_supports_dialogue_backdrop());

        // Zero state header (magic = 0 forces fresh GFx widget init on first tick)
        uint8_t state_zeros[256]{};
        if (!mem_.write(kCardStateAddr, state_zeros, sizeof(state_zeros))) {
            logf("PoliceCard: failed to fault/write RW state at 0x%llx",
                 static_cast<unsigned long long>(kCardStateAddr));
            return false;
        }
        if (!mem_.write(kCardMboxAddr, &shadow_mb_, sizeof(shadow_mb_))) {
            logf("PoliceCard: failed to fault/write RW mailbox at 0x%llx",
                 static_cast<unsigned long long>(kCardMboxAddr));
            return false;
        }
        last_flushed_mb_ = shadow_mb_;
        have_last_flushed_ = true;
        uint64_t verify_magic = 0;
        if (!mem_.get(kCardMboxAddr, verify_magic) || verify_magic != VH_MBOX_MAGIC) {
            logf("PoliceCard: RW mailbox readback failed (got 0x%llx)",
                 static_cast<unsigned long long>(verify_magic));
            return false;
        }
        if (!mem_.write(kCardCaveAddr, kCardStubBytes, g_gp->card_stub_size)) return false;
        if (!mem_.put(kAddrAcqSlot, kCardCaveAddr)) return false;

        rev_ = 1;
        last_ticks_ = 0;
        last_tick_ok_ms_ = mono_ms();
        cur_master_vis_ = false;
        dirty_ = false;
        installed = true;
        logf("PoliceCard v0.14.0 [%s]: Installed GFx Microkernel (%zu B, backdrop=%d) @ 0x%llx mode=%s RW MBOX=0x%llx HUD=0x%llx",
             g_gp->version_name,
             g_gp->card_stub_size,
             build_supports_dialogue_backdrop() ? 1 : 0,
             static_cast<unsigned long long>(kCardCaveAddr),
             cfg_.police_tactical ? "tactical" : "basic",
             static_cast<unsigned long long>(kCardMboxAddr),
             static_cast<unsigned long long>(hud_obj_));
        return true;
    }

    void check_hud_health(uint64_t now) {
        if (!installed) return;
        uint32_t t = 0;
        if (!mem_.get(kCardMboxAddr + offsetof(VhMailbox, ticks), t)) return;
        if (t != last_ticks_) {
            last_ticks_ = t;
            last_tick_ok_ms_ = now;
            return;
        }
        if (now - last_tick_ok_ms_ < 3000ULL) return;
        last_tick_ok_ms_ = now;
        uint64_t new_hud = find_hud();
        if (new_hud != 0 && new_hud != hud_obj_) {
            logf("PoliceCard: HUD movie reloaded 0x%llx -> 0x%llx, re-binding",
                 static_cast<unsigned long long>(hud_obj_),
                 static_cast<unsigned long long>(new_hud));
            hud_obj_ = new_hud;
            shadow_mb_.hud_obj = hud_obj_;
            mem_.put(kCardMboxAddr + offsetof(VhMailbox, hud_obj), hud_obj_);
            dirty_ = true;
        }
    }

    void uninstall() {
        if (!installed) return;
        ++rev_;
        uint32_t z = 0;
        mem_.put(kCardMboxAddr + offsetof(VhMailbox, master_visible), z);
        mem_.put(kCardMboxAddr + offsetof(VhMailbox, revision), rev_);
        for (int i = 0; i < 60; ++i) {
            uint32_t app = 0;
            if (mem_.get(kCardMboxAddr + offsetof(VhMailbox, applied_rev), app) && app == rev_) break;
            usleep(5000);
        }
        if (codehook_) {
            // restore the original 6 prologue bytes (push rbp; mov rbp, rsp; push r15)
            uint8_t orig[6] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57};
            mem_.write(kAddrAcqOrig, orig, 6);
            usleep(40000);
            codehook_ = false;
            installed = false;
            logf("PoliceCard: restored original Acquire prologue at 0x%llx", static_cast<unsigned long long>(kAddrAcqOrig));
            return;
        }
        uint64_t cur_acq = 0;
        if (mem_.get(kAddrAcqSlot, cur_acq) && cur_acq == kCardCaveAddr) {
            mem_.put(kAddrAcqSlot, orig_acq_);
            usleep(40000);
            logf("PoliceCard: Hid all GFx widgets & restored [0x%llx] = 0x%llx",
                 static_cast<unsigned long long>(kAddrAcqSlot),
                 static_cast<unsigned long long>(orig_acq_));
        } else {
            uint64_t zero_hud = 0;
            mem_.put(kCardMboxAddr + offsetof(VhMailbox, hud_obj), zero_hud);
            usleep(20000);
            logf("PoliceCard: Hid all GFx widgets & kept pass-through trampoline (another mod chained at 0x%llx)",
                 static_cast<unsigned long long>(cur_acq));
        }
        installed = false;
    }

    void on_config_reloaded(uint64_t now) {
        if (!installed) return;
        float clip_h = vicehud_lyric::compute_clip_height(cfg_.lyrics_font_scale, cfg_.lyrics_y);
        if (std::fabs(shadow_mb_.clip_x - cfg_.lyrics_x) > 0.5f ||
            std::fabs(shadow_mb_.clip_y - cfg_.lyrics_y) > 0.5f ||
            std::fabs(shadow_mb_.clip_h - clip_h) > 0.5f) {
            shadow_mb_.clip_x = cfg_.lyrics_x;
            shadow_mb_.clip_y = cfg_.lyrics_y;
            shadow_mb_.clip_h = clip_h;
            shadow_mb_.clip_seq = shadow_mb_.clip_seq + 1u;
        }
        // Force police strips & tactical pill to re-render with updated scale / position / alpha / mode
        for (int i = 0; i < 3; ++i) police_last_html_[i].clear();
        if (!cfg_.police_tactical && tactical_visible_) {
            shadow_mb_.texts[kTacticalSlot].flags = 0;
            tactical_visible_ = false;
            tactical_breathing_ = false;
            tactical_fade_until_ms_ = 0;
        }
        tactical_html_.clear();
        // Force lyrics & banner to re-render or hide immediately (integrates Savues PR #3 e9bb4925)
        if (!cfg_.lyrics_enabled) {
            fade_out_lyrics(200u, now);
            hide_banner_smooth(200u);
        } else {
            const bool has_banner_content = (active_track_id_ != 0 && !format_banner_html().empty());
            const auto ban_act = vicehud_bar::resolve_banner_reload_action(
                cfg_.lyrics_enabled, cfg_.lyrics_banner, cfg_.lyrics_station_keep,
                banner_visible_, banner_interlude_mode_, banner_hide_at_ms_, has_banner_content);
            switch (ban_act) {
                case vicehud_bar::BannerReloadAction::Hide:
                    hide_banner_smooth(200u);
                    break;
                case vicehud_bar::BannerReloadAction::ShowPersistent:
                    show_banner(0.90f, !banner_visible_ && !cfg_.reduced_motion, 0ULL, false);
                    break;
                case vicehud_bar::BannerReloadAction::RefreshCutinTimer:
                    show_banner(0.94f, false, now + 6500ULL, false);
                    break;
                case vicehud_bar::BannerReloadAction::RefreshInPlace:
                    show_banner(banner_interlude_mode_ ? 0.62f : 0.94f, false, banner_hide_at_ms_, banner_interlude_mode_);
                    break;
                case vicehud_bar::BannerReloadAction::None:
                default:
                    break;
            }
            last_prev_idx_ = static_cast<size_t>(-1);
            last_cur_idx_  = static_cast<size_t>(-1);
            last_nxt_idx_  = static_cast<size_t>(-1);
            for (int p = 0; p < 5; ++p) pool_[p].last_html.clear();
        }
        active_dlg_eff_ = cfg_.effective_dialogue(installed, build_supports_dialogue_backdrop());
        dirty_ = true;
    }

    void push_entry(PoliceRoleKind role_kind, const std::string& custom_tag,
                    const std::string& text, const std::string& en,
                    uint32_t bar_rgb, const std::string& tag_hex, int urgency, uint32_t hold_ms, uint64_t now) {
        uint64_t exp = now + hold_ms;
        for (auto& e : entries_) {
            if (e.role_kind == role_kind && e.custom_tag == custom_tag && e.text == text) {
                e.expire_ms = std::max(e.expire_ms, exp);
                return;
            }
        }
        remember_line(recent_police_, text, en);
        entries_.push_front({next_police_uid_++, role_kind, custom_tag, text, en, tag_hex, bar_rgb, urgency, exp});
        if (entries_.size() > 3) entries_.pop_back();
        dirty_ = true;
    }

    struct BilBottomLine {
        std::string tag;
        std::string tag_hex;
        std::string text;
        std::string en;
        vicehud_bar::CachedDialogueHeight cached_h{};
    };

    bool is_dialogue_bar_visible() const { return dlg_bar_.any_visible(); }

    void set_dialogue_bar(const std::vector<BilBottomLine>& items,
                          uint32_t hold_ms, uint64_t now,
                          const vicehud_dialogue::EffectiveDialogueConfig* eff_override = nullptr) {
        if (!installed || items.empty()) return;
        const bool supports_bg = build_supports_dialogue_backdrop();
        const auto eff = eff_override ? *eff_override : cfg_.effective_dialogue(true, supports_bg);
        active_dlg_eff_ = eff;

        if (!menu_mode_) {
            for (const auto& ln : items) remember_line(recent_npc_, ln.text, ln.en);
        }

        const float bg_sig = eff.backdrop_effective ? cfg_.bilingual_bg_alpha : 0.0f;
        if (std::fabs(bg_sig - bil_bg_sig_last_) > 0.001f) {
            bil_bg_sig_last_ = bg_sig;
            dlg_bar_.slots[0].last_html.clear();
            dlg_bar_.slots[1].last_html.clear();
            dirty_ = true;
        }

        const int main_sz = scale_sz(40, cfg_.bilingual_font_scale);
        const int en_sz   = scale_sz(30, cfg_.bilingual_font_scale);
        const float box_w = vicehud_bar::bar_w_for_anchor(eff.effective_anchor);

        const auto slot_map = vicehud_bar::map_items_to_slots(eff.effective_anchor, items.size());
        const BilBottomLine* slot_item[2] = {nullptr, nullptr};
        for (int i = 0; i < 2; ++i) {
            if (slot_map[i] >= 0 && static_cast<size_t>(slot_map[i]) < items.size()) {
                slot_item[i] = &items[static_cast<size_t>(slot_map[i])];
            }
        }

        for (int i = 0; i < 2; ++i) {
            auto& s = shadow_mb_.texts[kBilSlots[i]];
            auto& st = dlg_bar_.slots[i];
            if (!slot_item[i]) {
                if (st.visible || (s.flags & VH_TF_VISIBLE)) {
                    s.flags = 0;
                    st.reset();
                    bil_fade_until_ms_[i] = 0;
                    dirty_ = true;
                }
                continue;
            }
            const auto& ln = *slot_item[i];
            const bool orig_safe = !ln.en.empty() && is_scaleform_safe_text(ln.en, g_game_script_locale);
            const auto txt = vicehud_dialogue::resolve_dialogue_text(eff.lang_mode, ln.text, ln.en, orig_safe);
            if (txt.skip) continue;

            auto built = vicehud_html::build_tagged_bilingual_html(
                "center", ln.tag, ln.tag_hex, main_sz, "#FFFFFF", txt.primary,
                en_sz, "#CBD5E1", txt.secondary, txt.want_bilingual, VH_HTML_CAP - 1, g_game_script_locale);
            if (built.html.empty()) continue;

            vicehud_bar::DialogueHeightCacheKey hkey{};
            hkey.lang_mode      = eff.lang_mode;
            hkey.want_bilingual = txt.want_bilingual && !built.kept_en.empty();
            hkey.main_sz        = main_sz;
            hkey.en_sz          = en_sz;
            hkey.box_w          = box_w;
            hkey.tag            = ln.tag;
            hkey.primary        = built.kept_text;
            hkey.secondary      = built.kept_en;

            const bool width_changed = (std::fabs(s.w - box_w) > 0.5f);
            const bool key_changed   = !st.last_layout_key.matches(hkey);
            const bool html_changed  = (built.html != st.last_html) || width_changed || key_changed;
            const bool fresh         = (!st.visible || html_changed);
            if (fresh) {
                s.w = box_w;
                copy_cstr(s.html, sizeof(s.html), built.html);
                s.html_seq++;
                const float est_h = vicehud_bar::estimate_dialogue_line_height(
                    ln.tag, built.kept_text, built.kept_en, main_sz, en_sz, box_w, g_game_script_locale);
                dlg_bar_.begin_line(i, s.html_seq, est_h, ln.cached_h, hkey,
                                    menu_mode_, now, built.html, ln.text, ln.en);
            } else {
                st.visible = true;
            }

            s.bg_rect_idx = static_cast<int16_t>(supports_bg ? kBilBgRect[i] : -1);
            s.bg_alpha = eff.backdrop_effective ? cfg_.bilingual_bg_alpha : 0.0f;
            s.bar_rect_idx = -1;
            s.shadow_dx = 3.0f;
            s.shadow_dy = 3.0f;
            s.shadow_alpha_mul = 0.90f;
            s.alpha = st.pending ? 0.0f : 1.0f;

            const uint32_t base_flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_HUG_STRIP |
                                        (supports_bg ? VH_TF_BG_TIGHT : 0u);
            if (fresh) {
                s.flags = base_flags;
                s.anim_dur_ms = 0u; // live reveal happens cleanly after measurement (or timeout)
                s.anim_seq++;
            } else {
                s.flags = base_flags;
            }
            bil_fade_until_ms_[i] = 0;
            dirty_ = true;
        }

        // Compute exact unified geometry (single gap scaling, top or bottom anchor) and apply
        layout_dialogue_bar_slots(eff, false, menu_mode_);
        bil_expire_ms_ = now + hold_ms;
    }

    void clear_dialogue_bar(uint64_t now, bool instant = false) {
        if (!installed || menu_mode_) return;
        const bool supports_bg = build_supports_dialogue_backdrop();
        for (int i = 0; i < 2; ++i) {
            auto& s = shadow_mb_.texts[kBilSlots[i]];
            auto& st = dlg_bar_.slots[i];
            if (!st.visible && !(s.flags & VH_TF_VISIBLE)) continue;
            if (instant || cfg_.reduced_motion || !cfg_.bilingual_anim) {
                s.flags = 0;
                st.reset();
                bil_fade_until_ms_[i] = 0;
            } else {
                s.flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_HUG_STRIP |
                          (supports_bg ? VH_TF_BG_TIGHT : 0u) | VH_TF_FADE_HIDE;
                s.alpha = 0.0f;
                s.anim_dur_ms = vicehud_bar::kFadeOutDurMs;
                s.anim_seq++;
                st.visible = false;
                st.pending = false;
                st.revealed = false;
                bil_fade_until_ms_[i] = now + 200u;
            }
            dirty_ = true;
        }
        bil_expire_ms_ = 0;
    }

    void apply_tactical_event(const PoliceTacticalUpdate& ev, uint64_t now) {
        if (!cfg_.police_tactical) return;
        if (ev.clear_all) {
            if (tactical_visible_) {
                auto& s = shadow_mb_.texts[kTacticalSlot];
                s.flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP | VH_TF_FADE_HIDE;
                s.alpha = 0.0f;
                s.anim_dur_ms = cfg_.reduced_motion ? 180u : kPoliceFadeMs;
                s.anim_seq++;
                tactical_visible_ = false;
                tactical_breathing_ = false;
                tactical_fade_until_ms_ = now + s.anim_dur_ms + 80u;
                dirty_ = true;
            }
            return;
        }
        if (!ev.status_title || !ev.status_detail) return;

        int pill_sz = scale_sz(25, cfg_.police_font_scale);
        std::string html = vicehud_html::build_tactical_pill_html(
            ev.tag_hex, pill_sz, ev.status_title, ev.status_detail, VH_HTML_CAP - 1);
        if (html.empty()) return;
        auto& s = shadow_mb_.texts[kTacticalSlot];
        bool fresh = (!tactical_visible_ || html != tactical_html_);
        if (html != tactical_html_) {
            copy_cstr(s.html, sizeof(s.html), html);
            s.html_seq++;
            tactical_html_ = html;
        }
        s.x = cfg_.police_x;
        s.y = cfg_.police_y - 58.0f * cfg_.police_font_scale;
        s.w = police_strip_w();
        s.alpha = 0.96f;
        s.bg_alpha = std::min(cfg_.police_bg_alpha + 0.08f, 0.75f);
        s.bar_alpha = 0.96f;
        s.bar_rgb = ev.bar_rgb;
        if (fresh) {
            s.flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP | (cfg_.reduced_motion ? 0u : VH_TF_FROM_EXPLICIT);
            s.from_x = cfg_.police_x - 36.0f;
            s.from_y = s.y;
            s.from_alpha = 0.0f;
            s.anim_dur_ms = cfg_.reduced_motion ? 0u : kPoliceSlideMs;
            s.anim_seq++;
        }
        tactical_kind_ = ev.kind;
        tactical_bar_rgb_ = ev.bar_rgb;
        tactical_visible_ = true;
        tactical_breathing_ = ev.breathing && !cfg_.reduced_motion;
        tactical_breath_high_ = true;
        tactical_breath_next_ms_ = now + 750ULL;
        tactical_expire_ms_ = now + ev.hold_ms;
        tactical_fade_until_ms_ = 0;
        dirty_ = true;
    }

    void on_song_start(uint32_t track_id, const std::string& title, const std::string& artist,
                       const std::string& station, uint64_t now) {
        // Fade out any previous track's remaining lyric slots cleanly
        if (active_track_id_ != 0 && active_track_id_ != track_id) {
            fade_out_lyrics(320u, now);
        }
        active_track_id_ = track_id;
        last_prev_idx_ = static_cast<size_t>(-1);
        last_cur_idx_  = static_cast<size_t>(-1);
        last_nxt_idx_  = static_cast<size_t>(-1);
        last_vocal_ms_ = now;

        banner_title_ = title;
        banner_artist_ = artist;
        banner_station_ = station;
        if (cfg_.lyrics_enabled && cfg_.lyrics_banner) {
            if (cfg_.lyrics_station_keep) {
                show_banner(0.92f, !cfg_.reduced_motion, 0ULL, false);
            } else {
                show_banner(0.94f, !cfg_.reduced_motion, now + 6500ULL, false);
            }
        }
    }

    void show_banner(float target_alpha, bool slide_in, uint64_t hide_at_ms, bool interlude_mode = false) {
        std::string html = format_banner_html();
        auto& b = shadow_mb_.texts[VH_BANNER_SLOT];
        if (html.empty()) {
            b.flags = 0;
            banner_visible_ = false;
            return;
        }
        copy_cstr(b.html, sizeof(b.html), html);
        b.html_seq++;
        b.flags = VH_TF_VISIBLE | VH_TF_SHADOW | (slide_in ? VH_TF_FROM_EXPLICIT : 0u);
        b.x = cfg_.lyrics_x;
        b.y = cfg_.lyrics_y - 88.0f * std::min(cfg_.lyrics_font_scale, 1.8f);
        b.w = kLyrW;
        b.alpha = target_alpha;
        b.from_x = cfg_.lyrics_x;
        b.from_y = slide_in ? (b.y + 14.0f) : b.y;
        b.from_alpha = slide_in ? 0.0f : b.alpha;
        b.anim_dur_ms = cfg_.reduced_motion ? 180u : kBannerFadeInMs;
        b.anim_seq++;
        banner_visible_ = true;
        banner_interlude_mode_ = interlude_mode;
        banner_hide_at_ms_ = hide_at_ms;
        dirty_ = true;
    }

    void hide_banner_smooth(uint32_t dur_ms) {
        if (!banner_visible_) return;
        auto& b = shadow_mb_.texts[VH_BANNER_SLOT];
        b.flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_FADE_HIDE;
        b.alpha = 0.0f;
        b.anim_dur_ms = dur_ms;
        b.anim_seq++;
        banner_visible_ = false;
        banner_interlude_mode_ = false;
        banner_hide_at_ms_ = 0;
        dirty_ = true;
    }

    void fade_out_lyrics(uint32_t dur_ms, uint64_t now) {
        for (int p = 0; p < 5; ++p) {
            if (pool_[p].role >= 1) {
                auto& s = shadow_mb_.texts[pool_[p].slot_idx];
                s.flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_FADE_HIDE;
                s.alpha = 0.0f;
                s.anim_dur_ms = dur_ms;
                s.anim_seq = ++pool_[p].anim_seq;
                pool_[p].role = 0;
                pool_[p].target_a = 0.0f;
                pool_[p].free_after_ms = now + dur_ms + 80u;
                dirty_ = true;
            }
        }
        last_prev_idx_ = static_cast<size_t>(-1);
        last_cur_idx_  = static_cast<size_t>(-1);
        last_nxt_idx_  = static_cast<size_t>(-1);
    }

    void on_song_stop(uint64_t now) {
        if (active_track_id_ == 0 && !banner_visible_) return;
        fade_out_lyrics(kSongFadeOutMs, now);
        hide_banner_smooth(kSongFadeOutMs);
        active_track_id_ = 0;
        banner_title_.clear();
        banner_artist_.clear();
        banner_station_.clear();
    }

    void update_scrolling_lyrics(uint32_t track_id,
                                 const LyricCueInput& prev_c,
                                 const LyricCueInput& cur_c,
                                 const LyricCueInput& nxt_c,
                                 uint64_t now) {
        // Reclaim finished exiting slots
        for (int p = 0; p < 5; ++p) {
            if (pool_[p].role == 0 && now >= pool_[p].free_after_ms) {
                pool_[p].role = -1;
                pool_[p].track_id = 0;
                pool_[p].cue_idx = static_cast<size_t>(-1);
                shadow_mb_.texts[pool_[p].slot_idx].flags = 0;
            }
        }

        // Pure instrumental interlude: no active lyric and no upcoming lyric within preview window
        if (!cur_c.active && !nxt_c.active) {
            if (last_cur_idx_ != static_cast<size_t>(-1) || last_nxt_idx_ != static_cast<size_t>(-1)) {
                fade_out_lyrics(360u, now);
            }
            // During long instrumental break (>6s without vocals), gently show song info if banner enabled
            if (cfg_.lyrics_banner && !banner_visible_ &&
                (!banner_title_.empty() || !banner_station_.empty()) &&
                now - last_vocal_ms_ >= 6000ULL) {
                if (cfg_.lyrics_station_keep) {
                    show_banner(0.90f, true, 0ULL, false);
                } else {
                    show_banner(0.62f, true, 0ULL, true);
                }
            }
            return;
        }

        last_vocal_ms_ = now;
        // If banner was only showing for interlude, fade it out once vocals resume (unless always-keep is active)
        if (banner_visible_ && banner_interlude_mode_ && !cfg_.lyrics_station_keep) {
            hide_banner_smooth(420u);
        }

        bool show_prev = cfg_.lyrics_show_prev && prev_c.active;
        size_t p_idx = show_prev ? prev_c.cue_idx : static_cast<size_t>(-1);
        size_t c_idx = cur_c.active  ? cur_c.cue_idx  : static_cast<size_t>(-1);
        size_t n_idx = nxt_c.active  ? nxt_c.cue_idx  : static_cast<size_t>(-1);

        if (track_id == active_track_id_ &&
            p_idx == last_prev_idx_ && c_idx == last_cur_idx_ && n_idx == last_nxt_idx_) {
            return;
        }

        active_track_id_ = track_id;
        last_prev_idx_ = p_idx;
        last_cur_idx_  = c_idx;
        last_nxt_idx_  = n_idx;

        // Assign distinct recycled slots for prev / cur / nxt (Pass 1 preserves existing cues; Pass 2 reserves fresh slots)
        LyricSlotAssignment sa = assign_lyric_pool_slots(
            pool_.data(), track_id,
            show_prev,    prev_c.cue_idx,
            cur_c.active, cur_c.cue_idx,
            nxt_c.active, nxt_c.cue_idx);
        int slot_prev = sa.prev;
        int slot_cur  = sa.cur;
        int slot_nxt  = sa.nxt;

        // Any previously active slot not in {prev, cur, nxt} glides out cleanly at top
        for (int p = 0; p < 5; ++p) {
            if (p == slot_prev || p == slot_cur || p == slot_nxt) continue;
            if (pool_[p].role >= 1) {
                auto& s = shadow_mb_.texts[pool_[p].slot_idx];
                s.flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_FADE_HIDE;
                s.y = std::min(pool_[p].target_y - 56.0f, -48.0f);
                s.alpha = 0.0f;
                s.anim_dur_ms = kLyricScrollMs;
                s.anim_seq = ++pool_[p].anim_seq;
                pool_[p].role = 0;
                pool_[p].target_y = s.y;
                pool_[p].target_a = 0.0f;
                pool_[p].free_after_ms = now + kLyricScrollMs + 80u;
                dirty_ = true;
            }
        }

        auto configure_role = [&](int p, int new_role, const LyricCueInput& c,
                                  const std::string& eff_en,
                                  int zh_sz, int en_sz, bool bold,
                                  const char* zh_col, const char* en_col,
                                  float target_y, float target_a, float enter_dy) {
            if (p < 0) return;
            auto& ps = pool_[p];
            auto& s = shadow_mb_.texts[ps.slot_idx];
            bool fresh = (ps.role < 1 || ps.track_id != track_id || ps.cue_idx != c.cue_idx);

            std::string html = format_lyric_html(c.zh, eff_en, zh_sz, en_sz, bold, zh_col, en_col);
            if (html.empty()) {
                ps.role = -1;
                s.flags = 0;
                return;
            }
            if (html != ps.last_html || fresh) {
                copy_cstr(s.html, sizeof(s.html), html);
                s.html_seq = std::max(s.html_seq, ps.html_seq) + 1u;
                ps.html_seq = s.html_seq;
                ps.last_html = html;
                ps.measured_done = false;
                ps.est_h = estimate_lyric_height(c.zh, eff_en, zh_sz, en_sz, bold);
                ps.primary_only_h = estimate_lyric_height(c.zh, std::string{}, zh_sz, en_sz, bold);
            }
            ps.track_id = track_id;
            ps.cue_idx = c.cue_idx;
            ps.role = new_role;
            ps.target_y = target_y;
            ps.target_a = target_a;

            bool use_scroll = cfg_.lyrics_scroll && !cfg_.reduced_motion;
            uint32_t anim_ms = use_scroll ? cfg_.lyrics_anim_ms : (cfg_.reduced_motion ? 160u : 0u);
            s.x = 0.0f;
            s.y = target_y;
            s.w = kLyrW;
            s.alpha = target_a;
            s.anim_dur_ms = anim_ms;
            if (fresh) {
                s.flags = VH_TF_VISIBLE | VH_TF_SHADOW | (anim_ms > 0 ? VH_TF_FROM_EXPLICIT : 0u);
                s.from_x = 0.0f;
                s.from_y = use_scroll ? (target_y + enter_dy) : target_y;
                s.from_alpha = 0.0f;
            } else {
                // Mid-flight retarget: keep VH_TF_FROM_EXPLICIT clear so microkernel continues from live cur_y/cur_a!
                s.flags = VH_TF_VISIBLE | VH_TF_SHADOW;
            }
            s.anim_seq = ++ps.anim_seq;
            dirty_ = true;
        };

        auto retire_degraded_slot = [&](int p, bool glide_up) {
            if (p < 0) return;
            auto& ps = pool_[p];
            auto& s = shadow_mb_.texts[ps.slot_idx];
            if (ps.role >= 1) {
                s.flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_FADE_HIDE;
                if (glide_up) {
                    s.y = std::min(ps.target_y - 56.0f, -48.0f);
                    ps.target_y = s.y;
                }
                s.alpha = 0.0f;
                s.anim_dur_ms = kLyricScrollMs;
                s.anim_seq = ++ps.anim_seq;
                ps.role = 0;
                ps.target_a = 0.0f;
                ps.free_after_ms = now + kLyricScrollMs + 80u;
                dirty_ = true;
            } else {
                ps.role = -1;
                ps.track_id = 0;
                ps.cue_idx = static_cast<size_t>(-1);
                s.flags = 0;
                dirty_ = true;
            }
        };

        const float ls = cfg_.lyrics_font_scale;
        const int p_zh = scale_sz(27, ls), p_en = scale_sz(20, ls);
        const int c_zh = scale_sz(35, ls), c_en = scale_sz(26, ls);
        const int n_zh = scale_sz(30, ls), n_en = scale_sz(22, ls);

        const std::string p_en_txt = cfg_.lyrics_bilingual ? prev_c.en : std::string{};
        const std::string c_en_txt = cfg_.lyrics_bilingual ? cur_c.en  : std::string{};
        const std::string n_en_txt = cfg_.lyrics_bilingual ? nxt_c.en  : std::string{};

        // Calibrated initial heights (reusing live measured height if same cue already occupies role)
        const float est_prev_h = (slot_prev >= 0)
            ? ((pool_[slot_prev].role == 1 && pool_[slot_prev].cue_idx == prev_c.cue_idx && !pool_[slot_prev].last_html.empty())
               ? pool_[slot_prev].est_h
               : estimate_lyric_height(prev_c.zh, p_en_txt, p_zh, p_en, false))
            : 0.0f;
        const float est_cur_h = (slot_cur >= 0)
            ? ((pool_[slot_cur].role == 2 && pool_[slot_cur].cue_idx == cur_c.cue_idx && !pool_[slot_cur].last_html.empty())
               ? pool_[slot_cur].est_h
               : estimate_lyric_height(cur_c.zh, c_en_txt, c_zh, c_en, true))
            : 0.0f;
        const float est_cur_prim_h = (slot_cur >= 0)
            ? estimate_lyric_height(cur_c.zh, std::string{}, c_zh, c_en, true)
            : 0.0f;
        const float est_nxt_h = (slot_nxt >= 0)
            ? ((pool_[slot_nxt].role == 3 && pool_[slot_nxt].cue_idx == nxt_c.cue_idx && !pool_[slot_nxt].last_html.empty())
               ? pool_[slot_nxt].est_h
               : estimate_lyric_height(nxt_c.zh, n_en_txt, n_zh, n_en, false))
            : 0.0f;

        vicehud_lyric::LyricLayoutInput lin{};
        lin.font_scale = ls;
        lin.lyrics_y   = cfg_.lyrics_y;
        lin.has_prev   = (slot_prev >= 0);
        lin.has_cur    = (slot_cur >= 0);
        lin.has_nxt    = (slot_nxt >= 0);
        lin.prev_h     = est_prev_h;
        lin.cur_h      = est_cur_h;
        lin.cur_primary_only_h = est_cur_prim_h;
        lin.nxt_h      = est_nxt_h;
        lin.is_reflow  = false;

        const auto lay = vicehud_lyric::solve_lyric_vertical_layout(lin);

        if (slot_prev >= 0) {
            if (lay.show_prev) {
                configure_role(slot_prev, 1, prev_c, p_en_txt, p_zh, p_en, false, "#E2E8F0", "#94A3B8", lay.y_prev, 0.28f, 36.0f * ls);
            } else {
                retire_degraded_slot(slot_prev, true);
            }
        }
        if (slot_cur >= 0) {
            const std::string eff_c_en = lay.cur_drop_secondary ? std::string{} : c_en_txt;
            const int eff_c_zh = (lay.cur_scale_mul < 0.99f) ? scale_sz(c_zh, lay.cur_scale_mul) : c_zh;
            const int eff_c_en_sz = (lay.cur_scale_mul < 0.99f) ? scale_sz(c_en, lay.cur_scale_mul) : c_en;
            LyricCueInput eff_cur_c = cur_c;
            if (lay.cur_requires_truncate) {
                eff_cur_c.zh = vicehud_lyric::truncate_text_to_fit_height(cur_c.zh, eff_c_zh, true, lay.clip_h, kLyrW);
            }
            configure_role(slot_cur, 2, eff_cur_c, eff_c_en, eff_c_zh, eff_c_en_sz, true, "#FFFFFF", "#CBD5E1", lay.y_cur, 1.00f, 44.0f * ls);
        }
        if (slot_nxt >= 0) {
            if (lay.show_nxt) {
                configure_role(slot_nxt, 3, nxt_c, n_en_txt, n_zh, n_en, false, "#E2E8F0", "#CBD5E1", lay.y_nxt, 0.65f, 54.0f * ls);
            } else {
                retire_degraded_slot(slot_nxt, false);
            }
        }
    }

    void sync(uint64_t now, bool hide_now) {
        if (!installed || menu_mode_) return;

        // Read back Scaleform textHeight for newly measured slots (zero IPC once settled)
        poll_measured_heights(now);

        // Expire old police entries
        for (auto it = entries_.begin(); it != entries_.end();) {
            if (now >= it->expire_ms) {
                it = entries_.erase(it);
                dirty_ = true;
            } else {
                ++it;
            }
        }

        // Auto-fade song banner after initial hold (skipped when always-keep is active)
        if (banner_visible_ && !cfg_.lyrics_station_keep && banner_hide_at_ms_ != 0 && now >= banner_hide_at_ms_) {
            hide_banner_smooth(500u);
        }

        // Update Tactical Status Pill (slot 9): expiration, breathing pulse, and post-fade cleanup
        if (tactical_visible_) {
            if (now >= tactical_expire_ms_) {
                auto& s = shadow_mb_.texts[kTacticalSlot];
                s.flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP | VH_TF_FADE_HIDE;
                s.alpha = 0.0f;
                s.anim_dur_ms = cfg_.reduced_motion ? 180u : kPoliceFadeMs;
                s.anim_seq++;
                tactical_visible_ = false;
                tactical_breathing_ = false;
                tactical_fade_until_ms_ = now + s.anim_dur_ms + 80u;
                dirty_ = true;
            } else if (tactical_breathing_ && now >= tactical_breath_next_ms_) {
                tactical_breath_high_ = !tactical_breath_high_;
                tactical_breath_next_ms_ = now + 750ULL;
                auto& s = shadow_mb_.texts[kTacticalSlot];
                s.flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP;
                s.alpha = tactical_breath_high_ ? 0.96f : 0.46f;
                s.anim_dur_ms = 700u;
                s.anim_seq++;
                dirty_ = true;
            }
        } else if (tactical_fade_until_ms_ != 0 && now >= tactical_fade_until_ms_) {
            shadow_mb_.texts[kTacticalSlot].flags = 0;
            tactical_html_.clear();
            tactical_fade_until_ms_ = 0;
            dirty_ = true;
        }

        // Sync police strips into slots 0..2 (Basic instant vs Tactical slide-in / push-down / 400ms fade-out)
        constexpr float kRowAlphas[3] = {1.0f, 0.84f, 0.66f};
        constexpr float kBgScales[3]  = {1.0f, 0.78f, 0.56f};
        constexpr const char* kTextColors[3] = {"#FFFFFF", "#E5E7EB", "#CBD5E1"};
        const auto eff_dlg = cfg_.effective_dialogue(installed, build_supports_dialogue_backdrop());
        const bool tac_anim = (cfg_.police_tactical && !cfg_.reduced_motion);
        const int pol_sz = scale_sz(29, cfg_.police_font_scale);
        const float pol_w = police_strip_w();
        float pol_y = cfg_.police_y;
        for (int i = 0; i < 3; ++i) {
            auto& s = shadow_mb_.texts[i];
            if (static_cast<size_t>(i) < entries_.size()) {
                const auto& e = entries_[i];
                bool uid_changed = (police_slot_uid_[i] != e.uid);
                bool was_fading  = (police_fade_until_[i] != 0);
                police_fade_until_[i] = 0;
                int pol_en_sz = std::max(18, scale_sz(22, cfg_.police_font_scale));
                const std::string& cur_tag = resolve_police_role_tag(e.role_kind, e.custom_tag, g_lang);
                const bool pol_orig_safe = !e.en.empty() && is_scaleform_safe_text(e.en, g_game_script_locale);
                const auto ptxt = vicehud_dialogue::resolve_dialogue_text(eff_dlg.lang_mode, e.text, e.en, pol_orig_safe);
                auto built = ptxt.skip
                    ? vicehud_html::RenderedParts{}
                    : vicehud_html::build_tagged_bilingual_html(
                          "left", cur_tag, e.tag_hex, pol_sz, kTextColors[i], ptxt.primary,
                          pol_en_sz, "#CBD5E1", ptxt.secondary, ptxt.want_bilingual, VH_HTML_CAP - 1, g_game_script_locale);
                if (!built.html.empty() && built.html != police_last_html_[i]) {
                    copy_cstr(s.html, sizeof(s.html), built.html);
                    s.html_seq++;
                    police_last_html_[i] = built.html;
                    police_h_[i] = estimate_police_height(cur_tag, built.kept_text, built.kept_en) * cfg_.police_font_scale;
                    dirty_ = true;
                }
                if (uid_changed || was_fading || std::fabs(s.y - pol_y) > 1.0f ||
                    std::fabs(s.x - cfg_.police_x) > 1.0f || std::fabs(s.w - pol_w) > 1.0f ||
                    std::fabs(s.bg_alpha - cfg_.police_bg_alpha * kBgScales[i]) > 0.01f ||
                    !(s.flags & VH_TF_VISIBLE) || s.bar_rgb != e.bar_rgb) {
                    bool slide_in = tac_anim && (i == 0) && uid_changed;
                    s.flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP | (slide_in ? VH_TF_FROM_EXPLICIT : 0u);
                    s.x = cfg_.police_x;
                    s.y = pol_y;
                    s.w = pol_w;
                    s.alpha = kRowAlphas[i];
                    s.from_x = slide_in ? (cfg_.police_x - 44.0f) : cfg_.police_x;
                    s.from_y = slide_in ? pol_y : s.y;
                    s.from_alpha = slide_in ? 0.0f : kRowAlphas[i];
                    s.bg_alpha = cfg_.police_bg_alpha * kBgScales[i];
                    s.bar_alpha = 0.92f;
                    s.bar_rgb = e.bar_rgb;
                    s.anim_dur_ms = tac_anim ? kPoliceSlideMs : 0u;
                    s.anim_seq++;
                    police_slot_uid_[i] = e.uid;
                    dirty_ = true;
                }
                pol_y += police_h_[i] + 24.0f * cfg_.police_font_scale;
            } else if (police_fade_until_[i] != 0) {
                if (now >= police_fade_until_[i]) {
                    s.flags = 0;
                    police_last_html_[i].clear();
                    police_slot_uid_[i] = 0;
                    police_fade_until_[i] = 0;
                    dirty_ = true;
                }
            } else if (s.flags & VH_TF_VISIBLE) {
                if (tac_anim) {
                    s.flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP | VH_TF_FADE_HIDE;
                    s.alpha = 0.0f;
                    s.anim_dur_ms = kPoliceFadeMs;
                    s.anim_seq++;
                    police_fade_until_[i] = now + kPoliceFadeMs + 80u;
                } else {
                    s.flags = 0;
                    police_last_html_[i].clear();
                    police_slot_uid_[i] = 0;
                }
                dirty_ = true;
            }
        }

        // Auto-expire unified 4K standalone dialogue bar slots 12..13
        if (is_dialogue_bar_visible() && bil_expire_ms_ != 0 && now >= bil_expire_ms_) {
            clear_dialogue_bar(now, false);
        }
        for (int i = 0; i < 2; ++i) {
            if (bil_fade_until_ms_[i] != 0 && now >= bil_fade_until_ms_[i]) {
                shadow_mb_.texts[kBilSlots[i]].flags = 0;
                dlg_bar_.slots[i].reset();
                bil_fade_until_ms_[i] = 0;
                dirty_ = true;
            }
        }

        pthread_mutex_lock(&mb_mtx_);
        bool any_panel = !entries_.empty() || banner_visible_ || tactical_visible_ || (tactical_fade_until_ms_ != 0) ||
                         dlg_bar_.any_visible() ||
                         (bil_fade_until_ms_[0] != 0) || (bil_fade_until_ms_[1] != 0) ||
                         npc_heads_[0].visible || npc_heads_[1].visible;
        if (!any_panel) {
            for (int i = 0; i < 3; ++i) {
                if (police_fade_until_[i] != 0) { any_panel = true; break; }
            }
        }
        if (!any_panel) {
            for (int p = 0; p < 5; ++p) {
                if (pool_[p].role >= 0) { any_panel = true; break; }
            }
        }
        bool want_master = (cfg_.enabled && !hide_now && any_panel);
        if (!dirty_ && want_master == cur_master_vis_) {
            pthread_mutex_unlock(&mb_mtx_);
            return;
        }

        shadow_mb_.master_visible = want_master ? 1u : 0u;
        if (!want_master) {
            uint32_t z = 0;
            const uint32_t next_rev = rev_ + 1u;
            if (mem_.put(kCardMboxAddr + offsetof(VhMailbox, master_visible), z) &&
                mem_.put(kCardMboxAddr + offsetof(VhMailbox, revision), next_rev)) {
                rev_ = next_rev;
                last_flushed_mb_.master_visible = 0u;
                cur_master_vis_ = false;
                dirty_ = false;
            } else {
                have_last_flushed_ = false;
                dirty_ = true;
            }
            pthread_mutex_unlock(&mb_mtx_);
            return;
        }

        // Flush only changed payload-owned fields (strictly preserving stub-written measured_seq/w/h), then bump revision!
        const uint32_t next_rev = rev_ + 1u;
        if (flush_shadow_mailbox() &&
            mem_.put(kCardMboxAddr + offsetof(VhMailbox, revision), next_rev)) {
            rev_ = next_rev;
            cur_master_vis_ = true;
            dirty_ = false;
        } else {
            have_last_flushed_ = false;
            dirty_ = true;
        }
        pthread_mutex_unlock(&mb_mtx_);
    }

    bool is_menu_mode() const { return menu_mode_; }

    struct FastHeadMove {
        bool valid = false;
        uint64_t expected_gen = 0;
        float x = 0.0f;
        float y = 0.0f;
        float box_w = 0.0f;
        float alpha = 1.0f;
    };

    void clear_npc_heads() {
        pthread_mutex_lock(&mb_mtx_);
        if (!installed || menu_mode_) {
            pthread_mutex_unlock(&mb_mtx_);
            return;
        }
        for (int hs = 0; hs < 2; ++hs) {
            auto& st = npc_heads_[hs];
            auto& s = shadow_mb_.texts[kNpcHeadSlots[hs]];
            if (st.visible || (s.flags & VH_TF_VISIBLE)) {
                s.flags = 0;
                st.reset();
                dirty_ = true;
            }
        }
        pthread_mutex_unlock(&mb_mtx_);
    }

    uint64_t update_npc_head(int hs, const vicehud::npc::Decision* dec, const char* speaker_dot_hex = nullptr) {
        if (hs < 0 || hs >= 2) return 0;
        pthread_mutex_lock(&mb_mtx_);
        if (!installed || menu_mode_) {
            pthread_mutex_unlock(&mb_mtx_);
            return 0;
        }
        auto& st = npc_heads_[hs];
        auto& s = shadow_mb_.texts[kNpcHeadSlots[hs]];
        if (!dec || dec->route != vicehud::npc::Route::Head || dec->wrapped_text.empty()) {
            if (st.visible || (s.flags & VH_TF_VISIBLE)) {
                s.flags = 0;
                st.reset();
                dirty_ = true;
            }
            pthread_mutex_unlock(&mb_mtx_);
            return 0;
        }

        const bool same_cue = st.visible && (dec->key == st.cue_key);
        int sz = std::clamp(static_cast<int>(std::lround(dec->font_px)), 24, 96);
        // Lock font size per cue so walking never triggers mid-sentence Scaleform HTML re-layouts!
        if (same_cue && st.locked_sz > 0 && std::abs(sz - st.locked_sz) < 6) {
            sz = st.locked_sz;
        } else {
            st.locked_sz = sz;
        }

        int en_sz = std::max(18, static_cast<int>(std::lround(sz * 0.72f)));
        const auto head_lang = vicehud_dialogue::parse_lang_mode_lenient(cfg_.dialogue_lang_mode);
        auto built = vicehud_html::build_npc_head_html(
            dec->wrapped_text, dec->wrapped_sub_text, sz, en_sz,
            head_lang == vicehud_dialogue::DialogueLangMode::Bilingual, VH_HTML_CAP - 1,
            g_game_script_locale, speaker_dot_hex, g_lang.ascii_nav);
        const float want_w = std::clamp(std::ceil(dec->box_w + 64.0f), 160.0f, 1200.0f);
        const bool html_changed = (built.html != st.last_html) || (want_w > st.w + 8.0f);

        // If same cue is already visible and HTML unchanged, let the 60Hz HeadTracker own (x,y,alpha)
        // so slower main-thread audio ticks never snap the position backwards!
        if (same_cue && !html_changed) {
            uint64_t g = st.gen;
            pthread_mutex_unlock(&mb_mtx_);
            return g;
        }

        if (!same_cue) {
            ++st.gen;
        }
        st.cue_key = dec->key;
        if (html_changed) {
            st.w = want_w;
        }
        const float active_w = (st.w >= 160.0f) ? st.w : want_w;
        const float tx = std::round(dec->x + dec->box_w * 0.5f - active_w * 0.5f);
        const float ty = std::round(dec->y);
        const float ta = std::clamp(dec->alpha, 0.0f, 1.0f);

        s.bg_rect_idx = -1;
        s.bar_rect_idx = -1;
        s.shadow_dx = 3.0f;
        s.shadow_dy = 3.0f;
        s.shadow_alpha_mul = 0.90f;
        s.flags = VH_TF_VISIBLE | VH_TF_SHADOW;
        s.w = active_w;

        if (html_changed) {
            copy_cstr(s.html, sizeof(s.html), built.html);
            s.html_seq++;
            st.last_html = built.html;
            dirty_ = true;
        }
        s.x = tx;
        s.y = ty;
        s.alpha = ta;
        s.anim_dur_ms = 0u;
        s.anim_seq++;
        st.visible = true;
        dirty_ = true;
        uint64_t g = st.gen;
        pthread_mutex_unlock(&mb_mtx_);
        return g;
    }

    // Ultra-fast 60Hz batched partial mailbox patch for slots 10 & 11 (44 B per moved slot + 1 single rev bump!)
    bool fast_commit_npc_heads(const GameMem& fast_mem, const FastHeadMove moves[2]) {
        pthread_mutex_lock(&mb_mtx_);
        if (!installed || menu_mode_ || !cur_master_vis_) {
            pthread_mutex_unlock(&mb_mtx_);
            return false;
        }
        bool any_written = false;
        bool ok = true;
        constexpr size_t kPatchBytes = offsetof(VhTextSlot, alpha) + sizeof(float); // 44 B (flags..alpha)
        bool slot_moved[2] = {false, false};
        for (int hs = 0; hs < 2; ++hs) {
            if (!moves[hs].valid) continue;
            auto& st = npc_heads_[hs];
            if (!st.visible || st.w < 100.0f || st.gen != moves[hs].expected_gen) continue;
            auto& s = shadow_mb_.texts[kNpcHeadSlots[hs]];
            const float tx = std::round(moves[hs].x + moves[hs].box_w * 0.5f - st.w * 0.5f);
            const float ty = std::round(moves[hs].y);
            const float ta = std::clamp(moves[hs].alpha, 0.0f, 1.0f);
            if (std::fabs(s.x - tx) <= 0.5f && std::fabs(s.y - ty) <= 0.5f && std::fabs(s.alpha - ta) <= 0.01f) {
                continue;
            }
            s.x = tx;
            s.y = ty;
            s.alpha = ta;
            s.anim_dur_ms = 0u;
            s.anim_seq++;
            const uint64_t slot_addr = kCardMboxAddr + offsetof(VhMailbox, texts) +
                                       static_cast<uint64_t>(kNpcHeadSlots[hs]) * sizeof(VhTextSlot);
            if (!fast_mem.write(slot_addr, &s, kPatchBytes)) {
                ok = false;
                break;
            }
            slot_moved[hs] = true;
            any_written = true;
        }
        if (ok && any_written) {
            const uint32_t next_rev = rev_ + 1u;
            ok = fast_mem.put(kCardMboxAddr + offsetof(VhMailbox, revision), next_rev);
            if (ok) {
                rev_ = next_rev;
                if (have_last_flushed_) {
                    for (int hs = 0; hs < 2; ++hs) {
                        if (!slot_moved[hs]) continue;
                        const auto& s = shadow_mb_.texts[kNpcHeadSlots[hs]];
                        auto& lf = last_flushed_mb_.texts[kNpcHeadSlots[hs]];
                        lf.x = s.x; lf.y = s.y; lf.alpha = s.alpha;
                        lf.anim_dur_ms = s.anim_dur_ms; lf.anim_seq = s.anim_seq;
                    }
                }
            }
        }
        if (!ok) {
            have_last_flushed_ = false;
            dirty_ = true;
        }
        pthread_mutex_unlock(&mb_mtx_);
        return ok;
    }

    void fast_hide_npc_head(int hs, const GameMem& fast_mem, uint64_t expected_gen) {
        if (hs < 0 || hs >= 2) return;
        pthread_mutex_lock(&mb_mtx_);
        auto& st = npc_heads_[hs];
        if (!installed || menu_mode_ || !st.visible || st.gen != expected_gen) {
            pthread_mutex_unlock(&mb_mtx_);
            return;
        }
        auto& s = shadow_mb_.texts[kNpcHeadSlots[hs]];
        s.flags = 0;
        st.reset();
        const uint64_t slot_addr = kCardMboxAddr + offsetof(VhMailbox, texts) +
                                   static_cast<uint64_t>(kNpcHeadSlots[hs]) * sizeof(VhTextSlot);
        uint32_t z = 0;
        const uint32_t next_rev = rev_ + 1u;
        if (fast_mem.put(slot_addr + offsetof(VhTextSlot, flags), z) &&
            fast_mem.put(kCardMboxAddr + offsetof(VhMailbox, revision), next_rev)) {
            rev_ = next_rev;
            if (have_last_flushed_) last_flushed_mb_.texts[kNpcHeadSlots[hs]].flags = 0;
        } else {
            have_last_flushed_ = false;
            dirty_ = true;
        }
        pthread_mutex_unlock(&mb_mtx_);
    }

    std::vector<vicehud::npc::Rect> collect_obstacles() const {
        std::vector<vicehud::npc::Rect> obs;
        if (!installed || menu_mode_) return obs;
        obs.reserve(6);
        const float pol_w = police_strip_w();
        for (int i = 0; i < 3; ++i) {
            if (static_cast<size_t>(i) < entries_.size() || police_fade_until_[i] != 0) {
                const auto& s = shadow_mb_.texts[i];
                if (s.flags & VH_TF_VISIBLE) {
                    obs.push_back({s.x - 14.0f, s.y - 6.0f, pol_w + 32.0f, police_h_[i] + 18.0f});
                }
            }
        }
        if (tactical_visible_ || tactical_fade_until_ms_ != 0) {
            const auto& ts = shadow_mb_.texts[kTacticalSlot];
            if (ts.flags & VH_TF_VISIBLE) {
                obs.push_back({ts.x - 14.0f, ts.y - 6.0f, 520.0f, 58.0f});
            }
        }
        if (banner_visible_) {
            const auto& bs = shadow_mb_.texts[VH_BANNER_SLOT];
            if (bs.flags & VH_TF_VISIBLE) {
                obs.push_back({bs.x, bs.y, kLyrW, 96.0f});
            }
        }
        for (int p = 0; p < 5; ++p) {
            if (pool_[p].role >= 0) {
                obs.push_back({shadow_mb_.clip_x, shadow_mb_.clip_y, shadow_mb_.clip_w, shadow_mb_.clip_h});
                break;
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (dlg_bar_.slots[i].visible) {
                const auto& bs = shadow_mb_.texts[kBilSlots[i]];
                if (bs.flags & VH_TF_VISIBLE) {
                    obs.push_back({bs.x, bs.y, bs.w, dlg_bar_.slots[i].active_h + 12.0f});
                }
            }
        }
        return obs;
    }

    void enter_menu_mode(uint64_t now) {
        pthread_mutex_lock(&mb_mtx_);
        if (!installed || menu_mode_) {
            pthread_mutex_unlock(&mb_mtx_);
            return;
        }
        menu_mode_ = true;

        // First force a clean hide_all() in card_stub before switching rect ownership so no live
        // in-game police/dialogue/tactical backdrop rects can leak into menu mode.
        uint32_t z = 0;
        ++rev_;
        shadow_mb_.master_visible = 0u;
        mem_.put(kCardMboxAddr + offsetof(VhMailbox, master_visible), z);
        mem_.put(kCardMboxAddr + offsetof(VhMailbox, revision), rev_);
        for (int i = 0; i < 60; ++i) {
            uint32_t app = 0;
            if (mem_.get(kCardMboxAddr + offsetof(VhMailbox, applied_rev), app) && app == rev_) break;
            usleep(5000);
        }
        cur_master_vis_ = false;

        npc_heads_[0].reset();
        npc_heads_[1].reset();
        dlg_bar_.reset_all();
        bil_fade_until_ms_[0] = bil_fade_until_ms_[1] = 0;
        bil_expire_ms_ = 0;
        bil_bg_sig_last_ = -1.0f;
        for (auto& s : menu_last_html_) s.clear();

        // Pick fresh preview samples (prefer real captured lines; fall back to language-matched pools)
        menu_line_police_ = recent_police_.empty() ? -1 : static_cast<int>(rnd() % recent_police_.size());
        if (recent_npc_.empty()) {
            menu_line_npc_ = -1;
            menu_line_npc2_ = -1;
        } else {
            menu_line_npc_ = static_cast<int>(rnd() % recent_npc_.size());
            menu_line_npc2_ = (recent_npc_.size() >= 2u)
                ? static_cast<int>((static_cast<size_t>(menu_line_npc_) + 1u) % recent_npc_.size())
                : -1;
        }
        fb_police_ = static_cast<int>(rnd() % kFallbackCount);
        fb_npc_ = static_cast<int>(rnd() % kFallbackCount);
        fb_npc2_ = (fb_npc_ + 1) % kFallbackCount;
        pill_sample_idx_ = 0;
        pill_sample_next_ms_ = now + 2800ULL;

        // Detach rects 1,2,4,5,6,7 from text slots 1,2,9 so menu can drive them as card chrome rects.
        // Slot 0 keeps rects 0 & 3 (Police Card preview); Slot 14 keeps rects 10 & 11 (Tactical Pill preview);
        // Slots 12..13 keep rects 8 & 9 (Dialogue Bar tight backdrop on 01.003.001+).
        const bool supports_bg = build_supports_dialogue_backdrop();
        shadow_mb_.texts[0].bg_rect_idx = 0; shadow_mb_.texts[0].bar_rect_idx = 3;
        shadow_mb_.texts[1].bg_rect_idx = -1; shadow_mb_.texts[1].bar_rect_idx = -1;
        shadow_mb_.texts[2].bg_rect_idx = -1; shadow_mb_.texts[2].bar_rect_idx = -1;
        shadow_mb_.texts[kTacticalSlot].bg_rect_idx = -1; shadow_mb_.texts[kTacticalSlot].bar_rect_idx = -1;
        shadow_mb_.texts[VH_BILINGUAL_SLOT].bg_rect_idx  = supports_bg ? static_cast<int16_t>(kBilBgRect[0]) : -1;
        shadow_mb_.texts[VH_BILINGUAL_SLOT].bar_rect_idx = -1;
        shadow_mb_.texts[VH_BILINGUAL_SLOT2].bg_rect_idx  = supports_bg ? static_cast<int16_t>(kBilBgRect[1]) : -1;
        shadow_mb_.texts[VH_BILINGUAL_SLOT2].bar_rect_idx = -1;
        shadow_mb_.texts[VH_PILL_SLOT].bg_rect_idx = 10;
        shadow_mb_.texts[VH_PILL_SLOT].bar_rect_idx = 11;
        for (int r : {1, 2, 4, 5, 6, 7,
                      VH_MENU_RECT_FOCUS_BG, VH_MENU_RECT_FOCUS_BAR,
                      VH_MENU_RECT_HDR_DIV, VH_MENU_RECT_SCROLL_THB}) {
            shadow_mb_.rects[r].flags = 0;
        }
        shadow_mb_.rects[0].flags  = VH_RF_OWNED_BY_TEXT;
        shadow_mb_.rects[3].flags  = VH_RF_OWNED_BY_TEXT;
        shadow_mb_.rects[8].flags  = supports_bg ? VH_RF_OWNED_BY_TEXT : 0u;
        shadow_mb_.rects[9].flags  = supports_bg ? VH_RF_OWNED_BY_TEXT : 0u;
        shadow_mb_.rects[10].flags = VH_RF_OWNED_BY_TEXT;
        shadow_mb_.rects[11].flags = VH_RF_OWNED_BY_TEXT;
        menu_cal_.reset(vicehud_bar::parse_menu_size_lenient(cfg_.menu_size), g_lang.wide_menu);
        menu_avoid_state_.reset();
        menu_anim_tracker_.reset();
        // Clear all slots initially so no stale in-game widgets carry into menu mode
        for (int sl = 0; sl < VH_MAX_TEXTS; ++sl) {
            shadow_mb_.texts[sl].flags = 0;
        }
        dlg_bar_.reset_all();
        have_last_flushed_ = false;
        pthread_mutex_unlock(&mb_mtx_);
    }

    bool needs_preview_tick(uint64_t now) const {
        return installed && menu_mode_ && cfg_.enabled && cfg_.police_tactical &&
               last_menu_show_pol_prev_ && now >= pill_sample_next_ms_;
    }

    void advance_preview_pill(uint64_t now) {
        pill_sample_idx_ = (pill_sample_idx_ + 1) % 6;
        pill_sample_next_ms_ = now + 2800ULL;
    }

    // Multi-block, wrap-resistant live Scaleform menu row height self-calibration (R1 P1-03 + P2-01 + R3-P2-01):
    // polls all eligible 2-row non-peek menu blocks, clears stale probes if html_seq advanced before measurement,
    // rejects wrapped 4-line blocks without finalizing, waits bounded time for remaining active probes before
    // finalizing, and takes the median across clean blocks.
    bool poll_menu_calibration(uint64_t now) {
        if (!installed || !menu_mode_ || menu_cal_.finalized) {
            return false;
        }
        bool updated = false;
        for (int blk = 0; blk < vicehud_bar::MenuLineHeightCalibrator::kMaxProbes; ++blk) {
            const auto probe = menu_cal_.probes[blk];
            if (!probe.active || probe.slot_id < 0 || probe.slot_id >= VH_MAX_TEXTS) continue;
            auto& s = shadow_mb_.texts[probe.slot_id];
            if (!(s.flags & VH_TF_VISIBLE) || s.html_seq != probe.html_seq) {
                // Slot changed or hid before Scaleform returned measured_seq -> drop stale probe cleanly!
                menu_cal_.invalidate_probe(blk);
                continue;
            }
            uint64_t base = kCardMboxAddr + offsetof(VhMailbox, texts) +
                            static_cast<uint64_t>(probe.slot_id) * sizeof(VhTextSlot);
            uint32_t mseq = 0;
            float mh = 0.0f;
            if (!mem_.get(base + offsetof(VhTextSlot, measured_seq), mseq) || mseq != probe.html_seq) {
                continue;
            }
            if (!mem_.get(base + offsetof(VhTextSlot, measured_h), mh)) {
                continue;
            }
            s.measured_seq = mseq;
            s.measured_h = mh;
            const bool prev_fin = menu_cal_.finalized;
            const int prev_cnt = menu_cal_.sample_count;
            if (menu_cal_.on_measurement(blk, mseq, mh, now)) {
                updated = true;
            }
            if (!prev_fin && menu_cal_.finalized) {
                logf("NativeMenu: calibrated line_h=%.2f (preset=%d wide=%d blk=%d mh=%.1f samples=%d)",
                     menu_cal_.line_h, static_cast<int>(menu_cal_.preset), menu_cal_.wide_menu ? 1 : 0,
                     blk, mh, menu_cal_.sample_count);
            } else if (prev_cnt == 0 && menu_cal_.sample_count == 0 && mh > 0.0f) {
                logf("NativeMenu: rejected out-of-band probe mh=%.1f (cand=%.2f preset=%d wide=%d blk=%d)",
                     mh, mh / 3.0f, static_cast<int>(menu_cal_.preset), menu_cal_.wide_menu ? 1 : 0, blk);
            }
        }
        if (menu_cal_.tick_pending_wait(now)) {
            updated = true;
        }
        return updated;
    }

    void render_menu_frame(const vicehud_menu::MenuRenderState& ms, uint64_t now) {
        if (!installed || !menu_mode_) return;

        // 0. Sync lyric_clip viewport immediately so right-side preview tracks live X/Y/scale!
        float clip_h = vicehud_lyric::compute_clip_height(cfg_.lyrics_font_scale, cfg_.lyrics_y);
        if (std::fabs(shadow_mb_.clip_x - cfg_.lyrics_x) > 0.5f ||
            std::fabs(shadow_mb_.clip_y - cfg_.lyrics_y) > 0.5f ||
            std::fabs(shadow_mb_.clip_h - clip_h) > 0.5f) {
            shadow_mb_.clip_x = cfg_.lyrics_x;
            shadow_mb_.clip_y = cfg_.lyrics_y;
            shadow_mb_.clip_h = clip_h;
            shadow_mb_.clip_seq = shadow_mb_.clip_seq + 1u;
        }

        auto set_rect = [&](int idx, uint32_t rgb, float x, float y, float w, float h, float a) {
            auto& r = shadow_mb_.rects[idx];
            r.flags = VH_RF_VISIBLE;
            r.rgb = rgb;
            r.x = x; r.y = y; r.w = w; r.h = h;
            r.alpha = a;
            r.anim_dur_ms = 0;
            r.anim_seq++;
        };
        auto set_txt = [&](int idx, const std::string& html, float x, float y, float w, float a, uint32_t extra_flags) {
            auto& s = shadow_mb_.texts[idx];
            if (html != menu_last_html_[idx]) {
                copy_cstr(s.html, sizeof(s.html), html);
                s.html_seq++;
                menu_last_html_[idx] = html;
            }
            s.flags = VH_TF_VISIBLE | extra_flags;
            s.x = x; s.y = y; s.w = w;
            s.alpha = a;
            s.anim_dur_ms = 0;
            s.anim_seq++;
        };

        const bool supports_bg = build_supports_dialogue_backdrop();
        const auto eff_real = cfg_.effective_dialogue(true, supports_bg);
        const bool in_dlg_submenu = (ms.submenu == vicehud_menu::kSubmenuDialogue);
        const auto prev_pol = vicehud_bar::resolve_menu_preview_policy(
            ms.tab, ms.submenu, cfg_.enabled, cfg_.lyrics_enabled, eff_real.use_standalone_bar());
        const bool show_dlg_prev = prev_pol.want_dialogue;
        auto prev_eff = eff_real;
        if (in_dlg_submenu && !eff_real.use_standalone_bar()) {
            // Live preview inside Dialogue Submenu even while renderer=native (never mutates cfg_!)
            vicehud_dialogue::DialoguePolicyInput pin{};
            pin.renderer_str      = "custom";
            pin.lang_mode_str     = cfg_.dialogue_lang_mode;
            pin.pos_preset_str    = cfg_.dialogue_pos_preset;
            pin.bar_y             = cfg_.dialogue_bar_y;
            pin.story_policy_str  = cfg_.dialogue_story_policy;
            pin.bg_enabled        = cfg_.bilingual_bg;
            pin.bg_alpha          = cfg_.bilingual_bg_alpha;
            pin.anim_enabled      = cfg_.bilingual_anim;
            pin.reduced_motion    = cfg_.reduced_motion;
            pin.card_installed    = true;
            pin.supports_backdrop = supports_bg;
            prev_eff = vicehud_dialogue::resolve_effective_dialogue(pin);
        }

        // 1. Render Standalone Dialogue Bar 2-Line Live Preview FIRST (slots 12..13, rects 8..9) so menu card
        //    can compute exact vertical preview bounds and avoid any overlap across the full custom Y [120..2145] range (R2 P1-03).
        vicehud_bar::DialoguePreviewBounds dlg_prev_bounds{};
        if (show_dlg_prev) {
            std::vector<BilBottomLine> prev_items;
            prev_items.reserve(2);
            if (menu_line_npc_ >= 0 && static_cast<size_t>(menu_line_npc_) < recent_npc_.size()) {
                const auto& r1 = recent_npc_[static_cast<size_t>(menu_line_npc_)];
                prev_items.push_back({g_lang.tag_npc, "#86EFAC", r1.zh, r1.en, r1.cached_h});
                if (menu_line_npc2_ >= 0 && static_cast<size_t>(menu_line_npc2_) < recent_npc_.size()) {
                    const auto& r2 = recent_npc_[static_cast<size_t>(menu_line_npc2_)];
                    prev_items.push_back({g_lang.tag_radio, "#FCD34D", r2.zh, r2.en, r2.cached_h});
                } else {
                    const auto p2 = vicehud_bar::resolve_fallback_preview_pair(
                        g_lang.custom_loaded, g_lang.active_code,
                        kFbNpcHans[fb_npc2_], kFbNpcHant[fb_npc2_], kFbNpcEn[fb_npc2_],
                        g_lang.prev_bil_line2, vicehud_bar::kCanonicalPrevBil2En);
                    prev_items.push_back({g_lang.tag_radio, "#FCD34D", p2.primary, p2.en, {}});
                }
            } else {
                const auto p1 = vicehud_bar::resolve_fallback_preview_pair(
                    g_lang.custom_loaded, g_lang.active_code,
                    kFbNpcHans[fb_npc_], kFbNpcHant[fb_npc_], kFbNpcEn[fb_npc_],
                    g_lang.prev_bil_line, vicehud_bar::kCanonicalPrevBil1En);
                const auto p2 = vicehud_bar::resolve_fallback_preview_pair(
                    g_lang.custom_loaded, g_lang.active_code,
                    kFbNpcHans[fb_npc2_], kFbNpcHant[fb_npc2_], kFbNpcEn[fb_npc2_],
                    g_lang.prev_bil_line2, vicehud_bar::kCanonicalPrevBil2En);
                prev_items.push_back({g_lang.tag_npc, "#86EFAC", p1.primary, p1.en, {}});
                prev_items.push_back({g_lang.tag_radio, "#FCD34D", p2.primary, p2.en, {}});
            }
            set_dialogue_bar(prev_items, 60000u, now, &prev_eff);
            const bool pvis[2] = {dlg_bar_.slots[0].visible, dlg_bar_.slots[1].visible};
            const float phs[2] = {dlg_bar_.slots[0].active_h, dlg_bar_.slots[1].active_h};
            const auto play_dlg = vicehud_bar::solve_dialogue_bar_layout(
                prev_eff.effective_anchor, prev_eff.effective_y,
                cfg_.bilingual_font_scale, cfg_.bilingual_line_gap, pvis, phs);
            dlg_prev_bounds = vicehud_bar::compute_dialogue_preview_bounds(
                play_dlg, pvis, phs, prev_eff.backdrop_effective);
        } else {
            shadow_mb_.texts[VH_BILINGUAL_SLOT].flags = 0;
            shadow_mb_.texts[VH_BILINGUAL_SLOT2].flags = 0;
            dlg_bar_.reset_all();
        }

        // 2. Center Native 4K Adaptive Menu Card (R4 centered at (1920, 1080) + R5 edit-focus temporary avoidance + v0.14.0 size presets)
        const auto size_preset = vicehud_bar::parse_menu_size_lenient(cfg_.menu_size);
        const auto sm = vicehud_bar::get_menu_size_metrics(size_preset);
        if (size_preset != menu_cal_.preset || g_lang.wide_menu != menu_cal_.wide_menu || menu_cal_.line_h <= 10.0f) {
            menu_cal_.reset(size_preset, g_lang.wide_menu);
        }
        const bool want_pol_prev = prev_pol.want_police;
        const bool want_lyr_prev = prev_pol.want_lyrics;
        const auto edit_focus = vicehud_bar::resolve_menu_edit_focus(ms.tab, ms.submenu);
        if (menu_anim_tracker_.valid &&
            (menu_anim_tracker_.last_tab != ms.tab || menu_anim_tracker_.last_submenu != ms.submenu)) {
            menu_avoid_state_.reset();
        }
        const auto mg = vicehud_bar::compute_menu_card_geometry(
            g_lang.wide_menu, cfg_.police_x, police_strip_w(), cfg_.lyrics_x,
            ms.visible_count, ms.has_peek_next, show_dlg_prev, prev_eff.effective_anchor,
            dlg_prev_bounds, want_pol_prev, want_lyr_prev, ms.tab, edit_focus, size_preset,
            &menu_avoid_state_);
        // Hide colliding auxiliary dialogue preview on Level-1 pages cleanly before mailbox flush (R5 R4-P1-02)
        if (show_dlg_prev && !mg.show_dialogue_preview) {
            shadow_mb_.texts[VH_BILINGUAL_SLOT].flags = 0;
            shadow_mb_.texts[VH_BILINGUAL_SLOT2].flags = 0;
            dlg_bar_.reset_all();
        }
        last_menu_show_pol_prev_ = (want_pol_prev && mg.show_police_preview);
        const auto win = vicehud_bar::slice_menu_window(
            ms.row, ms.total_rows, ms.scroll, ms.visible_count, mg.max_visible_rows);
        const float footer_y = mg.y + mg.h - mg.footer_h;
        set_rect(1, 0x0C1520u, mg.x, mg.y, mg.w, mg.h, 0.93f);                           // Main panel (#0C1520)
        set_rect(2, 0x14202Eu, mg.x, mg.y, mg.w, mg.header_h, 0.96f);                    // Header band (#14202E)
        set_rect(4, 0x56E1D4u, mg.x, mg.y, mg.w, 5.0f, 0.98f);                           // Top brand cyan stripe (#56E1D4)
        set_rect(VH_MENU_RECT_HDR_DIV, 0x243447u, mg.x, mg.y + mg.header_h, mg.w, 2.0f, 0.88f); // Header bottom divider
        set_rect(5, 0x14202Eu, mg.x, footer_y, mg.w, mg.footer_h, 0.96f);                // Footer band (#14202E)
        set_rect(7, 0x243447u, mg.x, footer_y - 2.0f, mg.w, 2.0f, 0.88f);                // Footer top divider

        // Right-edge Scrollbar Track (rect 6) + Proportional Thumb (rect 15, z-order 15 > 6!) when page exceeds window
        const bool has_scrollbar = (ms.total_rows > win.visible_count && win.visible_count > 0);
        if (has_scrollbar) {
            const float track_y = mg.y + mg.rows_y_off;
            const float track_h = std::max(80.0f, footer_y - track_y - 16.0f);
            float thumb_h = track_h * static_cast<float>(win.visible_count) / static_cast<float>(ms.total_rows);
            float max_scroll = static_cast<float>(ms.total_rows - win.visible_count);
            float thumb_y = track_y + (track_h - thumb_h) * (static_cast<float>(win.scroll) / max_scroll);
            set_rect(6, 0x1B2B3Cu, mg.x + mg.w - 20.0f, track_y, 6.0f, track_h, 0.72f);
            set_rect(VH_MENU_RECT_SCROLL_THB, 0x56E1D4u, mg.x + mg.w - 20.0f, thumb_y, 6.0f, thumb_h, 0.92f);
        } else {
            shadow_mb_.rects[6].flags = 0;
            shadow_mb_.rects[VH_MENU_RECT_SCROLL_THB].flags = 0;
        }

        // Full-row focus highlight plate (rect 12) + 6px left cyan indicator bar (rect 13)
        // with smooth 95 ms EaseOutCubic glide on same-page cursor move & 110 ms page transition (0 ms under reduced_motion).
        const auto fr = vicehud_bar::compute_menu_focus_rect(
            mg, ms.row - win.scroll, win.visible_count, menu_cal_.line_h, size_preset, has_scrollbar, g_lang.wide_menu);
        const auto anim = vicehud_bar::plan_menu_frame_animation(
            menu_anim_tracker_, ms.tab, ms.submenu, ms.row, win.scroll,
            mg.x, mg.y, fr.valid, fr.bg_y, cfg_.reduced_motion);
        auto set_focus_rect = [&](int idx, uint32_t rgb, float x, float y, float w, float h, float a) {
            auto& r = shadow_mb_.rects[idx];
            const bool geom_changed = !(r.flags & VH_RF_VISIBLE) ||
                                      r.rgb != rgb ||
                                      std::fabs(r.x - x) > 0.5f || std::fabs(r.y - y) > 0.5f ||
                                      std::fabs(r.w - w) > 0.5f || std::fabs(r.h - h) > 0.5f ||
                                      std::fabs(r.alpha - a) > 0.01f;
            // R1 P2-04: When reduced_motion is toggled on while a 95 ms focus glide is still in flight,
            // force an immediate anim_dur_ms=0 + anim_seq++ snap even if target geometry didn't change!
            const bool need_stop_anim = (anim.force_snap_focus || (cfg_.reduced_motion && r.anim_dur_ms != 0u));
            if (!geom_changed && !anim.glide_focus && !need_stop_anim) return;
            r.flags = VH_RF_VISIBLE; // Intentionally omit VH_RF_FROM_EXPLICIT so card_stub continues smoothly from live cur_y during rapid D-Pad repeat
            r.rgb = rgb;
            r.x = x; r.y = y; r.w = w; r.h = h;
            r.alpha = a;
            if (anim.glide_focus) {
                r.from_x = x;
                r.from_y = anim.focus_from_y; // Fallback start position only when rect was not yet visible
                r.from_alpha = a;
                r.anim_dur_ms = anim.focus_dur_ms;
            } else {
                r.anim_dur_ms = 0;
            }
            r.anim_seq++;
        };
        if (fr.valid) {
            set_focus_rect(VH_MENU_RECT_FOCUS_BG,  0x17424Bu, fr.bg_x,  fr.bg_y,  fr.bg_w,  fr.bg_h,  0.86f);
            set_focus_rect(VH_MENU_RECT_FOCUS_BAR, 0x56E1D4u, fr.bar_x, fr.bar_y, fr.bar_w, fr.bar_h, 0.98f);
        } else {
            shadow_mb_.rects[VH_MENU_RECT_FOCUS_BG].flags = 0;
            shadow_mb_.rects[VH_MENU_RECT_FOCUS_BAR].flags = 0;
        }

        // 3. Level-1 vs Level-2 Mutually Exclusive Header (text slot 10, strictly <= VH_HTML_CAP - 1; R4 Section 4)
        std::string hdr = in_dlg_submenu
            ? vicehud_html::build_menu_submenu_header_html(
                  ms.submenu_parent ? ms.submenu_parent : "",
                  ms.submenu_title ? ms.submenu_title : "",
                  ms.submenu_status,
                  ms.row + 1, ms.total_rows, win.items_above, win.items_below,
                  VH_HTML_CAP - 1, g_lang.ascii_nav, sm.hdr_title_sz, sm.hdr_sub_sz)
            : vicehud_html::build_menu_header_html(
                  "v0.14.0", g_lang.menu_title_sub, ms.row + 1, ms.total_rows,
                  win.items_above, win.items_below, ms.tab, ms.tab_names,
                  VH_HTML_CAP - 1, g_lang.ascii_nav, sm.hdr_title_sz, sm.hdr_sub_sz, sm.hdr_tab_sz);
        set_txt(10, hdr, mg.x + 36.0f, mg.y + 18.0f, mg.w - 72.0f, 1.0f, 0u);

        // 4. Menu Rows (up to 10 rows across 5 dedicated root text slots: {1, 2, 11, 15, 16}; uniform font size -> zero jump)
        const int row_sz = g_lang.wide_menu ? sm.row_sz_wide : sm.row_sz_normal;
        for (int blk = 0; blk < 5; ++blk) {
            const int slot_id = vicehud_bar::kMenuRowSlots[blk];
            int r0 = blk * 2;
            if (blk >= mg.blocks_used || r0 >= win.visible_count) {
                shadow_mb_.texts[slot_id].flags = 0;
                menu_cal_.register_block(blk, slot_id, 0u, false, 0u);
                continue;
            }
            const bool has_peek = mg.allow_peek && (blk == mg.blocks_used - 1) && ms.has_peek_next;
            vicehud_html::MenuRowInput r_in[2]{};
            int rcnt = 0;
            for (int k = 0; k < 2 && (r0 + k) < win.visible_count; ++k) {
                int idx = win.rel_start + r0 + k;
                const auto& rv = ms.rows[idx];
                const char* rlbl = rv.label ? rv.label : "";
                r_in[rcnt++] = {rlbl, rv.value, (win.scroll + r0 + k == ms.row),
                                rv.is_submenu, rv.disabled, g_lang.ascii_nav,
                                rv.is_bool_on, rv.is_bool_off, rv.is_action, rv.action_armed};
            }
            std::string more = has_peek
                ? vicehud_html::replace_first_int_placeholder(g_lang.menu_more_fmt, win.items_below)
                : std::string{};
            std::string pk_lbl = (has_peek && ms.peek_next.label) ? std::string(ms.peek_next.label) : std::string{};
            std::string pk_val = has_peek ? ms.peek_next.value : std::string{};
            std::string body = vicehud_html::build_menu_row_block_html(
                r_in, rcnt, row_sz, row_sz, has_peek,
                pk_lbl, pk_val, more, VH_HTML_CAP - 1);
            const float row_x = mg.x + 40.0f;
            const float row_y = mg.y + mg.rows_y_off + static_cast<float>(blk) * mg.row_pitch;
            if (anim.animate_page_rows) {
                auto& s = shadow_mb_.texts[slot_id];
                if (body != menu_last_html_[slot_id]) {
                    copy_cstr(s.html, sizeof(s.html), body);
                    s.html_seq++;
                    menu_last_html_[slot_id] = body;
                }
                s.flags = VH_TF_VISIBLE | VH_TF_FROM_EXPLICIT;
                s.x = row_x;
                s.y = row_y;
                s.w = mg.w - 84.0f;
                s.alpha = 1.0f;
                s.from_x = row_x + anim.row_from_dx;
                s.from_y = row_y;
                s.from_alpha = anim.row_from_alpha;
                s.anim_dur_ms = anim.row_dur_ms;
                s.anim_seq++;
            } else {
                set_txt(slot_id, body, row_x, row_y, mg.w - 84.0f, 1.0f, 0u);
            }
            if (!menu_cal_.finalized) {
                menu_cal_.register_block(blk, slot_id, shadow_mb_.texts[slot_id].html_seq,
                                         (rcnt == 2 && !has_peek), body.size(), now);
            }
        }

        // 5. Footer Description + Context-Accurate Control Hints (text slot 9, strictly <= VH_HTML_CAP - 1)
        const std::string& footer_hint = in_dlg_submenu
            ? (ms.show_square_hint ? g_lang.menu_sub_footer : g_lang.menu_sub_footer_std)
            : g_lang.menu_footer;
        const auto ftr_tone = !ms.toast.empty() ? ms.toast_tone : ms.desc_tone;
        std::string ftr = vicehud_html::build_menu_footer_html(
            ms.toast, ms.selected_desc ? std::string(ms.selected_desc) : std::string{},
            footer_hint, VH_HTML_CAP - 1, ftr_tone, sm.ftr_top_sz, sm.ftr_bot_sz);
        set_txt(kTacticalSlot, ftr, mg.x + 36.0f, footer_y + 14.0f, mg.w - 72.0f, 1.0f, 0u);

        // 6. Left Live Preview (Police Card slot 0 [rects 0,3] + Tactical Status Pill slot 14 [rects 10,11])
        if (want_pol_prev && mg.show_police_preview) {
            const int pol_sz = scale_sz(29, cfg_.police_font_scale);
            const int pol_en_sz = std::max(18, scale_sz(22, cfg_.police_font_scale));
            const float pw = police_strip_w();
            const auto sample = current_police_pill_sample();

            std::string pol_zh, pol_en;
            if (menu_line_police_ >= 0 && static_cast<size_t>(menu_line_police_) < recent_police_.size()) {
                pol_zh = recent_police_[static_cast<size_t>(menu_line_police_)].zh;
                pol_en = recent_police_[static_cast<size_t>(menu_line_police_)].en;
            } else if (cfg_.police_tactical) {
                const auto pp = vicehud_bar::resolve_fallback_preview_pair(
                    g_lang.custom_loaded, g_lang.active_code,
                    sample.card_hans, sample.card_hant, sample.card_en,
                    g_lang.prev_police_line, vicehud_bar::kCanonicalPrevPoliceEn);
                pol_zh = pp.primary;
                pol_en = pp.en;
            } else {
                const auto pp = vicehud_bar::resolve_fallback_preview_pair(
                    g_lang.custom_loaded, g_lang.active_code,
                    kFbPoliceHans[fb_police_], kFbPoliceHant[fb_police_], kFbPoliceEn[fb_police_],
                    g_lang.prev_police_line, vicehud_bar::kCanonicalPrevPoliceEn);
                pol_zh = pp.primary;
                pol_en = pp.en;
            }

            const bool prev_pol_orig_safe = !pol_en.empty() && is_scaleform_safe_text(pol_en, g_game_script_locale);
            const auto ptxt = vicehud_dialogue::resolve_dialogue_text(prev_eff.lang_mode, pol_zh, pol_en, prev_pol_orig_safe);
            const char* tag_col = cfg_.police_tactical ? sample.hex : "#93C5FD";
            auto pbuilt = vicehud_html::build_tagged_bilingual_html(
                "left", g_lang.tag_police, tag_col, pol_sz, "#FFFFFF",
                ptxt.skip ? g_lang.prev_police_line : ptxt.primary,
                pol_en_sz, "#CBD5E1", ptxt.secondary, ptxt.want_bilingual, VH_HTML_CAP - 1, g_game_script_locale);
            auto& ps = shadow_mb_.texts[0];
            ps.bg_rect_idx = 0;
            ps.bar_rect_idx = 3;
            ps.bg_alpha = cfg_.police_bg_alpha;
            ps.bar_alpha = 0.94f;
            ps.bar_rgb = cfg_.police_tactical ? sample.bar_rgb : 0x38BDF8u;
            set_txt(0, pbuilt.html, cfg_.police_x, cfg_.police_y, pw, 1.0f, VH_TF_HUG_STRIP);

            if (cfg_.police_tactical) {
                const int pill_sz = scale_sz(25, cfg_.police_font_scale);
                std::string pill_html = vicehud_html::build_tactical_pill_html(
                    sample.hex, pill_sz, *sample.title, *sample.detail, VH_HTML_CAP - 1);
                auto& pill = shadow_mb_.texts[VH_PILL_SLOT];
                pill.bg_rect_idx = 10;
                pill.bar_rect_idx = 11;
                pill.bg_alpha = std::min(cfg_.police_bg_alpha + 0.08f, 0.75f);
                pill.bar_alpha = 0.96f;
                pill.bar_rgb = sample.bar_rgb;
                set_txt(VH_PILL_SLOT, pill_html, cfg_.police_x, cfg_.police_y - 58.0f * cfg_.police_font_scale,
                        pw, 0.96f, VH_TF_HUG_STRIP);
            } else {
                shadow_mb_.texts[VH_PILL_SLOT].flags = 0;
            }
        } else {
            shadow_mb_.texts[0].flags = 0;
            shadow_mb_.texts[VH_PILL_SLOT].flags = 0;
        }

        // 6. Right Live Preview (Scrolling Lyrics slots 3..5 + Song Banner slot 8; preserves v0.12.1 adaptive layout!)
        if (want_lyr_prev && mg.show_lyrics_preview) {
            const float ls = cfg_.lyrics_font_scale;
            if (cfg_.lyrics_banner) {
                int t_sz = scale_sz(26, ls), s_sz = scale_sz(20, ls);
                std::string bhtml = vicehud_html::build_song_banner_html(
                    "Blinding Lights", "THE WEEKND", g_lang.prev_lyric_station, t_sz, s_sz, VH_HTML_CAP - 1);
                set_txt(VH_BANNER_SLOT, bhtml, cfg_.lyrics_x, cfg_.lyrics_y - 88.0f * std::min(ls, 1.8f), kLyrW, 0.94f, VH_TF_SHADOW);
            } else {
                shadow_mb_.texts[VH_BANNER_SLOT].flags = 0;
            }
            const int p_zh = scale_sz(27, ls), p_en = scale_sz(20, ls);
            const int c_zh = scale_sz(35, ls), c_en = scale_sz(26, ls);
            const int n_zh = scale_sz(30, ls), n_en = scale_sz(22, ls);
            std::string cur_en = (cfg_.lyrics_bilingual && g_lang.prev_lyric_cur != "I said, ooh, I'm blinded by the lights")
                                     ? "I said, ooh, I'm blinded by the lights" : "";
            std::string prv_en = (cfg_.lyrics_bilingual && g_lang.prev_lyric_prev != "I've been tryna call")
                                     ? "I've been tryna call" : "";
            std::string nxt_en = (cfg_.lyrics_bilingual && g_lang.prev_lyric_nxt != "No, I can't sleep until I feel your touch")
                                     ? "No, I can't sleep until I feel your touch" : "";
            vicehud_lyric::LyricLayoutInput plin{};
            plin.font_scale = ls;
            plin.lyrics_y   = cfg_.lyrics_y;
            plin.has_prev   = cfg_.lyrics_show_prev;
            plin.has_cur    = true;
            plin.has_nxt    = true;
            plin.prev_h     = cfg_.lyrics_show_prev ? estimate_lyric_height(g_lang.prev_lyric_prev, prv_en, p_zh, p_en, false) : 0.0f;
            plin.cur_h      = estimate_lyric_height(g_lang.prev_lyric_cur, cur_en, c_zh, c_en, true);
            plin.cur_primary_only_h = estimate_lyric_height(g_lang.prev_lyric_cur, std::string{}, c_zh, c_en, true);
            plin.nxt_h      = estimate_lyric_height(g_lang.prev_lyric_nxt, nxt_en, n_zh, n_en, false);
            const auto play = vicehud_lyric::solve_lyric_vertical_layout(plin);

            if (play.show_prev) {
                set_txt(3, format_lyric_html(g_lang.prev_lyric_prev, prv_en, p_zh, p_en, false, "#E2E8F0", "#94A3B8"),
                        0.0f, play.y_prev, kLyrW, 0.28f, VH_TF_SHADOW);
            } else {
                shadow_mb_.texts[3].flags = 0;
            }
            const std::string eff_cur_en = play.cur_drop_secondary ? std::string{} : cur_en;
            const int eff_c_zh = (play.cur_scale_mul < 0.99f) ? scale_sz(c_zh, play.cur_scale_mul) : c_zh;
            const int eff_c_en = (play.cur_scale_mul < 0.99f) ? scale_sz(c_en, play.cur_scale_mul) : c_en;
            const std::string eff_cur_zh = play.cur_requires_truncate
                ? vicehud_lyric::truncate_text_to_fit_height(g_lang.prev_lyric_cur, eff_c_zh, true, play.clip_h, kLyrW)
                : g_lang.prev_lyric_cur;
            set_txt(4, format_lyric_html(eff_cur_zh, eff_cur_en, eff_c_zh, eff_c_en, true, "#FFFFFF", "#CBD5E1"),
                    0.0f, play.y_cur, kLyrW, 1.00f, VH_TF_SHADOW);
            if (play.show_nxt) {
                set_txt(5, format_lyric_html(g_lang.prev_lyric_nxt, nxt_en, n_zh, n_en, false, "#E2E8F0", "#CBD5E1"),
                        0.0f, play.y_nxt, kLyrW, 0.65f, VH_TF_SHADOW);
            } else {
                shadow_mb_.texts[5].flags = 0;
            }
        } else {
            shadow_mb_.texts[3].flags = 0;
            shadow_mb_.texts[4].flags = 0;
            shadow_mb_.texts[5].flags = 0;
            shadow_mb_.texts[VH_BANNER_SLOT].flags = 0;
        }

        // 7. Standalone Dialogue Bar preview was already positioned & bounded in Step 1 above.

        // Flush payload-owned fields only (strictly preserves stub-written measured_seq/w/h!), then bump revision
        shadow_mb_.master_visible = 1u;
        const uint32_t next_rev = rev_ + 1u;
        if (flush_shadow_mailbox() &&
            mem_.put(kCardMboxAddr + offsetof(VhMailbox, revision), next_rev)) {
            rev_ = next_rev;
            cur_master_vis_ = true;
            dirty_ = false;
        } else {
            have_last_flushed_ = false;
            dirty_ = true;
        }
    }

    void exit_menu_mode(uint64_t now) {
        pthread_mutex_lock(&mb_mtx_);
        if (!installed || !menu_mode_) {
            pthread_mutex_unlock(&mb_mtx_);
            return;
        }
        menu_mode_ = false;
        // 1. Force hide_all() inside card_stub.c and confirm applied_rev (up to 150ms) so every menu
        //    rect, preview backdrop, and text slot is hidden before we touch remote mailbox slots.
        uint32_t z = 0;
        ++rev_;
        shadow_mb_.master_visible = 0u;
        mem_.put(kCardMboxAddr + offsetof(VhMailbox, master_visible), z);
        mem_.put(kCardMboxAddr + offsetof(VhMailbox, revision), rev_);
        for (int i = 0; i < 60; ++i) {
            uint32_t app = 0;
            if (mem_.get(kCardMboxAddr + offsetof(VhMailbox, applied_rev), app) && app == rev_) break;
            usleep(5000);
        }
        cur_master_vis_ = false;

        // 2. Restore exact normal-mode rect ownership with ZERO orphan VH_RF_OWNED_BY_TEXT rects:
        //    - rects 0..5: police strips (texts 0..2)
        //    - rects 6..7: tactical pill (text 9)
        //    - rects 8..9: standalone dialogue backdrops (texts 12..13, owned only if backdrop supported)
        //    - rects 10..11: menu tactical pill preview (still bound to text 14 so hide_text_slot always hides them even if hide_all missed!)
        //    - rects 12..15: menu focus/divider/scrollbar chrome -> flags=0 (explicitly hidden!)
        const bool supports_bg = build_supports_dialogue_backdrop();
        have_last_flushed_ = false;
        menu_cal_.reset(vicehud_bar::parse_menu_size_lenient(cfg_.menu_size), g_lang.wide_menu);
        menu_avoid_state_.reset();
        menu_anim_tracker_.reset();
        for (int i = 0; i < VH_MAX_RECTS; ++i) {
            if (i < 8) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else if ((i == 8 || i == 9) && supports_bg) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else if (i == 10 || i == 11) {
                shadow_mb_.rects[i].flags = VH_RF_OWNED_BY_TEXT;
            } else {
                shadow_mb_.rects[i].flags = 0u;
            }
        }
        for (int i = 0; i < VH_MAX_TEXTS; ++i) {
            shadow_mb_.texts[i].flags = 0;
            shadow_mb_.texts[i].bg_rect_idx = -1;
            shadow_mb_.texts[i].bar_rect_idx = -1;
        }
        for (int i = 0; i < 3; ++i) {
            shadow_mb_.texts[i].bg_rect_idx = static_cast<int16_t>(i);
            shadow_mb_.texts[i].bar_rect_idx = static_cast<int16_t>(3 + i);
            police_last_html_[i].clear();
            police_slot_uid_[i] = 0;
            police_fade_until_[i] = 0;
        }
        shadow_mb_.texts[kTacticalSlot].bg_rect_idx = 6;
        shadow_mb_.texts[kTacticalSlot].bar_rect_idx = 7;
        if (supports_bg) {
            shadow_mb_.texts[VH_BILINGUAL_SLOT].bg_rect_idx  = static_cast<int16_t>(kBilBgRect[0]);
            shadow_mb_.texts[VH_BILINGUAL_SLOT2].bg_rect_idx = static_cast<int16_t>(kBilBgRect[1]);
        }
        shadow_mb_.texts[VH_PILL_SLOT].bg_rect_idx  = 10;
        shadow_mb_.texts[VH_PILL_SLOT].bar_rect_idx = 11;
        tactical_html_.clear();
        tactical_visible_ = false;
        tactical_fade_until_ms_ = 0;
        npc_heads_[0].reset();
        npc_heads_[1].reset();
        dlg_bar_.reset_all();
        bil_bg_sig_last_ = -1.0f;
        bil_fade_until_ms_[0] = bil_fade_until_ms_[1] = 0;
        bil_expire_ms_ = 0;
        for (int p = 0; p < 5; ++p) {
            pool_[p].role = -1;
            pool_[p].last_html.clear();
            pool_[p].measured_done = false;
            pool_[p].html_seq = std::max(pool_[p].html_seq, shadow_mb_.texts[pool_[p].slot_idx].html_seq);
        }

        // 3. Flush the fully cleared shadow_mb_ (with master_visible == 0) into remote game RAM NOW,
        //    so sync() can NEVER expose stale menu/preview slots when re-enabling master_visible = 1!
        shadow_mb_.master_visible = 0u;
        if (!flush_shadow_mailbox()) {
            have_last_flushed_ = false;
        }
        pthread_mutex_unlock(&mb_mtx_);
        on_config_reloaded(now);
    }
};

// ---- In-Game Gamepad Hook Bridge (CAVE_SUB + 0x2c0, VhPadMailbox @ card_mbox_addr + 0x3800) ----
class PadBridge {
    GameMem& mem_;
    uint8_t prev_call5_[5]{};
    uint8_t patch_call5_[5]{};
    uint32_t last_suppress_mask_ = 0;
public:
    bool installed = false;
    bool blocks_card_install = false;
    std::string install_warning;

    explicit PadBridge(GameMem& m) : mem_(m) {}

    bool install() {
        blocks_card_install = false;
        install_warning.clear();
        uint8_t cur5[5]{};
        if (!mem_.read(kAddrPadCallSite, cur5, 5)) return false;

        int64_t rel = static_cast<int64_t>(kPadCaveAddr) - static_cast<int64_t>(kAddrPadCallSite + 5ULL);
        if (rel < INT32_MIN || rel > INT32_MAX) return false;
        int32_t rel32 = static_cast<int32_t>(rel);
        patch_call5_[0] = 0xe8;
        std::memcpy(patch_call5_ + 1, &rel32, 4);

        vicehud_recovery::PadRecoveryInput pin{};
        pin.matches_orig_call = (std::memcmp(cur5, kOrigPadCall, 5) == 0);
        pin.matches_our_call  = (std::memcmp(cur5, patch_call5_, 5) == 0);
        pin.is_e8_call        = (cur5[0] == 0xe8);
        mem_.get(kPadMboxAddr + offsetof(VhPadMailbox, magic), pin.new_mbox_magic);
        mem_.get(kPadMboxAddr + offsetof(VhPadMailbox, orig_fn), pin.new_mbox_orig_fn);
        mem_.get(kPadMboxLegacyAddr + offsetof(VhPadMailbox, magic), pin.legacy_mbox_magic);
        mem_.get(kPadMboxLegacyAddr + offsetof(VhPadMailbox, orig_fn), pin.legacy_mbox_orig_fn);

        const auto plan = vicehud_recovery::plan_pad_recovery(pin, kAddrPadPlt);
        uint64_t orig_fn = kAddrPadPlt;

        switch (plan.action) {
            case vicehud_recovery::PadInstallAction::FreshInstall:
                orig_fn = plan.recovered_orig_fn;
                std::memcpy(prev_call5_, cur5, 5);
                break;
            case vicehud_recovery::PadInstallAction::HotRestartV7:
                orig_fn = plan.recovered_orig_fn;
                std::memcpy(prev_call5_, kOrigPadCall, 5);
                break;
            case vicehud_recovery::PadInstallAction::MigrateFromLegacyV6: {
                // Critical safety sequence: disable & unhook legacy V6 (+0x2000) pad stub BEFORE VHMBOX07 writes!
                uint32_t zeros[3]{0u, 0u, 0u};
                mem_.write(kPadMboxLegacyAddr + offsetof(VhPadMailbox, suppress_mask), zeros, sizeof(zeros));
                usleep(35000);
                kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kAddrPadCallSite & ~0x3fffULL), 0x4000, 7);
                if (!mem_.write(kAddrPadCallSite, kOrigPadCall, 5)) {
                    blocks_card_install = true;
                    install_warning = "Failed to unhook legacy V6 pad stub; restart game to enable 4K HUD";
                    logf("PadBridge: %s", install_warning.c_str());
                    return false;
                }
                usleep(35000);
                orig_fn = plan.recovered_orig_fn;
                std::memcpy(prev_call5_, kOrigPadCall, 5);
                logf("PadBridge: Migrated legacy V6 pad hook (+0x2000 -> +0x3800) cleanly (orig=0x%llx)",
                     static_cast<unsigned long long>(orig_fn));
                break;
            }
            case vicehud_recovery::PadInstallAction::ChainUpstream: {
                int32_t other_rel = 0;
                std::memcpy(&other_rel, cur5 + 1, 4);
                orig_fn = static_cast<uint64_t>(static_cast<int64_t>(kAddrPadCallSite + 5ULL) + other_rel);
                std::memcpy(prev_call5_, cur5, 5);
                logf("PadBridge: Chaining upstream scePadReadState hook @ 0x%llx",
                     static_cast<unsigned long long>(orig_fn));
                break;
            }
            case vicehud_recovery::PadInstallAction::RefuseUnconfirmedHook:
                blocks_card_install = true;
                install_warning = "Unconfirmed legacy pad hook state; restart game to restore 4K HUD";
                logf("PadBridge: Refusing install (our call site hooked, neither +0x3800 nor +0x2000 confirmed); blocking VHMBOX07");
                return false;
            case vicehud_recovery::PadInstallAction::SkipUnknownBytes:
            default:
                logf("PadBridge: Unexpected bytes at 0x%llx (%02x %02x %02x %02x %02x), skipping gamepad menu hook",
                     static_cast<unsigned long long>(kAddrPadCallSite),
                     cur5[0], cur5[1], cur5[2], cur5[3], cur5[4]);
                return false;
        }

        kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kPadCaveAddr & ~0x3fffULL), 0x4000, 7);
        kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kAddrPadCallSite & ~0x3fffULL), 0x4000, 7);

        VhPadMailbox mb{};
        mb.magic = VH_PAD_MAGIC;
        mb.orig_fn = orig_fn;
        mb.enabled = 1u;
        if (!mem_.write(kPadMboxAddr, &mb, sizeof(mb))) return false;
        if (!mem_.write(kPadCaveAddr, kPadStubBytes, g_gp->pad_stub_size)) return false;
        if (!mem_.write(kAddrPadCallSite, patch_call5_, 5)) return false;

        last_suppress_mask_ = 0;
        installed = true;
        logf("PadBridge v0.14.0 [%s]: Installed scePadReadState hook (%zu B) @ 0x%llx -> MBOX 0x%llx (orig=0x%llx)",
             g_gp->version_name, g_gp->pad_stub_size,
             static_cast<unsigned long long>(kPadCaveAddr),
             static_cast<unsigned long long>(kPadMboxAddr),
             static_cast<unsigned long long>(orig_fn));
        return true;
    }

    bool poll(vicehud_menu::PadSample& out) const {
        if (!installed) return false;
        // Read buttons(+0x10), pad_ticks(+0x14), hb(+0x18), suppress(+0x1c), connected(+0x20), enabled(+0x24), touch_info(+0x28), touch_xy(+0x2c)
        uint32_t w[8]{};
        if (!mem_.read(kPadMboxAddr + offsetof(VhPadMailbox, buttons), w, sizeof(w))) return false;
        out.buttons   = w[0];
        out.pad_ticks = w[1];
        out.connected = (w[4] != 0u);
        out.touch_num = static_cast<uint8_t>(w[6] & 0xffu);
        out.touch_id  = static_cast<uint8_t>((w[6] >> 8) & 0xffu);
        out.touch_x   = static_cast<uint16_t>(w[7] & 0xffffu);
        out.touch_y   = static_cast<uint16_t>((w[7] >> 16) & 0xffffu);
        return true;
    }

    void apply_suppress(uint32_t mask, uint32_t pad_ticks) {
        if (!installed) return;
        if (mask == 0u && last_suppress_mask_ == 0u) return;
        uint32_t pair[2] = {pad_ticks, mask}; // hb_pad_ticks (+0x18), suppress_mask (+0x1c)
        mem_.write(kPadMboxAddr + offsetof(VhPadMailbox, hb_pad_ticks), pair, sizeof(pair));
        last_suppress_mask_ = mask;
    }

    void uninstall() {
        if (!installed) return;
        uint32_t zeros[3]{0u, 0u, 0u}; // suppress_mask, connected, enabled
        mem_.write(kPadMboxAddr + offsetof(VhPadMailbox, suppress_mask), zeros, sizeof(zeros));
        usleep(35000);
        uint8_t cur5[5]{};
        if (mem_.read(kAddrPadCallSite, cur5, 5) && std::memcmp(cur5, patch_call5_, 5) == 0) {
            mem_.write(kAddrPadCallSite, prev_call5_, 5);
        }
        installed = false;
        logf("PadBridge: Restored scePadReadState call site cleanly");
    }
};

// ---- Mailbox IPC with in-process CAVE_A12 bottom subtitle stub ----
struct MailboxHead {
    uint32_t cmd;
    uint32_t seq;
    uint32_t duration;
    uint32_t target_id;
    uint32_t result_id;
    uint32_t status;
    uint32_t ticks;
    uint32_t text_len;
};

class SubtitleBridge {
    GameMem& mem_;
    uint32_t last_seq_ = 0;
public:
    bool installed = false;
    explicit SubtitleBridge(GameMem& m) : mem_(m) {}

    bool install() {
        uint8_t pp[8]{}, hc[5]{}, cv[8]{};
        if (!mem_.read(kAddrPlayerPedId, pp, 8) || std::memcmp(pp, kOrigPlayerPedPrologue, 8) != 0) {
            logf("Signature mismatch at PLAYER_PED_ID (0x%llx)", static_cast<unsigned long long>(kAddrPlayerPedId));
            return false;
        }
        if (!mem_.read(kAddrHookSite, hc, 5)) return false;
        uint8_t patched_call[5];
        patched_call[0] = 0xe8;
        int32_t rel = static_cast<int32_t>(kAddrCaveA12 - (kAddrHookSite + 5));
        std::memcpy(patched_call + 1, &rel, 4);

        bool hook_orig = (std::memcmp(hc, kOrigHookCall, 5) == 0);
        bool hook_ours = (std::memcmp(hc, patched_call, 5) == 0);
        if (!hook_orig && !hook_ours) {
            logf("Unexpected bytes at GET_ENTITY_COORDS hook site (0x%llx): %02x%02x%02x%02x%02x",
                 static_cast<unsigned long long>(kAddrHookSite), hc[0], hc[1], hc[2], hc[3], hc[4]);
            return false;
        }
        if (!mem_.read(kAddrCaveA12, cv, 8)) return false;
        bool cave_orig = (std::memcmp(cv, kOrigCaveA12, 8) == 0);
        bool cave_ours = (std::memcmp(cv, kSubStubBytes, 8) == 0);
        if (!cave_orig && !cave_ours) {
            logf("CAVE_A12 (0x%llx) occupied by another mod!", static_cast<unsigned long long>(kAddrCaveA12));
            return false;
        }

        if (kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kAddrCaveA12 & ~0x3fffULL), 0x8000, 7) != 0) {
            logf("kernel_set_vmem_protection failed on CAVE_A12");
            return false;
        }
        if (kernel_set_vmem_protection(mem_.pid, static_cast<intptr_t>(kAddrHookSite & ~0x3fffULL), 0x4000, 7) != 0) {
            logf("kernel_set_vmem_protection failed on hook page");
            return false;
        }

        if (hook_ours) {
            mem_.write(kAddrHookSite, kOrigHookCall, 5);
            usleep(30000);
        }

        uint8_t zeros[600]{};
        if (!mem_.write(kAddrMailbox, zeros, sizeof(zeros))) return false;
        if (!mem_.write(kAddrCaveA12, kSubStubBytes, g_gp->sub_stub_size)) return false;
        if (!mem_.write(kAddrHookSite, patched_call, 5)) return false;

        last_seq_ = 0;
        installed = true;
        logf("Installed CAVE_A12 stub (0x%llx) & hook at GET_ENTITY_COORDS (0x%llx)",
             static_cast<unsigned long long>(kAddrCaveA12), static_cast<unsigned long long>(kAddrHookSite));
        return true;
    }

    void uninstall() {
        if (!installed) return;
        mem_.write(kAddrHookSite, kOrigHookCall, 5);
        usleep(50000);
        installed = false;
        logf("Restored original bytes at GET_ENTITY_COORDS (0x%llx)", static_cast<unsigned long long>(kAddrHookSite));
    }

    bool wait_done(MailboxHead& out, uint32_t timeout_ms = 500) {
        uint64_t t0 = mono_ms();
        while (mono_ms() - t0 < timeout_ms) {
            if (!mem_.get(kAddrMailbox, out)) return false;
            if (out.cmd == 0 && out.seq != last_seq_) {
                last_seq_ = out.seq;
                return true;
            }
            usleep(3000);
        }
        return false;
    }

    uint32_t submit(const std::string& utf8, uint32_t dur_ms) {
        if (!installed || utf8.empty()) return 0;
        size_t len = std::min<size_t>(utf8.size(), 490);
        if (len < utf8.size()) {
            while (len > 0 && (static_cast<uint8_t>(utf8[len]) & 0xc0u) == 0x80u) --len;
        }
        if (len == 0) return 0;
        char buf[500]{};
        std::memcpy(buf, utf8.data(), len);
        buf[len] = '\0';
        if (!mem_.write(kAddrMailbox + 0x20, buf, len + 1)) return 0;
        uint32_t ulen = static_cast<uint32_t>(len);
        uint32_t udur = std::clamp(dur_ms, 300u, 15000u);
        if (!mem_.put(kAddrMailbox + 0x1c, ulen)) return 0;
        if (!mem_.put(kAddrMailbox + 0x08, udur)) return 0;
        uint32_t cmd = 1;
        if (!mem_.put(kAddrMailbox + 0x00, cmd)) return 0;
        MailboxHead h{};
        if (!wait_done(h) || h.status != 1) return 0;
        return h.result_id;
    }

    bool withdraw(uint32_t id) {
        if (!installed || id == 0) return false;
        if (!mem_.put(kAddrMailbox + 0x0c, id)) return false;
        uint32_t cmd = 2;
        if (!mem_.put(kAddrMailbox + 0x00, cmd)) return false;
        MailboxHead h{};
        return wait_done(h) && h.status == 1;
    }
};

struct SubMgrState {
    bool ok = false;
    bool own_visible = false;
    bool story_visible = false;
    uint32_t pending = 0;
};

SubMgrState inspect_sub_mgr(const GameMem& mem, uint32_t own_id) {
    SubMgrState s{};
    uint64_t mgr = 0;
    if (!mem.get(kAddrSubMgrPtr, mgr) || mgr < 0x10000000ULL) return s;
    uint8_t hdr[0x118]{};
    if (!mem.read(mgr, hdr, sizeof(hdr))) return s;
    uint32_t cats = 0;
    std::memcpy(&cats, hdr + 4, 4);
    std::memcpy(&s.pending, hdr + 0x114, 4);
    if (cats > 5 || s.pending > 20) return s;
    s.ok = true;
    for (uint32_t c = 0; c < cats; ++c) {
        uint32_t cap = 0, cnt = 0;
        uint64_t ptr = 0;
        std::memcpy(&cap, hdr + 8 + c * 16, 4);
        std::memcpy(&cnt, hdr + 12 + c * 16, 4);
        std::memcpy(&ptr, hdr + 16 + c * 16, 8);
        if (cnt == 0 || cnt > 64 || cnt > cap || ptr < 0x10000000ULL) continue;
        uint32_t ids[64]{};
        if (!mem.read(ptr, ids, cnt * 4)) continue;
        for (uint32_t i = 0; i < cnt; ++i) {
            if (own_id != 0 && ids[i] == own_id) s.own_visible = true;
            else s.story_visible = true;
        }
    }
    return s;
}

struct PoliceRoleStyle {
    bool is_radio_role = false;
    PoliceRoleKind role_kind = PoliceRoleKind::Police;
    std::string tag;
    uint32_t bar_rgb = 0x38BDF8u;
    std::string tag_hex = "#38BDF8";
    int urgency = 1;
};

bool has_high_alert_keyword(const std::string& text, const std::string& en) {
    return vicehud_lang::match_pipe_keywords(text, en, g_lang.kw_high_alert);
}

PoliceRoleStyle classify_police_role(const Cue& cue, bool via_scanner_fe) {
    PoliceRoleStyle st{};
    const std::string& sp = cue.role;
    bool alert = has_high_alert_keyword(cue.text, cue.original);
    if (sp == "military" || sp.find("Military") != std::string::npos) {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Military;
        st.tag = g_lang.tag_military;
        st.bar_rgb = 0xDC2626u;
        st.tag_hex = "#F87171";
        st.urgency = 3;
        return st;
    }
    if (sp == "air_unit" ||
        ((sp.find("heli") != std::string::npos || sp.find("Heli") != std::string::npos || sp.find("Air") != std::string::npos) &&
         sp.find("Central") == std::string::npos && sp.find("dispatch") == std::string::npos && sp.find("Dispatch") == std::string::npos)) {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Air;
        st.tag = g_lang.tag_air;
        st.bar_rgb = alert ? 0xDC2626u : 0xEAB308u;
        st.tag_hex = alert ? "#FCA5A5" : "#FCD34D";
        st.urgency = alert ? 3 : 2;
        return st;
    }
    if (sp.find("Dispatch") != std::string::npos || sp.find("dispatch") != std::string::npos ||
        sp.find("Central") != std::string::npos || sp.find("central") != std::string::npos ||
        sp.find("调度") != std::string::npos || sp.find("調度") != std::string::npos) {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Dispatch;
        st.tag = g_lang.tag_dispatch;
        st.bar_rgb = alert ? 0xDC2626u : 0x60A5FAu;
        st.tag_hex = alert ? "#FCA5A5" : "#8ED6FF";
        st.urgency = alert ? 3 : 1;
        return st;
    }
    if (sp.find("Intercom") != std::string::npos || sp.find("intercom") != std::string::npos ||
        sp.find("Megaphone") != std::string::npos || sp.find("megaphone") != std::string::npos ||
        sp.find("扩音") != std::string::npos || sp.find("擴音") != std::string::npos) {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Pa;
        st.tag = g_lang.tag_pa;
        st.bar_rgb = alert ? 0xDC2626u : 0x8B5CF6u;
        st.tag_hex = alert ? "#FCA5A5" : "#C4B5FD";
        st.urgency = alert ? 3 : 1;
        return st;
    }
    if (sp == "角色对讲" || sp == "角色對講") {
        // Enemy / gang walkie-talkie chatter: route to bottom bar (yields to story subtitles)
        st.is_radio_role = false;
        st.role_kind = PoliceRoleKind::Radio;
        st.tag = g_lang.tag_radio;
        return st;
    }
    if (sp == "警务无线电" || sp == "警務無線電") {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Dispatch;
        st.tag = g_lang.tag_dispatch;
        st.bar_rgb = alert ? 0xDC2626u : 0x60A5FAu;
        st.tag_hex = alert ? "#FCA5A5" : "#8ED6FF";
        st.urgency = alert ? 3 : 1;
        return st;
    }
    if (sp == "机场塔台" || sp == "機場塔台") {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Tower;
        st.tag = g_lang.tag_tower;
        st.bar_rgb = alert ? 0xDC2626u : 0xEAB308u;
        st.tag_hex = alert ? "#FCA5A5" : "#FCD34D";
        st.urgency = alert ? 3 : 2;
        return st;
    }
    if (sp == "场所广播" || sp == "場所廣播" || sp == "监狱广播" || sp == "監獄廣播") {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Pa;
        st.tag = g_lang.tag_pa;
        st.bar_rgb = alert ? 0xDC2626u : 0x8B5CF6u;
        st.tag_hex = alert ? "#FCA5A5" : "#C4B5FD";
        st.urgency = alert ? 3 : 1;
        return st;
    }
    if (sp == "安保对讲" || sp == "安保對講") {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Police;
        st.tag = g_lang.tag_police;
        st.bar_rgb = alert ? 0xDC2626u : 0x64748Bu;
        st.tag_hex = alert ? "#FCA5A5" : "#93C5FD";
        st.urgency = alert ? 3 : 1;
        return st;
    }
    if (sp == "警员对白" || sp == "警員對白") {
        st.is_radio_role = false;
        st.role_kind = PoliceRoleKind::Police;
        st.tag = g_lang.tag_police;
        return st;
    }
    if (!sp.empty()) {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Custom;
        st.tag = sp;
        st.bar_rgb = alert ? 0xDC2626u : 0x8B5CF6u;
        st.tag_hex = alert ? "#FCA5A5" : "#C4B5FD";
        st.urgency = alert ? 3 : 1;
        return st;
    }
    if (via_scanner_fe) {
        st.is_radio_role = true;
        st.role_kind = PoliceRoleKind::Police;
        st.tag = g_lang.tag_police;
        st.bar_rgb = alert ? 0xDC2626u : 0x64748Bu;
        st.tag_hex = alert ? "#FCA5A5" : "#93C5FD";
        st.urgency = alert ? 3 : 1;
        return st;
    }
    st.is_radio_role = false;
    st.role_kind = PoliceRoleKind::Police;
    st.tag = g_lang.tag_police;
    return st;
}

struct BottomCueParts {
    bool skip = false;
    std::string formatted;
    std::string display_key;
    std::string tag;
    std::string tag_hex;
    std::string text;
    std::string en;
};

BottomCueParts make_bottom_cue(int prio,
                               const Cue& cue,
                               vicehud_dialogue::DialogueLangMode lang_mode,
                               bool effective_bilingual,
                               int npc_color_slot = 0,
                               vicehud_npc_roles::NpcRole npc_role = vicehud_npc_roles::NpcRole::Generic) {
    BottomCueParts out{};
    const bool orig_safe = !cue.original.empty() && is_scaleform_safe_text(cue.original, g_game_script_locale);
    const auto txt = vicehud_dialogue::resolve_dialogue_text(lang_mode, cue.text, cue.original, orig_safe);
    if (txt.skip) {
        out.skip = true;
        return out;
    }
    out.text = cue.text;
    out.en = cue.original;
    const bool sec_safe = !txt.secondary.empty() && is_scaleform_safe_text(txt.secondary, g_game_script_locale);
    if (prio == 0) {
        auto rs = classify_police_role(cue, false);
        out.tag = rs.tag;
        out.tag_hex = rs.is_radio_role ? "#8ED6FF" : "#93C5FD";
        out.formatted = std::string("~HC_0x") + (rs.is_radio_role ? kColorDispatch : kColorPolice) +
                        "~" + rs.tag + ":~s~ " + txt.primary;
        out.display_key = vicehud_dialogue::make_dialogue_display_key(
            txt, effective_bilingual, out.formatted, sec_safe);
        return out;
    }
    if (prio == 1) {
        std::string role = g_lang.resolve_npc_speaker_tag(cue.role, npc_role);
        const auto& pal = vicehud_npc_style::palette_for_slot(npc_color_slot);
        out.tag = role;
        out.tag_hex = pal.hex_color;
        out.formatted = std::string("~HC_0x") + pal.native_hc_hash + "~" + role + ":~s~ " + txt.primary;
        out.display_key = vicehud_dialogue::make_dialogue_display_key(
            txt, effective_bilingual, out.formatted, sec_safe);
        return out;
    }
    std::string role = cue.role.empty() ? g_lang.tag_radio : cue.role;
    out.tag = role;
    out.tag_hex = "#FCD34D";
    out.formatted = std::string("~HC_0x") + kColorRadio + "~" + role + ":~s~ " + txt.primary;
    out.display_key = vicehud_dialogue::make_dialogue_display_key(
        txt, effective_bilingual, out.formatted, sec_safe);
    return out;
}

struct CachedBank {
    uint64_t adat_ptr = 0;
    uint64_t table_ptr = 0;
    uint32_t flags = 0;
    uint8_t layout = 0;
    uint32_t count = 0;
    uint32_t first_word = 0;
    uint32_t last_word = 0;
    int matched_bank = -1;
};

struct SlotTrack {
    uint16_t bank = 0xffff;
    uint16_t ord = 0xffff;
    uint32_t samp = 0;
    uint64_t instance_id = 0;
    uint64_t last_adv_ms = 0;
    bool admitted = false;
    bool via_fe = false;
    uint64_t last_good_gain_ms = 0;
};

struct RawVoiceHit {
    int prio = 9;
    uint16_t slot = 0;
    uint16_t ctrl = 0xffff;
    uint16_t bank = 0xffff;
    uint16_t ord = 0xffff;
    uint64_t instance_id = 0;
    uint32_t cue_idx = 0;
    uint16_t out_bufs[4]{0xffff, 0xffff, 0xffff, 0xffff};
    std::string asset;
    uint32_t pos_ms = 0;
    uint32_t rem_ms = 0;
    Cue cue;
};

struct Candidate {
    int prio = 9;      // 0 = Dispatch(fallback), 1 = Officer, 2 = NPC, 3 = Radio
    int sub_prio = 9;
    float gain = 0.0f;
    uint16_t slot = 0;
    const char* bus = "none";
    std::string asset;
    uint32_t pos_ms = 0;
    uint32_t rem_ms = 0;
    std::string formatted;
    std::string display_key;
    std::string tag;
    std::string tag_hex;
    std::string text;
    std::string en;
};

// ---- Dedicated 60Hz Dual-NPC Overhead Tracking Thread (decoupled from slow WavePool/Mixer/CPed scans) ----
class HeadTrackerThread {
public:
    struct Target {
        bool active = false;
        uint64_t seq = 0;
        uint64_t gen = 0; // PoliceCardBridge slot generation (prevents stale commits/hides!)
        vicehud_ps5::PedHeadFastHandle fh{};
        float box_w = 0.0f;
        float box_h = 0.0f;
        float font_px = 44.0f;
        float max_dist_m = 10.0f;
    };

    void start(pid_t pid, PoliceCardBridge* card) {
        if (started_) return;
        pid_ = pid;
        card_ = card;
        stop_flag_.store(false, std::memory_order_release);
        if (pthread_create(&th_, nullptr, &HeadTrackerThread::entry, this) == 0) {
            started_ = true;
        }
    }

    void stop() {
        clear_targets();
        if (!started_) return;
        stop_flag_.store(true, std::memory_order_release);
        pthread_join(th_, nullptr);
        started_ = false;
    }

    void set_targets(const vicehud_ps5::PedHeadFastHandle fhs[2], const vicehud::npc::Decision* const decs[2],
                     const uint64_t gens[2], float max_dist_m, const std::vector<vicehud::npc::Rect>& obs) {
        pthread_mutex_lock(&mtx_);
        for (int hs = 0; hs < 2; ++hs) {
            auto& t = targets_[hs];
            if (decs[hs] && fhs[hs].valid && gens[hs] != 0) {
                // Preserve 3D gimbal lock across consecutive sentences from the SAME NPC!
                if (!t.active || t.fh.ped_addr != fhs[hs].ped_addr ||
                    t.fh.pool_idx != fhs[hs].pool_idx || t.fh.pool_gen != fhs[hs].pool_gen) {
                    ++t.seq;
                }
                t.active = true;
                t.gen = gens[hs];
                t.fh = fhs[hs];
                t.box_w = decs[hs]->box_w;
                t.box_h = decs[hs]->box_h;
                t.font_px = decs[hs]->font_px;
                t.max_dist_m = max_dist_m;
            } else {
                t.active = false;
                t.gen = 0;
            }
        }
        obstacles_ = obs;
        pthread_mutex_unlock(&mtx_);
    }

    void clear_targets() {
        pthread_mutex_lock(&mtx_);
        targets_[0].active = false;
        targets_[0].gen = 0;
        targets_[1].active = false;
        targets_[1].gen = 0;
        pthread_mutex_unlock(&mtx_);
    }

    void take_stats(uint64_t& frames, uint64_t& avg_us, uint64_t& max_us) {
        frames = frames_ok_.exchange(0, std::memory_order_relaxed);
        uint64_t tot = total_work_us_.exchange(0, std::memory_order_relaxed);
        max_us = max_work_us_.exchange(0, std::memory_order_relaxed);
        avg_us = frames ? (tot / frames) : 0;
    }

private:
    pid_t pid_ = -1;
    PoliceCardBridge* card_ = nullptr;
    pthread_t th_{};
    bool started_ = false;
    std::atomic<bool> stop_flag_{false};
    pthread_mutex_t mtx_ = PTHREAD_MUTEX_INITIALIZER;
    Target targets_[2]{};
    std::vector<vicehud::npc::Rect> obstacles_;
    std::atomic<uint64_t> frames_ok_{0};
    std::atomic<uint64_t> total_work_us_{0};
    std::atomic<uint64_t> max_work_us_{0};

    static void* entry(void* arg) {
        static_cast<HeadTrackerThread*>(arg)->run();
        return nullptr;
    }

    void clear_slot_target(int hs, uint64_t expected_gen) {
        pthread_mutex_lock(&mtx_);
        if (targets_[hs].gen == expected_gen) {
            targets_[hs].active = false;
            targets_[hs].gen = 0;
        }
        pthread_mutex_unlock(&mtx_);
    }

    void run() {
        GameMem fast_mem;
        fast_mem.pid = pid_;
        fast_mem.urgent = true;
        vicehud_ps5::NpcSpatialReader<GameMem> fast_spatial;
        const auto vp_4k = vicehud::npc::StageViewport::preset_2160p();

        uint64_t last_seq[2] = {0, 0};
        vicehud::npc::HeadGimbal3D gimbal3d[2]{};
        vicehud::npc::ScreenStabilizer1Euro eis2d[2]{};
        bool has_frame[2] = {false, false};
        uint64_t last_frame_us[2] = {0, 0};

        while (!stop_flag_.load(std::memory_order_acquire) && !g_stop) {
            if (vicehud_dialogue::probe_process_confirmed_gone([&]() { return kill(pid_, 0); })) {
                break;
            }
            Target snap[2]{};
            std::vector<vicehud::npc::Rect> obs;
            pthread_mutex_lock(&mtx_);
            snap[0] = targets_[0];
            snap[1] = targets_[1];
            obs = obstacles_;
            pthread_mutex_unlock(&mtx_);

            const bool any_active = card_ && card_->installed &&
                                    ((snap[0].active && snap[0].fh.valid) || (snap[1].active && snap[1].fh.valid));
            if (!any_active) {
                for (int hs = 0; hs < 2; ++hs) {
                    gimbal3d[hs].reset();
                    eis2d[hs].reset();
                    has_frame[hs] = false;
                }
                usleep(16000);
                continue;
            }

            for (int hs = 0; hs < 2; ++hs) {
                if (!snap[hs].active || !snap[hs].fh.valid) {
                    gimbal3d[hs].reset();
                    eis2d[hs].reset();
                    has_frame[hs] = false;
                } else if (snap[hs].seq != last_seq[hs]) {
                    last_seq[hs] = snap[hs].seq;
                    gimbal3d[hs].reset();
                    eis2d[hs].reset();
                    has_frame[hs] = false;
                }
            }

            const uint64_t t0 = mono_us();
            g_head_urgent.fetch_add(1, std::memory_order_relaxed);

            // Share ONE grcViewport read across both active overhead speakers!
            bool vp_ok = fast_spatial.update_viewport(fast_mem, *g_gp);
            bool proj_ready[2] = {false, false};
            float disp_x[2] = {0.0f, 0.0f};
            float disp_y[2] = {0.0f, 0.0f};
            float cam_dist[2] = {0.0f, 0.0f};

            if (vp_ok) {
                for (int hs = 0; hs < 2; ++hs) {
                    if (!snap[hs].active || !snap[hs].fh.valid) continue;
                    vicehud_ps5::Vec3 head_w{};
                    uint32_t vis34 = 1;
                    bool gen_changed = false;
                    bool head_ok = fast_spatial.read_ped_head_world_fast(fast_mem, snap[hs].fh, head_w, vis34, gen_changed);
                    if (gen_changed) {
                        card_->fast_hide_npc_head(hs, fast_mem, snap[hs].gen);
                        clear_slot_target(hs, snap[hs].gen);
                        gimbal3d[hs].reset();
                        eis2d[hs].reset();
                        has_frame[hs] = false;
                        continue;
                    }
                    if (!head_ok || vis34 == 0u) continue;

                    const uint64_t now_us = mono_us();
                    const float dt_ms = has_frame[hs]
                        ? std::clamp(static_cast<float>(now_us - last_frame_us[hs]) * 0.001f, 1.0f, 100.0f)
                        : 16.0f;
                    last_frame_us[hs] = now_us;
                    has_frame[hs] = true;

                    head_w.z += 0.18f; // Lift cleanly above crown/hair
                    vicehud_ps5::Vec3 stab_w{};
                    if (!gimbal3d[hs].update(head_w.x, head_w.y, head_w.z, dt_ms, stab_w.x, stab_w.y, stab_w.z)) continue;

                    float sx = 0.0f, sy = 0.0f, dist_m = 0.0f;
                    bool in_screen = false;
                    // Allow camera distance up to max_dist_m + 8m (3rd-person camera sits 3-5m behind player!)
                    if (fast_spatial.project_4k(stab_w, sx, sy, dist_m, in_screen) &&
                        in_screen && dist_m <= snap[hs].max_dist_m + 8.0f) {
                        float fx = sx, fy = sy;
                        eis2d[hs].update(sx, sy, dt_ms, vp_4k.stage_h, fx, fy);
                        disp_x[hs] = fx;
                        disp_y[hs] = fy;
                        cam_dist[hs] = dist_m;
                        proj_ready[hs] = true;
                    }
                }

                // Resolve mutual anti-overlap between slot 0 & slot 1 and commit both in ONE revision bump!
                PoliceCardBridge::FastHeadMove moves[2]{};
                std::vector<vicehud::npc::Rect> placed_boxes;
                std::vector<float> placed_anchor_xs;
                placed_boxes.reserve(2);
                placed_anchor_xs.reserve(2);

                for (int hs = 0; hs < 2; ++hs) {
                    if (!proj_ready[hs]) continue;
                    vicehud::npc::Rect box{};
                    float alpha = 1.0f;
                    // Visual distance fade uses camera distance against max_dist_m + 4m (3rd-person camera offset)
                    if (vicehud::npc::PlacementEngine::reposition_head_fast(
                            disp_x[hs], disp_y[hs], cam_dist[hs], snap[hs].max_dist_m + 4.0f,
                            snap[hs].box_w, snap[hs].box_h, snap[hs].font_px,
                            vp_4k, obs, box, alpha, placed_boxes, placed_anchor_xs)) {
                        moves[hs] = {true, snap[hs].gen, box.x, box.y, box.w, alpha};
                        placed_boxes.push_back(box);
                        placed_anchor_xs.push_back(disp_x[hs]);
                    }
                }
                if (moves[0].valid || moves[1].valid) {
                    card_->fast_commit_npc_heads(fast_mem, moves);
                }
            }

            g_head_urgent.fetch_sub(1, std::memory_order_relaxed);
            const uint64_t work_us = mono_us() - t0;
            frames_ok_.fetch_add(1, std::memory_order_relaxed);
            total_work_us_.fetch_add(work_us, std::memory_order_relaxed);
            uint64_t cur_max = max_work_us_.load(std::memory_order_relaxed);
            while (work_us > cur_max && !max_work_us_.compare_exchange_weak(cur_max, work_us, std::memory_order_relaxed)) {}

            constexpr uint64_t kFramePeriodUs = 16000ULL; // ~62.5 Hz target
            if (work_us + 1500ULL < kFramePeriodUs) {
                usleep(static_cast<useconds_t>(kFramePeriodUs - work_us));
            } else {
                usleep(1500);
            }
        }
    }
};

void run_session(pid_t pid, const BankTable& bank_tbl, TrackCache& track_cache, ViceConfig& cfg) {
    GameMem mem;
    mem.pid = pid;

    GameProfile relocated = kProfiles[0];
    uint64_t mapbase = kNominalEbootBase;
    const GameProfile* detected = detect_game_profile(mem, &relocated, &mapbase);
    if (!detected) {
        logf("Unsupported GTA VI build on PID %d (neither 01.002.001 nor 01.003.001 signature matched); retrying later",
             static_cast<int>(pid));
        log_signature_probe_diag(mem);
        return;
    }
    g_active_gp = relocated;
    g_gp = &g_active_gp;
    const int64_t slide = static_cast<int64_t>(mapbase) - static_cast<int64_t>(kNominalEbootBase);
    {
        char mbbuf[32];
        std::snprintf(mbbuf, sizeof(mbbuf), "0x%llx", static_cast<unsigned long long>(mapbase));
        pthread_mutex_lock(&g_cfg_mtx);
        g_rt_status.build = g_gp->version_name;
        g_rt_status.mapbase = mbbuf;
        g_rt_status.aslr = (slide != 0);
        pthread_mutex_unlock(&g_cfg_mtx);
    }
    logf("Detected GTA VI build %s on PID %d (mapbase=0x%llx, slide=%s0x%llx)",
         g_gp->version_name, static_cast<int>(pid),
         static_cast<unsigned long long>(mapbase),
         slide < 0 ? "-" : "+",
         static_cast<unsigned long long>(slide < 0 ? -slide : slide));

    SubtitleBridge bridge(mem);
    PoliceCardBridge card(mem, cfg);
    PadBridge pad(mem);
    vicehud_menu::NativeMenuController menu;

    for (int tries = 0; tries < 50 && !g_stop; ++tries) {
        uint64_t sub_mgr = 0, bank_pool = 0;
        if (mem.get(kAddrSubMgrPtr, sub_mgr) && sub_mgr > 0x10000000ULL &&
            mem.get(kAddrBankPoolPtr, bank_pool) && bank_pool > 0x10000000ULL) {
            break;
        }
        usleep(200000);
    }
    if (g_stop) return;

    if (!bridge.install()) {
        logf("Failed to install bottom subtitle stub on PID %d; will retry later", static_cast<int>(pid));
        return;
    }
    const bool has_leonida = (access("/data/leonida", F_OK) == 0) &&
                             (std::strcmp(g_gp->version_name, "01.002.001") == 0);
    const uint64_t session_start_ms = mono_ms();
    uint64_t leonida_seen_ms = 0;
    /* Another menu owns the OnAcquire slot: patching the slot would take it away from them, and their
     * menu then refuses to load (a menu checks that the slot still holds what it expects). So the
     * Acquire routine's own prologue is patched instead and the slot is left alone. */
    auto slot_taken_by_another = [&](uint64_t cur_acq) -> bool {
        if (cur_acq == kCardCaveAddr || cur_acq == kAddrAcqOrig) return false;
        /* Only 01.003.001 has a code-hook build of the card stub. */
        if (g_gp->acq_prologue_off == 0) return false;
        return true;
    };

    auto use_code_hook = [&]() -> bool {
        uint64_t cur_acq = 0;
        if (!mem.get(kAddrAcqSlot, cur_acq)) return false;
        return slot_taken_by_another(cur_acq);
    };

    auto can_install_card = [&](uint64_t now) -> bool {
        uint64_t cur_acq = 0;
        if (!mem.get(kAddrAcqSlot, cur_acq) || cur_acq < 0x400000ULL) return false;
        if (cur_acq == kCardCaveAddr) return true; // already ours (hot-upgrade / re-run)
        if (cur_acq == kAddrAcqOrig) {
            if (!has_leonida) return true;
            // Still original game fn ptr on 01.002.001 with /data/leonida: give LeonidaLoader up to 20s to hook first
            if (now - session_start_ms < 20000ULL) return false;
            logf("PoliceCard: LeonidaLoader wait timed out (20s), installing standalone");
            return true;
        }
        /* LeonidaLoader (or another menu) owns the slot: keep it and hook the prologue instead. */
        if (slot_taken_by_another(cur_acq)) {
            if (leonida_seen_ms == 0) {
                leonida_seen_ms = now;
                logf("PoliceCard: OnAcquire slot 0x%llx belongs to another menu; using ACQUIRE CODE-HOOK mode",
                     static_cast<unsigned long long>(cur_acq));
            }
            return true;
        }
        // LeonidaLoader (or another chainable mod) has hooked OnAcquire: wait 1.5s for stability then chain!
        if (leonida_seen_ms == 0) {
            leonida_seen_ms = now;
            logf("PoliceCard: Detected upstream OnAcquire hook 0x%llx, settling 1.5s before chaining",
                 static_cast<unsigned long long>(cur_acq));
            return false;
        }
        return (now - leonida_seen_ms >= 1500ULL);
    };

    auto sync_rt_card_status = [&]() {
        pthread_mutex_lock(&g_cfg_mtx);
        g_rt_status.supports_dialogue_backdrop = build_supports_dialogue_backdrop();
        g_rt_status.card_installed = card.installed;
        if (!card.install_warning().empty()) {
            g_rt_status.card_warning = card.install_warning();
        } else if (!pad.install_warning.empty()) {
            g_rt_status.card_warning = pad.install_warning;
        } else {
            g_rt_status.card_warning.clear();
        }
        pthread_mutex_unlock(&g_cfg_mtx);
    };

    // CRITICAL ORDERING: PadBridge MUST install/migrate off legacy +0x2000 BEFORE VHMBOX07 (13 KB) writes!
    pad.install();
    if (can_install_card(mono_ms())) {
        card.install(pad.blocks_card_install, use_code_hook());
    }
    sync_rt_card_status();

    uint64_t pool_base = 0;
    uint32_t pool_cnt = 0, pool_stride = 0;
    uint64_t bank_pool = 0, audio_engine = 0;
    {
        uint8_t ph[16]{};
        if (!mem.read(kAddrWavePool, ph, 16) || !mem.get(kAddrBankPoolPtr, bank_pool) ||
            !mem.get(kAddrAudioEngine, audio_engine)) {
            pad.uninstall();
            card.uninstall();
            bridge.uninstall();
            return;
        }
        std::memcpy(&pool_base, ph, 8);
        std::memcpy(&pool_cnt, ph + 8, 4);
        std::memcpy(&pool_stride, ph + 12, 4);
    }
    if (pool_base < 0x10000000ULL || pool_cnt == 0 || pool_cnt > 2048 || pool_stride < 0x100 || pool_stride > 0x1000) {
        logf("Invalid WAVE_POOL: base=0x%llx cnt=%u stride=0x%x",
             static_cast<unsigned long long>(pool_base), pool_cnt, pool_stride);
        pad.uninstall();
        card.uninstall();
        bridge.uninstall();
        return;
    }
    logf("Attached v0.14.0 [%s] PID=%d WAVE_POOL=0x%llx (%u x 0x%x) BANK_POOL=0x%llx AE=0x%llx card=%d pad=%d mode=%s dlg=%s/%s/%s/%s npc_place=%s lang=%s%s leonida_dir=%d",
         g_gp->version_name,
         static_cast<int>(pid), static_cast<unsigned long long>(pool_base),
         pool_cnt, pool_stride, static_cast<unsigned long long>(bank_pool),
         static_cast<unsigned long long>(audio_engine), card.installed ? 1 : 0, pad.installed ? 1 : 0,
         cfg.police_tactical ? "tactical" : "basic",
         cfg.dialogue_renderer.c_str(), cfg.dialogue_lang_mode.c_str(),
         cfg.dialogue_pos_preset.c_str(), cfg.dialogue_story_policy.c_str(),
         cfg.npc_placement == 1 ? "hybrid" : "bar",
         g_lang.active_code.c_str(), g_lang.custom_loaded ? "+lang.ini" : "", has_leonida ? 1 : 0);

    bool startup_toast_sent = false;
    uint64_t last_story_visible_ms = 0;
    std::array<uint64_t, 256> ctrl_audio_active_ms{};
    uint32_t seen_cfg_gen = g_cfg_gen.load(std::memory_order_acquire);
    time_t last_cfg_mtime = 0;
    {
        struct stat st_cfg{};
        if (stat(kConfigPath, &st_cfg) == 0) last_cfg_mtime = st_cfg.st_mtime;
    }
    uint64_t last_cfg_poll_ms = mono_ms();
    uint32_t freeze_tid = 0;
    uint32_t freeze_pos_ms = 0;
    uint64_t freeze_last_adv_ms = mono_ms();

    std::unordered_map<uint16_t, CachedBank> bank_cache;
    std::vector<SlotTrack> slots(pool_cnt);
    std::array<uint8_t, 256> mask{};
    std::vector<uint8_t> kinds(pool_cnt, 0);
    uint8_t node_buf[0x120]{};
    uint64_t ae_routes[0x300]{};

    RadioMonitor radio_mon;
    MixerSnapshot mixer_snap;
    StationNameCache station_names;

    // v0.11.0-m1 Single-NPC Overhead Subtitle Engine + Pure Read-Only Spatial Reader + 60Hz Tracker Thread
    static uint64_t s_npc_session_seq = 0;
    const uint64_t npc_session_id = ++s_npc_session_seq;
    uint64_t next_voice_instance_id = 1;
    vicehud_ps5::NpcSpatialReader<GameMem> npc_spatial;
    vicehud::npc::PlacementEngine npc_placer;
    std::unordered_map<uint32_t, vicehud_ps5::VerifiedSpeakerBinding> speakers_by_slot;
    struct CachedSpeaker {
        bool bound = false;
        uint32_t probe_fails = 0;
        uint64_t last_probe_ms = 0;
        vicehud_ps5::VerifiedSpeakerBinding binding{};
        vicehud_ps5::PedHeadFastHandle fh{};
    };
    std::unordered_map<uint64_t, CachedSpeaker> speaker_cache;
    std::unordered_map<uint64_t, uint16_t> last_npc_route_sig;
    vicehud::npc::CueKey last_head_cue_keys[2]{};
    vicehud_npc_style::NpcSpeakerColorAssigner npc_color_assigner;
    uint64_t total_shown_head = 0;

    HeadTrackerThread head_tracker;
    head_tracker.start(pid, &card);

    auto build_npc_place_cfg = [&]() -> vicehud::npc::PlacementConfig {
        vicehud::npc::PlacementConfig pc{};
        pc.mode = (cfg.npc_placement == 1) ? vicehud::npc::PlacementMode::Hybrid
                                           : vicehud::npc::PlacementMode::Bar;
        pc.max_lines = cfg.npc_max_lines;
        pc.max_head_slots = 2; // M2: up to 2 simultaneous overhead NPC slots (GFx slots 10 & 11)
        pc.head_distance_m = static_cast<float>(cfg.npc_head_distance_m);
        pc.head_scale_pct = cfg.npc_head_scale_pct;
        pc.smooth_tau_ms = 12u;
        pc.reduced_motion = cfg.reduced_motion;
        pc.allow_unknown_visibility = true; // Pure read-only mode (0 game hooks)
        pc.clamp();
        return pc;
    };

    // Bottom / standalone dialogue subtitle anti-flicker presenter state (uses full canonical display identity, R2 P1-02)
    uint32_t own_id = 0;
    vicehud_bar::BottomPresenterState own_bar{};
    uint16_t own_npc_slot = 0xffff;
    uint64_t own_npc_lock_until = 0;
    struct DialogueSig {
        std::string renderer;
        std::string lang_mode;
        std::string pos_preset;
        std::string story_policy;
        float bar_y = 2100.0f;
        float font_scale = 1.0f;
        float line_gap = 12.0f;
        bool bg = false;
        float bg_alpha = 0.55f;
        bool anim = true;
        bool reduced_motion = false;
        std::string active_lang;
        bool differs(const DialogueSig& o) const {
            return renderer != o.renderer || lang_mode != o.lang_mode ||
                   pos_preset != o.pos_preset || story_policy != o.story_policy ||
                   std::fabs(bar_y - o.bar_y) > 0.5f ||
                   std::fabs(font_scale - o.font_scale) > 1e-3f ||
                   std::fabs(line_gap - o.line_gap) > 0.1f ||
                   bg != o.bg || std::fabs(bg_alpha - o.bg_alpha) > 1e-3f ||
                   anim != o.anim || reduced_motion != o.reduced_motion ||
                   active_lang != o.active_lang;
        }
    };
    auto capture_dlg_sig = [&]() -> DialogueSig {
        return {cfg.dialogue_renderer, cfg.dialogue_lang_mode, cfg.dialogue_pos_preset,
                cfg.dialogue_story_policy, cfg.dialogue_bar_y, cfg.bilingual_font_scale,
                cfg.bilingual_line_gap, cfg.bilingual_bg, cfg.bilingual_bg_alpha,
                cfg.bilingual_anim, cfg.reduced_motion, g_lang.active_code};
    };
    DialogueSig prev_dlg_sig = capture_dlg_sig();

    auto clear_bottom_state = [&](uint64_t now_ts, bool withdraw_native, bool clear_bil, bool instant_bil) {
        if (withdraw_native && own_id) {
            bridge.withdraw(own_id);
            own_id = 0;
        }
        if (clear_bil && card.installed) {
            card.clear_dialogue_bar(now_ts, instant_bil);
        }
        own_bar = vicehud_bar::BottomPresenterState{};
    };

    int mem_fail_streak = 0;

    uint32_t last_gt = 0;
    uint64_t last_gt_change_ms = mono_ms();
    uint64_t total_shown_sub = 0;
    uint64_t total_shown_card = 0;
    uint64_t total_shown_lyrics = 0;
    uint64_t total_dropped_radio = 0;
    uint64_t total_dropped_mix = 0;
    uint32_t last_song_tid = 0;
    size_t last_song_cue_idx = static_cast<size_t>(-1);
    uint64_t last_diag_tuned = 0;
    uint8_t last_diag_on = 0xff;
    uint32_t last_diag_tid = 0;
    uint64_t last_stat_ms = mono_ms();
    uint64_t last_card_retry_ms = mono_ms();
    uint64_t last_passenger_mix_ms = 0;
    std::unordered_map<std::string, uint64_t> drop_log_cd;

    auto log_drop = [&](const std::string& key, uint64_t now, const char* reason, float g, uint16_t ctrl) {
        auto it = drop_log_cd.find(key);
        if (it != drop_log_cd.end() && now - it->second < 5000) return;
        drop_log_cd[key] = now;
        if (drop_log_cd.size() > 256) drop_log_cd.clear();
        logf("DROP %s reason=%s g=%.4f ctrl=%u", key.c_str(), reason, g, static_cast<unsigned>(ctrl));
    };

    auto get_bank = [&](uint16_t b) -> const CachedBank* {
        uint64_t res = 0;
        if (!mem.get(bank_pool + static_cast<uint64_t>(b) * kBankStride + 8, res) || res < 0x10000000ULL)
            return nullptr;
        uint64_t refs[3]{};
        if (!mem.read(res + 0x30, refs, sizeof(refs))) return nullptr;
        uint64_t adat_ptr = refs[0];
        uint64_t table_ptr = refs[2];
        if (adat_ptr < 0x10000000ULL || table_ptr < 0x10000000ULL) return nullptr;

        uint32_t hdr[4]{};
        if (!mem.read(adat_ptr, hdr, sizeof(hdr)) || hdr[0] != 0x54414441u) return nullptr;
        uint32_t flags = hdr[1], cnt = hdr[2];
        uint8_t layout = static_cast<uint8_t>((flags >> 16) & 0xffu);
        if (cnt == 0 || cnt > 32768) return nullptr;

        uint32_t first_w = 0, last_w = 0;
        if (!mem.get(table_ptr, first_w)) return nullptr;
        if (cnt > 1) {
            if (!mem.get(table_ptr + static_cast<uint64_t>(cnt - 1) * 4, last_w)) return nullptr;
        } else {
            last_w = first_w;
        }

        auto it = bank_cache.find(b);
        if (it != bank_cache.end() &&
            it->second.adat_ptr == adat_ptr &&
            it->second.table_ptr == table_ptr &&
            it->second.flags == flags &&
            it->second.count == cnt &&
            it->second.first_word == first_w &&
            it->second.last_word == last_w) {
            return &it->second;
        }

        CachedBank cb;
        cb.adat_ptr = adat_ptr;
        cb.table_ptr = table_ptr;
        cb.flags = flags;
        cb.layout = layout;
        cb.count = cnt;
        cb.first_word = first_w;
        cb.last_word = last_w;

        if (layout == 0x02 || (layout == 0x25 && cnt == 2)) {
            std::vector<uint32_t> words(cnt);
            if (!mem.read(table_ptr, words.data(), cnt * 4)) return nullptr;
            BankMatchInfo mi = bank_tbl.match_adat(layout, words);
            cb.matched_bank = mi.bank_idx;
            if (cb.matched_bank >= 0) {
                const auto& br = bank_tbl.banks[cb.matched_bank];
                logf("BANK slot=%u lay=0x%02x -> 0x%llx p=%u hit=%u/%u uniq=%u",
                     static_cast<unsigned>(b), static_cast<unsigned>(layout),
                     static_cast<unsigned long long>(br.bank_val), static_cast<unsigned>(br.prio),
                     mi.hit, static_cast<unsigned>(br.stream_cnt), mi.uniq);
            }
        }
        auto [ins, _] = bank_cache.insert_or_assign(b, std::move(cb));
        return &ins->second;
    };

    while (!g_stop) {
        if (access(kStopPath, F_OK) == 0) {
            logf("Stop sentinel %s detected; exiting cleanly", kStopPath);
            g_stop = 1;
            break;
        }

        uint64_t now = mono_ms();
        uint32_t gt = 0;
        uint8_t p_code = 0, p_user = 0, p_sys = 0, hud_ready = 1;
        // Hardened liveness gate (unified with HeadTrackerThread via strictly-sequenced probe_process_confirmed_gone):
        // exit immediately when ESRCH confirms process gone, and require 3 consecutive memory read failures otherwise.
        if (vicehud_dialogue::probe_process_confirmed_gone([&]() { return kill(pid, 0); })) {
            logf("Lost process PID %d (game exited, ESRCH)", static_cast<int>(pid));
            pad.installed = false;
            bridge.installed = false;
            card.installed = false;
            break;
        }
        const auto live_dec = vicehud_dialogue::evaluate_mem_liveness(mem.get(kAddrGameTimeMs, gt), mem_fail_streak, 3);
        if (live_dec == vicehud_dialogue::LivenessDecision::ProcessGone) {
            logf("Lost process PID %d (game exited, mem read failed 3x)", static_cast<int>(pid));
            pad.installed = false;
            bridge.installed = false;
            card.installed = false;
            break;
        }
        if (live_dec == vicehud_dialogue::LivenessDecision::TransientSkip) {
            usleep(25000);
            continue;
        }
        mem.get(kAddrCodePaused, p_code);
        mem.get(kAddrUserPaused, p_user);
        mem.get(kAddrSysPaused, p_sys);
        mem.get(kAddrHudReady, hud_ready);
        if (gt != last_gt) {
            last_gt = gt;
            last_gt_change_ms = now;
        }
        bool paused = (p_code != 0 || p_user != 0 || p_sys != 0 || (now - last_gt_change_ms > 250));

        // Hot-reload ViceConfig from Web Settings UI (g_cfg_gen) or direct /data/vicehud/config.ini edits
        if (now - last_cfg_poll_ms >= 500ULL) {
            last_cfg_poll_ms = now;
            uint32_t cur_gen = g_cfg_gen.load(std::memory_order_acquire);
            bool reloaded = false;
            if (cur_gen != seen_cfg_gen) {
                pthread_mutex_lock(&g_cfg_mtx);
                cfg = g_shared_cfg;
                pthread_mutex_unlock(&g_cfg_mtx);
                seen_cfg_gen = cur_gen;
                struct stat st_cfg{};
                if (stat(kConfigPath, &st_cfg) == 0) last_cfg_mtime = st_cfg.st_mtime;
                reloaded = true;
            } else {
                struct stat st_cfg{};
                if (stat(kConfigPath, &st_cfg) == 0 && st_cfg.st_mtime != last_cfg_mtime) {
                    last_cfg_mtime = st_cfg.st_mtime;
                    ViceConfig tmp = cfg;
                    if (tmp.load(kConfigPath)) {
                        cfg = tmp;
                        pthread_mutex_lock(&g_cfg_mtx);
                        g_shared_cfg = cfg;
                        pthread_mutex_unlock(&g_cfg_mtx);
                        reloaded = true;
                    }
                }
            }
            if (reloaded) {
                refresh_active_lang(cfg);
                DialogueSig cur_sig = capture_dlg_sig();
                if (cur_sig.differs(prev_dlg_sig)) {
                    clear_bottom_state(now, true, true, true);
                    npc_placer.clear_story_skipped();
                    prev_dlg_sig = std::move(cur_sig);
                }
                if (menu.is_open() && card.installed) {
                    card.render_menu_frame(menu.build_view(cfg, g_lang, build_supports_dialogue_backdrop()), now);
                } else {
                    card.on_config_reloaded(now);
                }
                logf("Config hot-reloaded (en=%d dlg=%s/%s/%s/%s y=%.0f sc=%.2f gap=%.0f bg=%d(%.2f) ui_lang=%s active=%s pol=%s lyr=%d banner=%d/%d npc_place=%s combo=%d)",
                     cfg.enabled ? 1 : 0, cfg.dialogue_renderer.c_str(), cfg.dialogue_lang_mode.c_str(),
                     cfg.dialogue_pos_preset.c_str(), cfg.dialogue_story_policy.c_str(),
                     cfg.dialogue_bar_y, cfg.bilingual_font_scale, cfg.bilingual_line_gap,
                     cfg.bilingual_bg ? 1 : 0, cfg.bilingual_bg_alpha,
                     cfg.ui_lang.c_str(), g_lang.active_code.c_str(),
                     cfg.police_tactical ? "tactical" : "basic",
                     cfg.lyrics_enabled ? 1 : 0, cfg.lyrics_banner ? 1 : 0, cfg.lyrics_station_keep ? 1 : 0,
                     cfg.npc_placement == 1 ? "hybrid" : "bar", cfg.menu_combo);
            }
        }

        // Retry attaching GFx card if HUD wasn't ready at launch (respecting LeonidaLoader timing gate),
        // or heal if HUD movie reloaded (e.g. save load). Also send startup toast on first live gameplay frame!
        if (!paused && hud_ready != 0) {
            if (!startup_toast_sent) {
                startup_toast_sent = true;
                std::string toast = std::string("~HC_0x") + kColorDispatch + "~" + g_lang.toast_started + "~s~";
                if (cfg.menu_combo >= 0 && cfg.menu_combo <= 4) {
                    toast += " · ";
                    toast += g_lang.combo_label(cfg.menu_combo);
                    if (!g_lang.toast_open_suffix.empty()) {
                        toast += " ";
                        toast += g_lang.toast_open_suffix;
                    }
                }
                uint32_t tid = bridge.submit(toast, 3000);
                if (tid) {
                    // Track toast as own_id so inspect_sub_mgr does NOT misclassify it as story_visible!
                    own_id = tid;
                    own_bar.own_prio = -1;
                    own_bar.own_keys = {toast};
                    own_bar.own_display_sig = toast;
                    own_bar.own_shown_ms = now;
                    own_bar.own_expire_ms = now + 3000ULL;
                }
            }
            if (!card.installed && now - last_card_retry_ms >= 1000) {
                last_card_retry_ms = now;
                if (can_install_card(now)) {
                    card.install(pad.blocks_card_install, use_code_hook());
                    sync_rt_card_status();
                }
            } else if (card.installed) {
                card.check_hud_health(now);
            }
        }

        // ---- In-Game Native 4K GFx Gamepad Settings Menu (pure offline, zero PKG, 500ms anti-lockout watchdog) ----
        if (pad.installed && card.installed) {
            vicehud_menu::PadSample ps{};
            if (pad.poll(ps)) {
                const bool supports_bg = build_supports_dialogue_backdrop();
                bool can_open_menu = (!paused && hud_ready != 0 && ps.connected);
                auto mo = menu.update(ps, can_open_menu, cfg, g_lang, now, supports_bg);
                pad.apply_suppress(mo.suppress_mask, ps.pad_ticks);
                if (mo.reset_all_triggered) {
                    // R1 P2-02: Reset All restores ui_lang="auto"; sync g_lang, g_game_script_locale & status immediately!
                    refresh_active_lang(cfg);
                    menu.set_external_toast(g_lang.toast_reset_all_done, vicehud_html::MenuTone::Success, now, 3000ULL);
                    npc_color_assigner.reset();
                    DialogueSig cur_sig = capture_dlg_sig();
                    if (cur_sig.differs(prev_dlg_sig)) {
                        clear_bottom_state(now, true, true, true);
                        npc_placer.clear_story_skipped();
                        prev_dlg_sig = std::move(cur_sig);
                    }
                }
                if (mo.opened_now) {
                    clear_bottom_state(now, true, true, true);
                    vicehud::npc::FrameInput mi{};
                    mi.now_ms = now;
                    mi.session_id = npc_session_id;
                    mi.enabled = cfg.enabled;
                    mi.menu_open = true;
                    npc_placer.update(mi, build_npc_place_cfg());
                    last_head_cue_keys[0] = {};
                    last_head_cue_keys[1] = {};
                    head_tracker.clear_targets();
                    card.enter_menu_mode(now);
                    card.render_menu_frame(menu.build_view(cfg, g_lang, supports_bg), now);
                    logf("NativeMenu: Opened via gamepad combo (mode=%d)", cfg.menu_combo);
                } else if (mo.closed_now) {
                    bool saved_ok = false;
                    pthread_mutex_lock(&g_cfg_mtx);
                    saved_ok = cfg.save(kConfigPath);
                    g_shared_cfg = cfg;
                    seen_cfg_gen = g_cfg_gen.fetch_add(1u, std::memory_order_acq_rel) + 1u;
                    pthread_mutex_unlock(&g_cfg_mtx);
                    struct stat st_cfg{};
                    if (saved_ok && stat(kConfigPath, &st_cfg) == 0) last_cfg_mtime = st_cfg.st_mtime;
                    DialogueSig cur_sig = capture_dlg_sig();
                    if (cur_sig.differs(prev_dlg_sig)) {
                        npc_placer.clear_story_skipped();
                        prev_dlg_sig = std::move(cur_sig);
                    }
                    refresh_active_lang(cfg);
                    card.exit_menu_mode(now);
                    if (saved_ok) {
                        logf("NativeMenu: Saved config.ini & closed cleanly");
                    } else {
                        logf("NativeMenu: WARNING failed to save %s (active in memory only; will not persist across restart)", kConfigPath);
                        std::string warn = std::string("~HC_0x") + kColorPolice + "~ViceHUD: config.ini save failed (active in memory)~s~";
                        uint32_t wid = bridge.submit(warn, 3500);
                        if (wid) {
                            own_id = wid;
                            own_bar.own_prio = -1;
                            own_bar.own_keys = {warn};
                            own_bar.own_display_sig = warn;
                            own_bar.own_shown_ms = now;
                            own_bar.own_expire_ms = now + 3500ULL;
                        }
                    }
                } else if (mo.need_render && menu.is_open()) {
                    card.render_menu_frame(menu.build_view(cfg, g_lang, supports_bg), now);
                } else if (menu.is_open() && card.needs_preview_tick(now)) {
                    card.advance_preview_pill(now);
                    card.render_menu_frame(menu.build_view(cfg, g_lang, supports_bg), now);
                } else if (menu.is_open() && card.poll_menu_calibration(now)) {
                    card.render_menu_frame(menu.build_view(cfg, g_lang, supports_bg), now);
                }
                if (menu.is_open()) {
                    usleep(20000);
                    continue;
                }
            }
        }

        SubMgrState sm = inspect_sub_mgr(mem, own_id);
        if (own_id && sm.ok && !sm.own_visible && now > own_bar.own_expire_ms) {
            own_id = 0;
            own_bar = vicehud_bar::BottomPresenterState{};
        }

        // Hide left card & lyrics cleanly on pause / map / menu / HUD hidden
        bool hide_card = (paused || hud_ready == 0);

        if (paused) {
            clear_bottom_state(now, true, true, true);
            vicehud::npc::FrameInput pi{};
            pi.now_ms = now;
            pi.session_id = npc_session_id;
            pi.enabled = cfg.enabled;
            pi.paused = true;
            npc_placer.update(pi, build_npc_place_cfg());
            head_tracker.clear_targets();
            card.clear_npc_heads();
            card.sync(now, hide_card);
            usleep(40000);
            continue;
        }

        // Single authoritative dialogue & story gate (Yield vs Independent standalone bar):
        // Native bar ALWAYS yields to story + 2.0s cooldown; Standalone bar respects dialogue_story_policy.
        const auto eff_dlg = cfg.effective_dialogue(card.installed, build_supports_dialogue_backdrop());
        const bool story_active = (sm.ok && sm.story_visible);
        if (story_active) {
            last_story_visible_ms = now;
        }
        const bool story_hold = story_active || (last_story_visible_ms != 0 && now - last_story_visible_ms < 2000ULL);
        const bool block_dialogue_for_story = vicehud_dialogue::should_block_dialogue_for_story(eff_dlg, story_hold);
        if (block_dialogue_for_story) {
            clear_bottom_state(now, true, true, true);
        } else if (story_hold && own_id) {
            // Standalone bar stays independent during story, while native own_id always withdraws cleanly
            bridge.withdraw(own_id);
            own_id = 0;
        }

        size_t mask_bytes = (pool_cnt + 7) / 8;
        if (!mem.read(kAddrActiveMask, mask.data(), mask_bytes) ||
            !mem.read(kAddrNodeKinds, kinds.data(), pool_cnt)) {
            card.sync(now, hide_card);
            usleep(25000);
            continue;
        }
        bool have_routes = mem.read(audio_engine + 0x1b80, ae_routes, sizeof(ae_routes));
        radio_mon.begin_tick(mem);

        std::vector<RawVoiceHit> raw_hits;
        raw_hits.reserve(16);

        for (uint32_t j = 0; j < pool_cnt; ++j) {
            if (!(mask[j >> 3] & (1u << (j & 7u)))) {
                slots[j] = SlotTrack{};
                continue;
            }
            if (kinds[j] != 0) continue;

            if (!mem.read(pool_base + static_cast<uint64_t>(j) * pool_stride, node_buf, sizeof(node_buf)))
                continue;
            uint64_t vt = 0, dec = 0;
            std::memcpy(&vt, node_buf, 8);
            std::memcpy(&dec, node_buf + 0x60, 8);
            if (vt != kAddrWaveVtable || dec == 0) continue;

            uint16_t out_bufs[4]{0xffff, 0xffff, 0xffff, 0xffff};
            std::memcpy(out_bufs, node_buf + 0x08, 8);
            if (out_bufs[0] == 0xffff && out_bufs[1] == 0xffff) continue;

            uint16_t route_slot = 0xffff, ctrl = 0xffff, bank = 0xffff, ord = 0xffff;
            std::memcpy(&route_slot, node_buf + 0x32, 2);
            std::memcpy(&ctrl, node_buf + 0x34, 2);
            std::memcpy(&bank, node_buf + 0x68, 2);
            std::memcpy(&ord,  node_buf + 0x6a, 2);

            uint32_t c0 = 0;
            std::memcpy(&c0, node_buf + 0xc0, 4);
            // Mono speech (police/NPC, ctrl==0xffff) uses c0==1 & (flags&3)==2;
            // ALL radio controller streams (ctrl<256: DJ chatter, commercials, talk shows — both lay=0x02 and lay=0x25, mono or stereo)
            // are admitted with c0==1 or c0==2 so stereo DJ/ads/talk shows are never dropped!
            bool is_radio_ctrl = (ctrl < 256u && (c0 == 1u || c0 == 2u));
            if (!is_radio_ctrl && (c0 != 1u || (node_buf[0x117] & 3u) != 2u)) continue;

            if (have_routes && route_slot < 0x300) {
                uint16_t hi = static_cast<uint16_t>((ae_routes[route_slot] >> 32) & 0xffffu);
                if ((hi & 0x7fffu) == 0x7fffu || (hi & 0x8000u) != 0) continue;
            }

            uint16_t rate = 0, ch = 1;
            uint32_t samp = 0, len = 0;
            std::memcpy(&ch,   node_buf + 0x78, 2);
            std::memcpy(&samp, node_buf + 0xac, 4);
            std::memcpy(&rate, node_buf + 0xbc, 2);
            std::memcpy(&len,  node_buf + 0xd8, 4);
            if (bank >= 32768 || rate < 8000 || len == 0 || samp >= len) continue;

            auto& st = slots[j];
            bool same_clip = (st.bank == bank && st.ord == ord && samp >= st.samp);
            bool advancing = (same_clip && samp > st.samp);
            if (!same_clip) {
                st.instance_id = next_voice_instance_id++;
                st.last_adv_ms = 0;
                st.admitted = false;
                st.via_fe = false;
                st.last_good_gain_ms = 0;
            }
            st.bank = bank;
            st.ord = ord;
            st.samp = samp;
            if (advancing) st.last_adv_ms = now;
            if (st.last_adv_ms == 0 || now - st.last_adv_ms > 420) continue;
            if (ctrl < ctrl_audio_active_ms.size()) {
                ctrl_audio_active_ms[ctrl] = now;
            }

            const CachedBank* cb = get_bank(bank);
            if (!cb || cb->matched_bank < 0 || ord >= cb->count) continue;
            if (cb->layout == 0x25 && ord != 1) continue;

            uint32_t raw_word = 0;
            if (!mem.get(cb->table_ptr + static_cast<uint64_t>(ord) * 4, raw_word)) continue;
            uint32_t sid = raw_word & 0x1fffffffu;

            int prio = -1;
            std::string asset;
            if (!bank_tbl.lookup_asset(cb->matched_bank, sid, ord, prio, asset)) continue;

            auto tr = track_cache.find(prio, asset);
            if (!tr || tr->cues.empty()) continue;

            uint32_t denom = rate;
            if (cb->layout == 0x25 && ch >= 1 && ch <= 2) denom = rate * ch;
            uint32_t pos_ms = static_cast<uint32_t>((static_cast<uint64_t>(samp) * 1000ULL) / denom);
            uint32_t dur_ms = static_cast<uint32_t>((static_cast<uint64_t>(len) * 1000ULL) / denom);

            for (size_t ci = 0; ci < tr->cues.size(); ++ci) {
                const auto& cue = tr->cues[ci];
                uint32_t ce = cue.end > cue.start ? cue.end : dur_ms;
                if (pos_ms + 120 >= cue.start && pos_ms <= ce + 150) {
                    uint32_t rem = (ce > pos_ms) ? (ce - pos_ms) : 450u;
                    if (rem < 450u) rem = 450u;
                    RawVoiceHit rh{};
                    rh.prio = prio;
                    rh.slot = static_cast<uint16_t>(j);
                    rh.ctrl = ctrl;
                    rh.bank = bank;
                    rh.ord = ord;
                    rh.instance_id = st.instance_id;
                    rh.cue_idx = static_cast<uint32_t>(ci);
                    std::memcpy(rh.out_bufs, out_bufs, sizeof(out_bufs));
                    rh.asset = std::move(asset);
                    rh.pos_ms = pos_ms;
                    rh.rem_ms = rem;
                    rh.cue = cue;
                    raw_hits.push_back(std::move(rh));
                    break;
                }
            }
        }

        // Build MixerSnapshot on ticks with actual matched voice hits, OR every 150ms in passenger seat
        // to resolve partner-driven car radio lane from RadioMgr+0x980 (saves 80%+ idle kernel IPC!)
        bool need_passenger_mix = radio_mon.needs_passenger_resolve() && (now - last_passenger_mix_ms >= 150ULL);
        bool have_mix = false;
        if (!raw_hits.empty() || need_passenger_mix) {
            have_mix = mixer_snap.build(mem, pool_base, pool_cnt, pool_stride, mask.data(), kinds.data());
            if (have_mix && radio_mon.needs_passenger_resolve()) {
                last_passenger_mix_ms = now;
                radio_mon.resolve_passenger_station(mem, mixer_snap.radio_lane_gains(), now);
            }
        }

        // ---- Right-Side Native 4K GFx Continuous Scrolling Bilingual Lyrics + Song Banner ----
        const bool hide_lyrics_for_story =
            cfg.lyrics_hide_on_story && last_story_visible_ms != 0 && (now - last_story_visible_ms < 2500ULL);
        if (card.installed && cfg.lyrics_enabled && hide_lyrics_for_story) {
            card.fade_out_lyrics(260u, now);
        } else if (card.installed && cfg.lyrics_enabled) {
            std::shared_ptr<const Track> song_tr;
            StationProbeDiag diag{};
            ActiveSong song = radio_mon.detect_active_song(mem, audio_engine, ae_routes, have_routes,
                                                           track_cache, song_tr, &diag);
            if (diag.tuned_sp != last_diag_tuned || diag.radio_on != last_diag_on || diag.tid != last_diag_tid) {
                last_diag_tuned = diag.tuned_sp;
                last_diag_on = diag.radio_on;
                last_diag_tid = diag.tid;
                logf("RADIO STATE tuned=0x%llx on=%u ctrl=%u st=0x%08x tcnt=%u tid=%08x vhi=%d pos=%ums/%ums",
                     static_cast<unsigned long long>(diag.tuned_sp), static_cast<unsigned>(diag.radio_on),
                     static_cast<unsigned>(diag.ctrl), diag.st_hash, diag.tcnt, diag.tid,
                     diag.in_vhi ? 1 : 0, diag.pos_ms, diag.dur_ms);
            }

            // Double-lock lyrics: live WavePool audio stream + playback clock Freeze Guard (auto-clears stalled track)
            bool clock_advancing = false;
            if (song.active) {
                if (song.track_id != freeze_tid || song.pos_ms != freeze_pos_ms) {
                    freeze_tid = song.track_id;
                    freeze_pos_ms = song.pos_ms;
                    freeze_last_adv_ms = now;
                }
                clock_advancing = (now - freeze_last_adv_ms <= 1800ULL);
            } else {
                freeze_tid = 0;
            }
            bool song_audio_live = song.active && clock_advancing &&
                                   song.ctrl < ctrl_audio_active_ms.size() &&
                                   ctrl_audio_active_ms[song.ctrl] != 0 &&
                                   (now - ctrl_audio_active_ms[song.ctrl] <= 1200ULL);
            if (song_audio_live && song_tr && !song_tr->cues.empty()) {
                if (song.track_id != last_song_tid) {
                    last_song_tid = song.track_id;
                    last_song_cue_idx = static_cast<size_t>(-1);
                    const TrackMeta* tm = find_track_meta(song.track_id);
                    std::string title  = tm ? tm->title  : std::string{};
                    std::string artist = tm ? tm->artist : std::string{};
                    std::string stname = station_names.resolve(mem, song.station_hash);
                    card.on_song_start(song.track_id, title, artist, stname, now);
                    logf("MUSIC START st=0x%08x(%s) ctrl=%u tuned=%d tid=%08x '%s - %s' pos=%ums/%ums cues=%zu",
                         song.station_hash, stname.c_str(), static_cast<unsigned>(song.ctrl), song.is_tuned ? 1 : 0,
                         song.track_id, title.c_str(), artist.c_str(), song.pos_ms, song.dur_ms, song_tr->cues.size());
                }
                const auto& cues = song_tr->cues;
                auto find_next_real = [&](size_t from) -> size_t {
                    for (size_t k = from; k < cues.size(); ++k) {
                        if (!is_stage_direction_cue(cues[k])) return k;
                    }
                    return static_cast<size_t>(-1);
                };
                auto find_prev_real = [&](size_t before) -> size_t {
                    for (size_t k = before; k > 0; --k) {
                        if (!is_stage_direction_cue(cues[k - 1])) return k - 1;
                    }
                    return static_cast<size_t>(-1);
                };
                size_t prev_i = static_cast<size_t>(-1);
                size_t cur_i  = static_cast<size_t>(-1);
                size_t nxt_i  = static_cast<size_t>(-1);
                for (size_t ci = 0; ci < cues.size(); ++ci) {
                    if (is_stage_direction_cue(cues[ci])) continue;
                    uint32_t cs = static_cast<uint32_t>(cues[ci].start);
                    uint32_t ce = static_cast<uint32_t>(cues[ci].end);
                    size_t next_real = find_next_real(ci + 1);
                    // Continuous lyrics timeline: keep current line on screen seamlessly across normal phrasing gaps (<= 8.5s);
                    // only fade out into instrumental interlude when silence between sung lines exceeds 8.5s!
                    uint32_t hold_end = ce + 1200u;
                    if (next_real != static_cast<size_t>(-1)) {
                        uint32_t ns = static_cast<uint32_t>(cues[next_real].start);
                        if (ns > ce && ns - ce <= 8500u) {
                            hold_end = (ns > 180u) ? (ns - 180u) : ns;
                        } else if (ns > ce) {
                            hold_end = std::min(ce + 1200u, ns > 180u ? ns - 180u : ns);
                        }
                    }
                    if (song.pos_ms + 180u >= cs && song.pos_ms <= hold_end) {
                        cur_i = ci;
                        size_t pr = find_prev_real(ci);
                        if (pr != static_cast<size_t>(-1) &&
                            cs <= static_cast<uint32_t>(cues[pr].end) + 15000u) {
                            prev_i = pr;
                        }
                        if (next_real != static_cast<size_t>(-1) &&
                            static_cast<uint32_t>(cues[next_real].start) <= ce + 18000u) {
                            nxt_i = next_real;
                        }
                        break;
                    }
                    if (cs > song.pos_ms) {
                        if (cs - song.pos_ms <= 3500u) nxt_i = ci;
                        break;
                    }
                }

                LyricCueInput prev_in{}, cur_in{}, nxt_in{};
                if (prev_i != static_cast<size_t>(-1)) {
                    prev_in = {true, prev_i, cues[prev_i].text, cues[prev_i].original};
                }
                if (cur_i != static_cast<size_t>(-1)) {
                    cur_in = {true, cur_i, cues[cur_i].text, cues[cur_i].original};
                    if (cur_i != last_song_cue_idx) {
                        last_song_cue_idx = cur_i;
                        ++total_shown_lyrics;
                        if (total_shown_lyrics <= 10 || cur_i == 0) {
                            logf("LYRIC tid=%08x @%ums [%zu] -> %s", song.track_id, song.pos_ms, cur_i,
                                 (!cur_in.zh.empty() ? cur_in.zh : cur_in.en).c_str());
                        }
                    }
                }
                if (nxt_i != static_cast<size_t>(-1)) {
                    nxt_in = {true, nxt_i, cues[nxt_i].text, cues[nxt_i].original};
                }
                card.update_scrolling_lyrics(song.track_id, prev_in, cur_in, nxt_in, now);
            } else {
                if (last_song_tid != 0) {
                    logf("MUSIC STOP tid=%08x", last_song_tid);
                    last_song_tid = 0;
                    last_song_cue_idx = static_cast<size_t>(-1);
                }
                card.on_song_stop(now);
            }
        }

        struct AudibleNpc {
            const RawVoiceHit* hit = nullptr;
            float sort_g = 0.0f;
            const char* bus = "NoAE";
        };
        std::vector<AudibleNpc> audible_npcs;

        std::vector<Candidate> cands;
        if (!raw_hits.empty()) {
            cands.reserve(raw_hits.size());
            audible_npcs.reserve(raw_hits.size());

            for (const auto& h : raw_hits) {
                auto& st = slots[h.slot];
                VoiceMixInfo mv = have_mix ? mixer_snap.query_voice(mem, h.slot, h.out_bufs) : VoiceMixInfo{};

                if (h.prio == 2) {
                    float rad_g = (have_mix && mv.in_mixer) ? mv.gain_radio : 0.0f;
                    RadioCheck rc = radio_mon.check(mem, h.ctrl, rad_g, cfg.radio_world_gain);
                    if (!rc.active) {
                        ++total_dropped_radio;
                        log_drop("p2:" + h.asset, now, "radio_off", rad_g, h.ctrl);
                        continue;
                    }
                    float g = rc.is_tuned ? std::max(rad_g, 1.0f) : rad_g;
                    auto bp = make_bottom_cue(2, h.cue, eff_dlg.lang_mode, eff_dlg.use_standalone_bar() && eff_dlg.is_bilingual());
                    if (!bp.skip) {
                        cands.push_back({3, rc.is_tuned ? 0 : 1, g, h.slot, rc.is_tuned ? "RadioTuned" : "RadioWorld",
                                         h.asset, h.pos_ms, h.rem_ms, bp.formatted, bp.display_key,
                                         bp.tag, bp.tag_hex, bp.text, bp.en});
                    }
                    continue;
                }

                if (h.prio == 0) {
                    bool ok = false;
                    bool via_fe = false;
                    float eff_g = 0.0f;
                    const char* bus_nm = "NoAE";

                    if (have_mix) {
                        if (mv.in_mixer) {
                            float pol_thr = st.admitted ? cfg.pol_keep_gain : cfg.pol_min_gain;
                            if (mv.has_fe && mv.gain_fe >= kMinGainScannerFE) {
                                ok = true; via_fe = true; eff_g = mv.gain_fe; bus_nm = "ScannerFE";
                            } else if (mv.has_speech && mv.gain_speech >= pol_thr) {
                                ok = true; eff_g = mv.gain_speech; bus_nm = "Speech";
                            } else if (mv.has_pos && !mv.pos_blocked_or_closed && mv.gain_pos >= kMinGainScannerPos) {
                                ok = true; eff_g = mv.gain_pos; bus_nm = "ScannerPos";
                            } else if (mv.has_spchdsp && ((!mv.has_pos && mv.gain_spchdsp >= pol_thr) || mv.gain_spchdsp >= 0.08f)) {
                                ok = true; eff_g = mv.gain_spchdsp; bus_nm = "SpchDsp";
                            }
                        }
                        // Hysteresis grace: keep an already-admitted active line across brief dip
                        if (!ok && st.admitted && st.last_good_gain_ms && now - st.last_good_gain_ms <= cfg.hysteresis_ms) {
                            ok = true;
                            via_fe = st.via_fe;
                            eff_g = cfg.pol_keep_gain;
                            bus_nm = "Hold";
                        }
                    } else {
                        ok = true; eff_g = 0.5f;
                    }

                    if (!ok) {
                        ++total_dropped_mix;
                        float best_g = std::max({mv.gain_fe, mv.gain_speech, mv.gain_pos, mv.gain_spchdsp});
                        const char* why = !mv.in_mixer ? "no_mix"
                                          : (mv.pos_blocked_or_closed ? "scannerpos_closed"
                                          : (mv.has_pos ? "scannerpos_low" : "police_gain_low"));
                        log_drop("p0:" + h.asset, now, why, best_g, h.ctrl);
                        continue;
                    }
                    st.admitted = true;
                    if (via_fe) st.via_fe = true;
                    if (std::strcmp(bus_nm, "Hold") != 0) st.last_good_gain_ms = now;

                    // Route Police Radio (Dispatch / Air Unit / Military / Intercom / ScannerFE) to Left Tactical Card!
                    PoliceRoleStyle rs = classify_police_role(h.cue, via_fe);
                    if (rs.is_radio_role && card.installed) {
                        uint32_t hold_ms = std::max<uint32_t>(h.rem_ms + 4500u, 7500u);
                        uint32_t bar_rgb = rs.bar_rgb;
                        std::string tag_hex = rs.tag_hex;
                        if (cfg.police_tactical) {
                            PoliceTacticalUpdate tev = classify_tactical_event(h.cue.role, h.cue.text, h.cue.original, g_lang);
                            bar_rgb = tev.bar_rgb;
                            tag_hex = tev.tag_hex;
                            card.apply_tactical_event(tev, now);
                        }
                        card.push_entry(rs.role_kind, rs.role_kind == PoliceRoleKind::Custom ? rs.tag : std::string{},
                                        h.cue.text, h.cue.original, bar_rgb, tag_hex, rs.urgency, hold_ms, now);
                        ++total_shown_card;
                        log_drop("card:" + h.asset, now, bus_nm, eff_g, h.ctrl);
                        continue;
                    }

                    int bprio = rs.is_radio_role ? 0 : 1;
                    int sp = via_fe ? 0 : 1;
                    auto bp = make_bottom_cue(0, h.cue, eff_dlg.lang_mode, eff_dlg.use_standalone_bar() && eff_dlg.is_bilingual());
                    if (!bp.skip) {
                        cands.push_back({bprio, sp, eff_g, h.slot, bus_nm, h.asset, h.pos_ms, h.rem_ms,
                                         bp.formatted, bp.display_key, bp.tag, bp.tag_hex, bp.text, bp.en});
                    }
                    continue;
                }

                // prio == 1 (NPC) with configurable off/1/2 line limit, distance threshold, hysteresis & active-speaker lock
                if (cfg.npc_max_lines <= 0) {
                    continue;
                }
                float npc_g = 0.0f;
                bool npc_ok = false;
                const char* npc_bus = "NoAE";
                const float npc_min_thr = cfg.npc_min_gain;
                const float npc_keep_thr = cfg.npc_keep_gain;
                if (have_mix) {
                    if (mv.in_mixer) {
                        npc_g = std::max(mv.gain_speech, mv.gain_spchdsp);
                        float thr = st.admitted ? npc_keep_thr : npc_min_thr;
                        if (npc_g >= thr) {
                            npc_ok = true;
                            npc_bus = mv.primary_bus;
                            st.last_good_gain_ms = now;
                        }
                    }
                    if (!npc_ok && st.admitted && st.last_good_gain_ms && now - st.last_good_gain_ms <= cfg.hysteresis_ms) {
                        npc_ok = true;
                        npc_g = npc_keep_thr;
                        npc_bus = "Hold";
                    }
                } else {
                    npc_ok = true; npc_g = 0.5f;
                }
                if (!npc_ok) {
                    ++total_dropped_mix;
                    log_drop("p1:" + h.asset, now, mv.in_mixer ? "npc_gain_low" : "no_mix", npc_g, h.ctrl);
                    continue;
                }
                st.admitted = true;
                float sort_g = npc_g;
                if (h.slot == own_npc_slot && now < own_npc_lock_until) {
                    sort_g += 0.15f; // Active-speaker lock: finish current pedestrian's conversation before switching
                }
                audible_npcs.push_back({&h, sort_g, npc_bus});
            }
        }

        // ---- v0.11.0-m1 NPC Placement Engine (Bar default vs Single-NPC Hybrid Overhead on GFx slot 10) ----
        std::sort(audible_npcs.begin(), audible_npcs.end(), [](const AudibleNpc& a, const AudibleNpc& b) {
            const int gcmp = vicehud_bar::compare_gain_desc(a.sort_g, b.sort_g);
            if (gcmp != 0) return gcmp < 0;
            if (a.hit->asset != b.hit->asset) return a.hit->asset < b.hit->asset;
            return a.hit->slot < b.hit->slot;
        });

        const bool try_hybrid_spatial = (cfg.enabled && cfg.npc_placement == 1 && cfg.npc_max_lines > 0 &&
                                         card.installed && !story_hold && !paused && hud_ready != 0 &&
                                         !audible_npcs.empty());
        bool have_spatial_vp = false;
        if (try_hybrid_spatial) {
            if (speaker_cache.size() > 256u) speaker_cache.clear();
            have_spatial_vp = npc_spatial.update_viewport(mem, *g_gp);
            npc_spatial.update_player_pos(mem, *g_gp);
            // Only perform the heavier CPedPool scan when at least one audible NPC is NOT yet bound
            // (with exponential backoff: immediate -> 250ms -> 900ms so unbound/distant NPCs don't stall the main loop!)
            bool need_scan = false;
            if (have_spatial_vp) {
                for (const auto& an : audible_npcs) {
                    const auto it = speaker_cache.find(an.hit->instance_id);
                    if (it == speaker_cache.end()) {
                        need_scan = true;
                        break;
                    }
                    if (!it->second.bound) {
                        const uint64_t cooldown = (it->second.probe_fails >= 2u) ? 900ULL : 250ULL;
                        if (now - it->second.last_probe_ms >= cooldown) {
                            need_scan = true;
                            break;
                        }
                    }
                }
            }
            if (need_scan) {
                npc_spatial.resolve_talking_speakers(mem, *g_gp,
                                                     static_cast<float>(cfg.npc_head_distance_m) + 6.0f,
                                                     speakers_by_slot);
                for (const auto& an : audible_npcs) {
                    const RawVoiceHit& h = *an.hit;
                    auto& cs = speaker_cache[h.instance_id];
                    if (cs.bound) continue;
                    cs.last_probe_ms = now;
                    auto sit = speakers_by_slot.find(h.slot);
                    const uint32_t expected_bank_ord =
                        static_cast<uint32_t>(h.bank) | (static_cast<uint32_t>(h.ord) << 16);
                    if (sit != speakers_by_slot.end() && sit->second.valid && !sit->second.conflicted &&
                        sit->second.bank_ord == expected_bank_ord) {
                        vicehud_ps5::PedHeadFastHandle fh{};
                        if (npc_spatial.prepare_ped_head_fast(mem, *g_gp, sit->second, fh)) {
                            cs.bound = true;
                            cs.probe_fails = 0;
                            cs.binding = sit->second;
                            cs.fh = fh;
                            continue;
                        }
                    }
                    ++cs.probe_fails;
                }
            }
        }

        vicehud::npc::FrameInput npc_in{};
        npc_in.now_ms = now;
        npc_in.session_id = npc_session_id;
        npc_in.enabled = cfg.enabled;
        npc_in.paused = paused;
        npc_in.story_active = story_active;
        npc_in.story_cooldown = (!story_active && story_hold);
        npc_in.allow_bar_during_story = !block_dialogue_for_story;
        npc_in.menu_open = false;
        npc_in.viewport = vicehud::npc::StageViewport::preset_2160p();
        npc_in.obstacles = card.collect_obstacles();
        npc_in.candidates.reserve(audible_npcs.size());
        std::vector<vicehud_ps5::PedHeadFastHandle> cand_fhs(audible_npcs.size());

        for (size_t idx = 0; idx < audible_npcs.size(); ++idx) {
            const RawVoiceHit& h = *audible_npcs[idx].hit;
            vicehud::npc::NpcCandidate nc{};
            nc.key = {npc_session_id, h.instance_id, static_cast<uint64_t>(h.cue_idx)};
            const bool npc_orig_safe = !h.cue.original.empty() && is_scaleform_safe_text(h.cue.original, g_game_script_locale);
            const auto ntxt = vicehud_dialogue::resolve_dialogue_text(eff_dlg.lang_mode, h.cue.text, h.cue.original, npc_orig_safe);
            nc.text = ntxt.primary;
            if (ntxt.want_bilingual && !ntxt.secondary.empty() && is_scaleform_safe_text(ntxt.secondary, g_game_script_locale)) {
                nc.sub_text = ntxt.secondary;
            }
            nc.remaining_ms = h.rem_ms;
            nc.audible = !ntxt.skip;

            if (try_hybrid_spatial && have_spatial_vp) {
                auto cit = speaker_cache.find(h.instance_id);
                if (cit != speaker_cache.end() && cit->second.bound && cit->second.fh.valid) {
                    vicehud_ps5::Vec3 head_w{};
                    uint32_t vis34 = 1;
                    bool gen_changed = false;
                    if (npc_spatial.read_ped_head_world_fast(mem, cit->second.fh, head_w, vis34, gen_changed)) {
                        head_w.z += 0.18f; // Lift cleanly above crown/hair
                        float sx = 0.0f, sy = 0.0f, cam_dist_m = 0.0f;
                        bool in_screen = false;
                        bool proj_ok = npc_spatial.project_4k(head_w, sx, sy, cam_dist_m, in_screen);
                        const float player_dist_m = npc_spatial.distance_to_player(head_w, cam_dist_m);
                        nc.has_head_sample = true;
                        nc.sample.key = nc.key;
                        nc.sample.actor = {static_cast<uint64_t>(cit->second.fh.pool_idx) + 1ULL,
                                           static_cast<uint64_t>(cit->second.fh.pool_gen)};
                        nc.sample.observed_ms = now;
                        nc.sample.visibility_ms = now;
                        nc.sample.x = sx;
                        nc.sample.y = sy;
                        // Option A: Player-to-NPC distance triggers head mode; Camera-to-NPC distance drives perspective scale
                        nc.sample.distance_m = player_dist_m;
                        nc.sample.visual_distance_m = cam_dist_m;
                        nc.sample.verified = true;
                        nc.sample.projected = proj_ok;
                        if (vis34 == 0u) {
                            nc.sample.visibility = vicehud::npc::Visibility::Blocked;
                        } else if (!proj_ok || !in_screen) {
                            nc.sample.visibility = vicehud::npc::Visibility::Offscreen;
                        } else {
                            nc.sample.visibility = vicehud::npc::Visibility::Unknown;
                        }
                        cand_fhs[idx] = cit->second.fh;
                    } else if (gen_changed) {
                        // Ped despawned / recycled -> invalidate cache & report changed generation to PlacementEngine
                        nc.has_head_sample = true;
                        nc.sample.key = nc.key;
                        nc.sample.actor = {static_cast<uint64_t>(cit->second.fh.pool_idx) + 1ULL,
                                           static_cast<uint64_t>(cit->second.fh.pool_gen) ^ 1ULL};
                        nc.sample.observed_ms = now;
                        nc.sample.verified = true;
                        nc.sample.projected = false;
                        nc.sample.visibility = vicehud::npc::Visibility::Offscreen;
                        cit->second.bound = false;
                        cit->second.fh = {};
                    }
                }
            }
            npc_in.candidates.push_back(std::move(nc));
        }

        const auto npc_decisions = npc_placer.update(npc_in, build_npc_place_cfg());
        const vicehud::npc::Decision* head_decs[2] = {nullptr, nullptr};
        vicehud_ps5::PedHeadFastHandle head_fhs[2]{};
        int head_color_slots[2] = {0, 0};
        if (last_npc_route_sig.size() > 256u) last_npc_route_sig.clear();

        // Post-routing multi-speaker NPC color assignment (R1 P1-02):
        // Assigns colors AFTER PlacementEngine decides Head / Bar / Hidden so:
        //   - Hidden / culled candidates NEVER steal colors from visible speakers.
        //   - Final two visible Head speakers ALWAYS receive distinct colors ({0,1} or {1,0}).
        //   - Top two visible Bar speakers also receive distinct colors when Head slots are empty.
        const size_t n_npc = std::min(npc_decisions.size(), audible_npcs.size());
        std::vector<vicehud_npc_style::NpcRoutedSpeaker> routed_npcs(n_npc);
        for (size_t k = 0; k < n_npc; ++k) {
            const auto& d = npc_decisions[k];
            if (d.route == vicehud::npc::Route::Head && d.head_slot >= 0 && d.head_slot < 2) {
                routed_npcs[k].kind = vicehud_npc_style::NpcRoutedKind::Head;
                routed_npcs[k].head_slot = d.head_slot;
            } else if (d.route == vicehud::npc::Route::Bar) {
                routed_npcs[k].kind = vicehud_npc_style::NpcRoutedKind::Bar;
            } else {
                routed_npcs[k].kind = vicehud_npc_style::NpcRoutedKind::Hidden;
            }
        }
        for (size_t k = 0; k < n_npc; ++k) {
            if (routed_npcs[k].kind == vicehud_npc_style::NpcRoutedKind::Hidden) continue;
            const RawVoiceHit& kh = *audible_npcs[k].hit;
            uint64_t ped_addr = 0ULL;
            if (k < cand_fhs.size() && cand_fhs[k].valid) ped_addr = cand_fhs[k].ped_addr;
            bool dup_bank = false;
            if (ped_addr == 0ULL && kh.bank != 0xffffu) {
                for (size_t m = 0; m < n_npc; ++m) {
                    if (m == k || routed_npcs[m].kind == vicehud_npc_style::NpcRoutedKind::Hidden) continue;
                    const RawVoiceHit& mh = *audible_npcs[m].hit;
                    if (mh.bank == kh.bank && mh.slot != kh.slot) {
                        dup_bank = true;
                        break;
                    }
                }
            }
            routed_npcs[k].speaker_key = vicehud_npc_style::make_npc_speaker_key(ped_addr, kh.bank, kh.slot, dup_bank);
        }
        const auto npc_color_slots = vicehud_npc_style::assign_routed_npc_colors(
            npc_color_assigner, routed_npcs, now, cfg.npc_speaker_colors);

        for (size_t idx = 0; idx < n_npc; ++idx) {
            const auto& d = npc_decisions[idx];
            const auto& an = audible_npcs[idx];
            const RawVoiceHit& h = *an.hit;
            if (cfg.npc_placement == 1) {
                uint64_t rk = (h.instance_id << 16) | (static_cast<uint64_t>(h.cue_idx) & 0xffffULL);
                uint16_t sig = static_cast<uint16_t>((static_cast<uint16_t>(d.route) << 8) |
                                                     static_cast<uint16_t>(d.reason));
                auto rit = last_npc_route_sig.find(rk);
                if (rit == last_npc_route_sig.end() || rit->second != sig) {
                    last_npc_route_sig[rk] = sig;
                    float log_dist = npc_in.candidates[idx].has_head_sample
                                         ? npc_in.candidates[idx].sample.distance_m
                                         : -1.0f;
                    logf("NPC_ROUTE slot=%u inst=%llu hs=%d route=%s reason=%s pdist=%.1fm xy=(%.0f,%.0f) font=%.0f -> %s",
                         static_cast<unsigned>(h.slot),
                         static_cast<unsigned long long>(h.instance_id),
                         d.head_slot,
                         vicehud::npc::route_name(d.route),
                         vicehud::npc::reason_name(d.reason),
                         log_dist, d.x, d.y, d.font_px, h.cue.text.c_str());
                }
            }
            if (d.route == vicehud::npc::Route::Head && d.head_slot >= 0 && d.head_slot < 2) {
                head_decs[d.head_slot] = &d;
                if (idx < cand_fhs.size()) head_fhs[d.head_slot] = cand_fhs[idx];
                if (idx < npc_color_slots.size()) head_color_slots[d.head_slot] = npc_color_slots[idx];
                if (d.head_slot == 0) {
                    own_npc_slot = h.slot;
                    own_npc_lock_until = now + std::max<uint64_t>(h.rem_ms + 500u, 4000ULL);
                }
            } else if (d.route == vicehud::npc::Route::Bar) {
                const int cslot = (idx < npc_color_slots.size()) ? npc_color_slots[idx] : 0;
                const auto npc_role = vicehud_npc_roles::lookup_npc_role_from_asset(h.asset);
                auto bp = make_bottom_cue(1, h.cue, eff_dlg.lang_mode, eff_dlg.use_standalone_bar() && eff_dlg.is_bilingual(), cslot, npc_role);
                if (!bp.skip) {
                    cands.push_back({2, 0, an.sort_g, h.slot, an.bus, h.asset, h.pos_ms, d.remaining_ms,
                                     bp.formatted, bp.display_key, bp.tag, bp.tag_hex, bp.text, bp.en});
                }
            }
        }
        uint64_t head_gens[2] = {0, 0};
        const bool dual_heads_colored = (cfg.npc_speaker_colors && head_decs[0] != nullptr && head_decs[1] != nullptr);
        for (int hs = 0; hs < 2; ++hs) {
            if (head_decs[hs]) {
                if (!(head_decs[hs]->key == last_head_cue_keys[hs])) {
                    last_head_cue_keys[hs] = head_decs[hs]->key;
                    ++total_shown_head;
                }
            } else {
                last_head_cue_keys[hs] = {};
            }
            const char* dot_hex = dual_heads_colored
                ? vicehud_npc_style::palette_for_slot(head_color_slots[hs]).hex_color
                : nullptr;
            head_gens[hs] = card.update_npc_head(hs, head_decs[hs], dot_hex);
        }

        // ---- Bottom / Standalone Dialogue Subtitle Scheduler (canonical full display identity, R2 P1-02) ----
        const bool use_standalone_bar = eff_dlg.use_standalone_bar();
        const bool cur_bottom_alive = use_standalone_bar ? card.is_dialogue_bar_visible() : (own_id != 0);

        std::vector<vicehud_bar::BottomScheduleCandidate> sched_in;
        sched_in.reserve(cands.size());
        for (size_t i = 0; i < cands.size(); ++i) {
            const auto& c = cands[i];
            sched_in.push_back({c.prio, c.sub_prio, c.gain, c.slot, c.rem_ms,
                                c.asset, c.formatted, c.display_key, i});
        }
        const auto sched = vicehud_bar::evaluate_bottom_schedule(
            std::move(sched_in), own_bar, static_cast<size_t>(cfg.npc_max_lines),
            cur_bottom_alive, block_dialogue_for_story, now, use_standalone_bar);

        std::vector<const Candidate*> picked;
        picked.reserve(sched.picked_indices.size());
        for (size_t idx : sched.picked_indices) {
            if (idx < cands.size()) picked.push_back(&cands[idx]);
        }
        const Candidate* primary = picked.empty() ? nullptr : picked[0];

        if (sched.should_submit) {
            uint32_t submit_dur = sched.desired_rem_ms + 500u;
            if (primary && primary->prio == 0 && submit_dur < 2800u) submit_dur = 2800u;
            if (use_standalone_bar && !picked.empty()) {
                if (own_id) {
                    bridge.withdraw(own_id);
                    own_id = 0;
                }
                std::vector<PoliceCardBridge::BilBottomLine> bil_items;
                bil_items.reserve(picked.size());
                for (const auto* pc : picked) {
                    bil_items.push_back({pc->tag, pc->tag_hex, pc->text, pc->en, {}});
                }
                card.set_dialogue_bar(bil_items, submit_dur, now);
                own_bar.own_prio = primary->prio;
                own_bar.own_keys = sched.picked_keys;
                own_bar.own_display_sig = sched.desired_sig;
                own_bar.own_shown_ms = now;
                own_bar.own_expire_ms = now + submit_dur;
                if (primary->prio == 2) {
                    own_npc_slot = primary->slot;
                    own_npc_lock_until = now + std::max<uint64_t>(submit_dur, 4000ULL);
                }
                ++total_shown_sub;
                logf("SHOW_BAR n=%zu p=%d bus=%s g=%.3f %s @%ums rem=%ums -> %s | %s",
                     bil_items.size(), primary->prio, primary->bus, primary->gain, primary->asset.c_str(),
                     primary->pos_ms, primary->rem_ms, primary->text.c_str(), primary->en.c_str());
            } else {
                if (own_id) bridge.withdraw(own_id);
                uint32_t rid = bridge.submit(sched.desired_native, submit_dur);
                if (rid) {
                    own_id = rid;
                    own_bar.own_prio = primary ? primary->prio : 9;
                    own_bar.own_keys = sched.picked_keys;
                    own_bar.own_display_sig = sched.desired_sig;
                    own_bar.own_shown_ms = now;
                    own_bar.own_expire_ms = now + submit_dur;
                    if (primary && primary->prio == 2) {
                        own_npc_slot = primary->slot;
                        own_npc_lock_until = now + std::max<uint64_t>(submit_dur, 4000ULL);
                    }
                    ++total_shown_sub;
                    if (primary) {
                        logf("SHOW id=%u p=%d bus=%s g=%.3f %s @%ums rem=%ums -> %s",
                             rid, primary->prio, primary->bus, primary->gain, primary->asset.c_str(),
                             primary->pos_ms, primary->rem_ms, sched.desired_native.c_str());
                    }
                }
            }
        } else if (block_dialogue_for_story) {
            clear_bottom_state(now, false, true, true);
        } else if (use_standalone_bar && (!card.is_dialogue_bar_visible() || now >= own_bar.own_expire_ms)) {
            clear_bottom_state(now, false, false, false);
        }

        // Sync Left Tactical Police Radio Card + Lyrics + Dual-NPC Overhead Slots 10 & 11 + Bilingual Slot 12
        card.sync(now, hide_card);

        // Hand off live 60Hz dual-speaker tracking to the dedicated HeadTrackerThread!
        if (!hide_card && ((head_decs[0] && head_fhs[0].valid && head_gens[0] != 0) ||
                           (head_decs[1] && head_fhs[1].valid && head_gens[1] != 0))) {
            head_tracker.set_targets(head_fhs, head_decs, head_gens,
                                     static_cast<float>(cfg.npc_head_distance_m),
                                     npc_in.obstacles);
        } else {
            head_tracker.clear_targets();
        }

        if (now - last_stat_ms >= 30000) {
            last_stat_ms = now;
            uint64_t hf = 0, havg = 0, hmax = 0;
            head_tracker.take_stats(hf, havg, hmax);
            logf("Heartbeat v0.14.0 [%s]: PID=%d card=%d pad=%d banks=%zu sub=%llu head=%llu trk=%llu(avg=%lluus max=%lluus) card_ev=%llu lyr=%llu drop_rad=%llu drop_mix=%llu",
                 g_gp->version_name,
                 static_cast<int>(pid), card.installed ? 1 : 0, pad.installed ? 1 : 0, bank_cache.size(),
                 static_cast<unsigned long long>(total_shown_sub),
                 static_cast<unsigned long long>(total_shown_head),
                 static_cast<unsigned long long>(hf),
                 static_cast<unsigned long long>(havg),
                 static_cast<unsigned long long>(hmax),
                 static_cast<unsigned long long>(total_shown_card),
                 static_cast<unsigned long long>(total_shown_lyrics),
                 static_cast<unsigned long long>(total_dropped_radio),
                 static_cast<unsigned long long>(total_dropped_mix));
        }

        usleep(25000);
    }

    head_tracker.stop();
    if (own_id) bridge.withdraw(own_id);
    if (menu.is_open()) {
        menu.force_close(mono_ms());
        card.exit_menu_mode(mono_ms());
    }
    pad.uninstall();
    card.uninstall();
    bridge.uninstall();
    pthread_mutex_lock(&g_cfg_mtx);
    g_rt_status.build = "waiting";
    g_rt_status.card_installed = false;
    g_rt_status.card_warning.clear();
    pthread_mutex_unlock(&g_cfg_mtx);
}

} // namespace

int main() {
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    // Safe optional self-escalation for loaders that do not launch payloads as root/debugger.
    // No-op when elfldr/pldmgr already elevated the process (getuid() == 0).
    pid_t my_pid = getpid();
    if (getuid() != 0 && KERNEL_ADDRESS_ALLPROC != 0) {
        kernel_set_ucred_uid(my_pid, 0);
        kernel_set_ucred_ruid(my_pid, 0);
        kernel_set_ucred_svuid(my_pid, 0);
        intptr_t rv = kernel_get_root_vnode();
        if (rv != 0) {
            kernel_set_proc_rootdir(my_pid, rv);
            kernel_set_proc_jaildir(my_pid, rv);
        }
        kernel_set_ucred_authid(my_pid, 0x4801000000000013ULL);
        const uint8_t full_caps[16] = {
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
        };
        kernel_set_ucred_caps(my_pid, full_caps);
        uint8_t attrs[32]{};
        if (kernel_get_ucred_attrs(my_pid, attrs) == 0) {
            attrs[0] = 0x80;
            kernel_set_ucred_attrs(my_pid, attrs);
        }
    }

    mkdir("/data/vicehud", 0777);

    // Singleton guard: gracefully stop any previous ViceHUD-Native instance before taking over
    {
        FILE* pf = fopen(kPidPath, "rb");
        if (pf) {
            long prev = 0;
            if (fscanf(pf, "%ld", &prev) == 1 && prev > 0 && static_cast<pid_t>(prev) != my_pid) {
                pid_t old_pid = static_cast<pid_t>(prev);
                if (kill(old_pid, 0) == 0) {
                    kill(old_pid, SIGTERM);
                    for (int i = 0; i < 30; ++i) {
                        if (kill(old_pid, 0) != 0) break;
                        usleep(50000);
                    }
                }
            }
            fclose(pf);
        }
        pf = fopen(kPidPath, "wb");
        if (pf) {
            fprintf(pf, "%d\n", static_cast<int>(my_pid));
            fclose(pf);
        }
    }

    g_log = fopen(kLogPath, "wb");
    logf("ViceHUD Native PS5 v0.14.0 starting (pid=%d, ASLR/PIE + FW 14.42 + multi-lang + VHMBOX08 16-rect 4K menu + NPC speaker colors + locale-aware kana filter)", static_cast<int>(my_pid));

    ViceConfig cfg;
    if (cfg.load(kConfigPath)) {
        logf("Loaded config %s (police=%s pscale=%.2f lyrics=%d lscale=%.2f dlg=%s/%s/%s/%s ui_lang=%s npc_g=%.3f npc_place=%s head_d=%dm reduced_motion=%d)",
             kConfigPath, cfg.police_tactical ? "tactical" : "basic", cfg.police_font_scale,
             cfg.lyrics_enabled ? 1 : 0, cfg.lyrics_font_scale,
             cfg.dialogue_renderer.c_str(), cfg.dialogue_lang_mode.c_str(),
             cfg.dialogue_pos_preset.c_str(), cfg.dialogue_story_policy.c_str(),
             cfg.ui_lang.c_str(), cfg.npc_min_gain,
             cfg.npc_placement == 1 ? "hybrid" : "bar", cfg.npc_head_distance_m, cfg.reduced_motion ? 1 : 0);
    } else {
        cfg.save(kConfigPath);
        logf("Created default config %s (police=tactical, lyrics=bilingual+scroll)", kConfigPath);
    }
    pthread_mutex_lock(&g_cfg_mtx);
    g_shared_cfg = cfg;
    pthread_mutex_unlock(&g_cfg_mtx);

    vicehud_web::WebSettingsServer web_srv;
    if (web_srv.start(&g_shared_cfg, &g_rt_status, &g_cfg_mtx, &g_cfg_gen, &g_stop, kConfigPath)) {
        logf("Web Settings UI listening on http://<PS5-IP>:%u/ (optional LAN hot-reload)",
             static_cast<unsigned>(vicehud_web::kWebPort));
    } else {
        logf("Web Settings UI unavailable (offline/port busy); continuing in pure offline mode");
    }

    if (access(kStopPath, F_OK) == 0) {
        unlink(kStopPath);
    }

    BankTable bank_tbl;
    if (!bank_tbl.load(kVhbPath)) {
        logf("FATAL: cannot load bank table %s", kVhbPath);
        if (g_log) fclose(g_log);
        return 1;
    }
    logf("Loaded %s: %zu banks, %zu stream entries", kVhbPath, bank_tbl.banks.size(), bank_tbl.streams.size());

    std::unique_ptr<Index> index;
    try {
        index = std::make_unique<Index>(kVhiPath);
    } catch (const std::exception& e) {
        logf("FATAL: cannot open %s: %s", kVhiPath, e.what());
        if (g_log) fclose(g_log);
        return 1;
    }
    g_vhi_tag = index->tag();
    refresh_active_lang(cfg);
    logf("Loaded %s successfully (tag=%s, hud_lang=%s, lang_ini=%d)",
         kVhiPath, g_vhi_tag.c_str(), g_lang.active_code.c_str(), g_lang.custom_loaded ? 1 : 0);
    TrackCache track_cache(*index);

    while (!g_stop) {
        if (access(kStopPath, F_OK) == 0) {
            logf("Stop sentinel %s detected; exiting", kStopPath);
            break;
        }
        char tid[16]{};
        pid_t pid = find_gta6_pid(tid);
        if (pid > 0) {
            logf("Found GTA VI (%s) PID=%d", tid[0] ? tid : "PPSA*", static_cast<int>(pid));
            run_session(pid, bank_tbl, track_cache, cfg);
            if (!g_stop) sleep(3);
        } else {
            sleep(2);
        }
    }

    web_srv.stop();
    logf("ViceHUD Native PS5 v0.14.0 stopped cleanly");
    if (g_log) fclose(g_log);
    {
        FILE* pf = fopen(kPidPath, "rb");
        if (pf) {
            long cur = 0;
            bool is_mine = (fscanf(pf, "%ld", &cur) == 1 && static_cast<pid_t>(cur) == my_pid);
            fclose(pf);
            if (is_mine) unlink(kPidPath);
        }
    }
    return 0;
}
