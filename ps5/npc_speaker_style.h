#pragma once
// ViceHUD Native v0.14.0 — Pure Platform-Independent NPC Multi-Speaker Color Differentiation.
// Uses binary-verified GTA VI native HUD color hashes (present in both 01.002.001 & 01.003.001 eboot.bin)
// paired with high-contrast 4K Scaleform hex colors that stay strictly distinct from Police Blue and Radio Yellow.

#include <cstdint>

namespace vicehud_npc_style {

struct NpcSpeakerPalette {
    const char* native_hc_hash; // Verified 8-digit GTA VI COLOR_* JOAAT hash for ~HC_0x...~
    const char* hex_color;      // 4K Scaleform HTML hex color for standalone bar / head accent
};

// Slot 0: COLOR_GREEN (0x30a77f66) — primary / solo NPC speaker (preserves familiar default look)
// Slot 1: COLOR_PINK  (0x561646e4) — second concurrent/alternating NPC speaker (binary-verified in 002 & 003 eboot)
inline constexpr NpcSpeakerPalette kNpcSpeakerPalettes[2] = {
    {"30a77f66", "#86EFAC"}, // Slot 0: Mint Green (COLOR_GREEN)
    {"561646e4", "#F9A8D4"}, // Slot 1: Soft Rose Pink (COLOR_PINK)
};

inline const NpcSpeakerPalette& palette_for_slot(int color_slot) noexcept {
    return kNpcSpeakerPalettes[(color_slot == 1) ? 1 : 0];
}

// Builds a stable speaker identity key for NPC color stickiness:
//   1. Verified CPed address (when spatial tracker bound an actor)
//   2. Audio bank ID (1-to-1 with 622 GTA VI NPC voice actors; stays stable across consecutive clips!)
//   3. WavePool slot index (fallback if bank unknown or disambiguating two concurrent same-bank speakers)
inline uint64_t make_npc_speaker_key(uint64_t ped_addr,
                                     uint16_t bank,
                                     uint16_t wave_slot,
                                     bool disambiguate_same_bank_slot = false) noexcept {
    if (ped_addr != 0ULL) {
        return (1ULL << 62) | (ped_addr & ((1ULL << 62) - 1ULL));
    }
    if (bank != 0xffffu) {
        if (disambiguate_same_bank_slot) {
            return (2ULL << 62) | (static_cast<uint64_t>(bank) << 16) | static_cast<uint64_t>(wave_slot);
        }
        return (2ULL << 62) | (static_cast<uint64_t>(bank) << 16);
    }
    return (3ULL << 62) | static_cast<uint64_t>(wave_slot);
}

// Short-term sticky 2-slot color assigner with LRU eviction and active-speaker protection.
// Guarantees:
// - Solo speakers always get Slot 0 (Mint Green).
// - Two alternating or concurrent speakers keep stable colors (Slot 0 / Slot 1) across pauses up to 8 seconds.
// - A 3rd speaker evicts the least-recently-seen slot while never stealing the color of a currently active speaker.
// - When disabled, every speaker deterministically returns Slot 0.
class NpcSpeakerColorAssigner {
    struct Entry {
        bool valid = false;
        uint64_t key = 0;
        uint64_t last_seen_ms = 0;
    };
    Entry slots_[2]{};

public:
    static constexpr uint64_t kStickinessMs = 8000ULL;

    void reset() noexcept {
        slots_[0] = {};
        slots_[1] = {};
    }

    int assign(uint64_t speaker_key,
               uint64_t now_ms,
               bool multi_color_enabled,
               uint64_t protected_other_key = 0ULL) noexcept {
        if (!multi_color_enabled || speaker_key == 0ULL) {
            return 0;
        }

        // 1. Expire stale entries (never expire the currently protected concurrent speaker)
        for (int i = 0; i < 2; ++i) {
            if (slots_[i].valid &&
                slots_[i].key != protected_other_key &&
                now_ms >= slots_[i].last_seen_ms &&
                (now_ms - slots_[i].last_seen_ms) > kStickinessMs) {
                slots_[i].valid = false;
                slots_[i].key = 0;
            }
        }

        // 2. Existing binding -> keep exact same color slot!
        for (int i = 0; i < 2; ++i) {
            if (slots_[i].valid && slots_[i].key == speaker_key) {
                slots_[i].last_seen_ms = now_ms;
                return i;
            }
        }

        // 3. Prefer Slot 0 if free (so every fresh solo conversation starts in familiar Mint Green)
        for (int i = 0; i < 2; ++i) {
            if (!slots_[i].valid) {
                slots_[i] = {true, speaker_key, now_ms};
                return i;
            }
        }

        // 4. Both slots occupied -> evict the slot NOT held by protected_other_key (or oldest LRU)
        int victim = 0;
        if (protected_other_key != 0ULL) {
            if (slots_[0].key == protected_other_key && slots_[1].key != protected_other_key) {
                victim = 1;
            } else if (slots_[1].key == protected_other_key && slots_[0].key != protected_other_key) {
                victim = 0;
            } else {
                victim = (slots_[0].last_seen_ms <= slots_[1].last_seen_ms) ? 0 : 1;
            }
        } else {
            victim = (slots_[0].last_seen_ms <= slots_[1].last_seen_ms) ? 0 : 1;
        }
        slots_[victim] = {true, speaker_key, now_ms};
        return victim;
    }
};

} // namespace vicehud_npc_style
