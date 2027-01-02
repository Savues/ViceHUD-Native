#pragma once
// ViceHUD Native v0.13.0 — Pure Hot-Upgrade & Unclean Recovery Planners for PadBridge / PoliceCardBridge.
// Guarantees safe migration across VHMBOX06 (+0x2000 pad mailbox) -> VHMBOX07 (+0x3800 pad mailbox),
// and refuses destructive writes whenever hook state cannot be safely confirmed (instructing game restart).

#include <cstdint>
#include "gfx_protocol.h"

namespace vicehud_recovery {

inline constexpr uint64_t kMinValidCodeAddr = 0x400000ULL;
inline constexpr uint64_t kOldCardMagic01   = 0x5648434152443031ULL;
inline constexpr uint64_t kOldCardMagic02   = 0x5648434152443032ULL;
inline constexpr uint64_t kOldCardMagic03   = 0x5648434152443033ULL;

inline bool is_valid_code_ptr(uint64_t addr) noexcept {
    return addr >= kMinValidCodeAddr;
}

inline bool is_our_mbox_magic(uint64_t magic) noexcept {
    return magic == VH_MBOX_MAGIC || magic == VH_MBOX_MAGIC_V7 || magic == VH_MBOX_MAGIC_V6;
}

inline bool is_legacy_v053_magic(uint64_t magic) noexcept {
    return magic == kOldCardMagic01 || magic == kOldCardMagic02 || magic == kOldCardMagic03;
}

enum class PadInstallAction : uint8_t {
    FreshInstall = 0,       // Original call bytes at pad_call_site
    ChainUpstream,          // Another mod's 0xE8 call at pad_call_site
    HotRestartV7,           // Our call bytes + valid VHPAD100 at +0x3800
    MigrateFromLegacyV6,    // Our call bytes + valid VHPAD100 at legacy +0x2000 -> MUST unhook before VHMBOX07 write
    SkipUnknownBytes,       // Non-call bytes at pad_call_site; safe to leave untouched (not using +0x2000)
    RefuseUnconfirmedHook,  // Our call bytes at pad_call_site, but neither +0x3800 nor +0x2000 has valid magic/orig_fn!
};

struct PadRecoveryInput {
    bool matches_orig_call = false;
    bool matches_our_call = false;
    bool is_e8_call = false;
    uint64_t new_mbox_magic = 0;    // at card_mbox_addr + 0x3800
    uint64_t new_mbox_orig_fn = 0;
    uint64_t legacy_mbox_magic = 0; // at card_mbox_addr + 0x2000
    uint64_t legacy_mbox_orig_fn = 0;
};

struct PadRecoveryDecision {
    PadInstallAction action = PadInstallAction::SkipUnknownBytes;
    uint64_t recovered_orig_fn = 0;
    bool blocks_card_install = false; // true if live hook at pad_call_site might still read +0x2000!
};

inline PadRecoveryDecision plan_pad_recovery(const PadRecoveryInput& in, uint64_t default_pad_plt) noexcept {
    PadRecoveryDecision d{};
    if (in.matches_orig_call) {
        d.action = PadInstallAction::FreshInstall;
        d.recovered_orig_fn = default_pad_plt;
        return d;
    }
    if (in.matches_our_call) {
        if (in.new_mbox_magic == VH_PAD_MAGIC && is_valid_code_ptr(in.new_mbox_orig_fn)) {
            d.action = PadInstallAction::HotRestartV7;
            d.recovered_orig_fn = in.new_mbox_orig_fn;
            return d;
        }
        if (in.legacy_mbox_magic == VH_PAD_MAGIC && is_valid_code_ptr(in.legacy_mbox_orig_fn)) {
            d.action = PadInstallAction::MigrateFromLegacyV6;
            d.recovered_orig_fn = in.legacy_mbox_orig_fn;
            return d;
        }
        // Our stub is hooked, yet neither mailbox can confirm orig_fn -> DO NOT overwrite +0x2000!
        d.action = PadInstallAction::RefuseUnconfirmedHook;
        d.blocks_card_install = true;
        return d;
    }
    if (in.is_e8_call) {
        d.action = PadInstallAction::ChainUpstream;
        return d;
    }
    d.action = PadInstallAction::SkipUnknownBytes;
    return d;
}

enum class CardInstallAction : uint8_t {
    FreshInstall = 0,         // Cave original (or previous our bytes after clean uninstall) and acq_slot != cave_card
    HotUpgradeV7,             // acq_slot == cave_card + current VHMBOX08 magic + valid orig_acq (alias kept for compatibility)
    HotUpgradeLegacyV7,       // acq_slot == cave_card + VHMBOX07 (v0.13.0) magic + valid orig_acq
    HotUpgradeLegacyV6,       // acq_slot == cave_card + VHMBOX06 (v0.12.x) magic + valid orig_acq (shared header offsets)
    HotUpgradeLegacyV053,     // acq_slot == cave_card + v0.5.3 magic + valid old_orig_acq
    RefusePadOverlapRisk,     // Legacy pad hook could not be safely migrated off +0x2000
    RefuseCaveOccupied,       // Another mod occupies cave_card
    RefuseUnconfirmedHook,    // acq_slot == cave_card or corrupted magic, cannot confirm orig_acq safely
};

struct CardRecoveryInput {
    bool pad_blocks_card_install = false;
    bool cave_is_orig = false;
    bool cave_matches_stub = false;
    bool acq_points_to_cave = false;
    uint64_t cave_card_addr = 0;
    uint64_t cur_acq = 0;
    uint64_t mbox_magic = 0;
    uint64_t mbox_orig_acq = 0;
    uint64_t old_state_magic = 0;
    uint64_t old_mbox_orig_acq = 0;
};

struct CardRecoveryDecision {
    CardInstallAction action = CardInstallAction::RefuseUnconfirmedHook;
    uint64_t orig_acq = 0;
    bool allow_install = false;
    bool need_restart_warning = false;
};

inline CardRecoveryDecision plan_card_recovery(const CardRecoveryInput& in) noexcept {
    CardRecoveryDecision d{};
    if (in.pad_blocks_card_install) {
        d.action = CardInstallAction::RefusePadOverlapRisk;
        d.need_restart_warning = true;
        return d;
    }

    const bool cave_ours = in.cave_matches_stub || is_our_mbox_magic(in.mbox_magic) || is_legacy_v053_magic(in.old_state_magic);
    if (!in.cave_is_orig && !cave_ours) {
        d.action = CardInstallAction::RefuseCaveOccupied;
        d.need_restart_warning = true;
        return d;
    }

    if (!is_valid_code_ptr(in.cur_acq)) {
        d.action = CardInstallAction::RefuseUnconfirmedHook;
        d.need_restart_warning = true;
        return d;
    }

    if (!in.acq_points_to_cave) {
        d.action = CardInstallAction::FreshInstall;
        d.orig_acq = in.cur_acq;
        d.allow_install = true;
        return d;
    }

    // acq_slot already points to our cave_card -> hot-upgrade / unclean recovery
    if (in.mbox_magic == VH_MBOX_MAGIC &&
        is_valid_code_ptr(in.mbox_orig_acq) &&
        in.mbox_orig_acq != in.cave_card_addr) {
        d.action = CardInstallAction::HotUpgradeV7;
        d.orig_acq = in.mbox_orig_acq;
        d.allow_install = true;
        return d;
    }
    if (in.mbox_magic == VH_MBOX_MAGIC_V7 &&
        is_valid_code_ptr(in.mbox_orig_acq) &&
        in.mbox_orig_acq != in.cave_card_addr) {
        d.action = CardInstallAction::HotUpgradeLegacyV7;
        d.orig_acq = in.mbox_orig_acq;
        d.allow_install = true;
        return d;
    }
    if (in.mbox_magic == VH_MBOX_MAGIC_V6 &&
        is_valid_code_ptr(in.mbox_orig_acq) &&
        in.mbox_orig_acq != in.cave_card_addr) {
        d.action = CardInstallAction::HotUpgradeLegacyV6;
        d.orig_acq = in.mbox_orig_acq;
        d.allow_install = true;
        return d;
    }
    if (is_legacy_v053_magic(in.old_state_magic) &&
        is_valid_code_ptr(in.old_mbox_orig_acq) &&
        in.old_mbox_orig_acq != in.cave_card_addr) {
        d.action = CardInstallAction::HotUpgradeLegacyV053;
        d.orig_acq = in.old_mbox_orig_acq;
        d.allow_install = true;
        return d;
    }

    d.action = CardInstallAction::RefuseUnconfirmedHook;
    d.need_restart_warning = true;
    return d;
}

// Bounded applied_rev handshake waiting for legacy VHMBOX06/07/08 stub to complete hide_all()
// before unhooking orig_acq (R1 P2-05). Exits immediately once applied_rev == target_rev while
// remaining bounded during pause/loading screens.
struct LegacyHideWaitResult {
    bool confirmed = false;
    uint32_t last_applied_rev = 0;
    int polls = 0;
};

template <typename ReadAppliedFn, typename SleepFn>
inline LegacyHideWaitResult wait_legacy_hide_confirmed(uint32_t target_rev,
                                                       int max_polls,
                                                       ReadAppliedFn&& read_applied_rev,
                                                       SleepFn&& sleep_step) {
    LegacyHideWaitResult res{};
    for (int i = 0; i < max_polls; ++i) {
        ++res.polls;
        uint32_t app = 0;
        if (read_applied_rev(app)) {
            res.last_applied_rev = app;
            if (app == target_rev) {
                res.confirmed = true;
                return res;
            }
        }
        sleep_step();
    }
    return res;
}

} // namespace vicehud_recovery
