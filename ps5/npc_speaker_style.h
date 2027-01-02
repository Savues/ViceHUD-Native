#pragma once
// ViceHUD Native v0.14.0 — Pure Platform-Independent NPC Multi-Speaker Color Differentiation.
// Uses binary-verified GTA VI native HUD color hashes (present in both 01.002.001 & 01.003.001 eboot.bin)
// paired with high-contrast 4K Scaleform hex colors that stay strictly distinct from Police Blue and Radio Yellow.

#include <cstddef>
#include <cstdint>
#include <vector>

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

    // Lookup existing non-expired binding without mutating or evicting active visible speakers.
    int peek_slot(uint64_t speaker_key, uint64_t now_ms) const noexcept {
        if (speaker_key == 0ULL) return -1;
        for (int i = 0; i < 2; ++i) {
            if (slots_[i].valid && slots_[i].key == speaker_key) {
                if (now_ms >= slots_[i].last_seen_ms && (now_ms - slots_[i].last_seen_ms) > kStickinessMs) {
                    return -1;
                }
                return i;
            }
        }
        return -1;
    }

    // Pairwise color assignment for two simultaneously visible speakers (R1 P1-02).
    // Preserves any existing sticky binding(s) and strictly guarantees out0 != out1 whenever
    // multi_color_enabled && key0 != 0 && key1 != 0 && key0 != key1.
    void assign_pair(uint64_t key0,
                     uint64_t key1,
                     uint64_t now_ms,
                     bool multi_color_enabled,
                     int& out0,
                     int& out1) noexcept {
        if (!multi_color_enabled) {
            out0 = 0;
            out1 = 0;
            return;
        }
        if (key0 == 0ULL && key1 == 0ULL) {
            out0 = 0;
            out1 = 0;
            return;
        }
        if (key1 == 0ULL) {
            out0 = assign(key0, now_ms, true, 0ULL);
            out1 = 0;
            return;
        }
        if (key0 == 0ULL) {
            out0 = 0;
            out1 = assign(key1, now_ms, true, 0ULL);
            return;
        }
        if (key0 == key1) {
            const int s = assign(key0, now_ms, true, 0ULL);
            out0 = s;
            out1 = s;
            return;
        }

        // Expire stale entries except for the two active visible speakers
        for (int i = 0; i < 2; ++i) {
            if (slots_[i].valid &&
                slots_[i].key != key0 &&
                slots_[i].key != key1 &&
                now_ms >= slots_[i].last_seen_ms &&
                (now_ms - slots_[i].last_seen_ms) > kStickinessMs) {
                slots_[i].valid = false;
                slots_[i].key = 0;
            }
        }

        int idx0 = -1, idx1 = -1;
        for (int i = 0; i < 2; ++i) {
            if (!slots_[i].valid) continue;
            if (slots_[i].key == key0) idx0 = i;
            if (slots_[i].key == key1) idx1 = i;
        }

        if (idx0 >= 0 && idx1 >= 0 && idx0 != idx1) {
            slots_[idx0].last_seen_ms = now_ms;
            slots_[idx1].last_seen_ms = now_ms;
            out0 = idx0;
            out1 = idx1;
            return;
        }
        if (idx0 >= 0) {
            const int other = 1 - idx0;
            slots_[idx0].last_seen_ms = now_ms;
            slots_[other] = {true, key1, now_ms};
            out0 = idx0;
            out1 = other;
            return;
        }
        if (idx1 >= 0) {
            const int other = 1 - idx1;
            slots_[idx1].last_seen_ms = now_ms;
            slots_[other] = {true, key0, now_ms};
            out0 = other;
            out1 = idx1;
            return;
        }
        slots_[0] = {true, key0, now_ms};
        slots_[1] = {true, key1, now_ms};
        out0 = 0;
        out1 = 1;
    }
};

// Post-routing frame color assignment for 1..N audible NPCs (R1 P1-02).
// Runs AFTER PlacementEngine decides Head / Bar / Hidden routes so:
//   1. Hidden / culled candidates NEVER touch the assigner or steal colors from visible speakers.
//   2. Final two visible Head speakers ALWAYS receive strictly distinct colors ({0,1} or {1,0})
//      while preserving existing sticky bindings across frames.
//   3. With 1 Head + Bar speakers, Head + top distinct Bar speaker receive distinct colors.
//   4. With 0 Heads (Bar mode / fallback), top 2 distinct Bar speakers receive distinct colors.
//   5. Any 3rd+ lower-priority Bar candidate reuses its existing slot or falls back without evicting
//      the protected visible pair!
enum class NpcRoutedKind : uint8_t {
    Hidden = 0,
    Bar = 1,
    Head = 2,
};

struct NpcRoutedSpeaker {
    uint64_t speaker_key = 0;
    NpcRoutedKind kind = NpcRoutedKind::Hidden;
    int head_slot = -1; // 0 or 1 when kind == Head
};

inline std::vector<int> assign_routed_npc_colors(NpcSpeakerColorAssigner& assigner,
                                                 const std::vector<NpcRoutedSpeaker>& routed,
                                                 uint64_t now_ms,
                                                 bool multi_color_enabled) {
    std::vector<int> colors(routed.size(), 0);
    if (!multi_color_enabled || routed.empty()) return colors;

    int head_idx[2] = {-1, -1};
    std::vector<size_t> bar_idxs;
    bar_idxs.reserve(routed.size());
    for (size_t i = 0; i < routed.size(); ++i) {
        if (routed[i].kind == NpcRoutedKind::Head &&
            routed[i].head_slot >= 0 && routed[i].head_slot < 2) {
            head_idx[routed[i].head_slot] = static_cast<int>(i);
        } else if (routed[i].kind == NpcRoutedKind::Bar) {
            bar_idxs.push_back(i);
        }
    }

    uint64_t protected_k0 = 0ULL;
    uint64_t protected_k1 = 0ULL;

    if (head_idx[0] >= 0 && head_idx[1] >= 0) {
        const size_t i0 = static_cast<size_t>(head_idx[0]);
        const size_t i1 = static_cast<size_t>(head_idx[1]);
        int c0 = 0, c1 = 0;
        assigner.assign_pair(routed[i0].speaker_key, routed[i1].speaker_key, now_ms, true, c0, c1);
        colors[i0] = c0;
        colors[i1] = c1;
        protected_k0 = routed[i0].speaker_key;
        protected_k1 = routed[i1].speaker_key;
    } else if (head_idx[0] >= 0 || head_idx[1] >= 0) {
        const size_t ih = static_cast<size_t>(head_idx[0] >= 0 ? head_idx[0] : head_idx[1]);
        const uint64_t kh = routed[ih].speaker_key;
        // Find first Bar speaker with a distinct key so 1 Head + 1 Bar also get distinct colors
        size_t first_bar = routed.size();
        for (size_t bi : bar_idxs) {
            if (routed[bi].speaker_key != 0ULL && routed[bi].speaker_key != kh) {
                first_bar = bi;
                break;
            }
        }
        if (first_bar < routed.size()) {
            int ch = 0, cb = 0;
            assigner.assign_pair(kh, routed[first_bar].speaker_key, now_ms, true, ch, cb);
            colors[ih] = ch;
            colors[first_bar] = cb;
            protected_k0 = kh;
            protected_k1 = routed[first_bar].speaker_key;
        } else {
            colors[ih] = assigner.assign(kh, now_ms, true, 0ULL);
            protected_k0 = kh;
        }
    } else if (!bar_idxs.empty()) {
        // Pure Bar mode (or all fell back to Bar): guarantee top-2 distinct Bar speakers get distinct colors
        const size_t b0 = bar_idxs[0];
        const uint64_t k0 = routed[b0].speaker_key;
        size_t b1 = routed.size();
        for (size_t j = 1; j < bar_idxs.size(); ++j) {
            if (routed[bar_idxs[j]].speaker_key != 0ULL && routed[bar_idxs[j]].speaker_key != k0) {
                b1 = bar_idxs[j];
                break;
            }
        }
        if (b1 < routed.size()) {
            int c0 = 0, c1 = 0;
            assigner.assign_pair(k0, routed[b1].speaker_key, now_ms, true, c0, c1);
            colors[b0] = c0;
            colors[b1] = c1;
            protected_k0 = k0;
            protected_k1 = routed[b1].speaker_key;
        } else {
            colors[b0] = assigner.assign(k0, now_ms, true, 0ULL);
            protected_k0 = k0;
        }
    }

    // Assign remaining visible Bar speakers WITHOUT evicting the protected visible pair
    for (size_t bi : bar_idxs) {
        const uint64_t kb = routed[bi].speaker_key;
        if (kb == 0ULL) continue;
        if (kb == protected_k0 || kb == protected_k1) {
            const int ps = assigner.peek_slot(kb, now_ms);
            colors[bi] = (ps >= 0) ? ps : 0;
            continue;
        }
        if (protected_k0 != 0ULL && protected_k1 != 0ULL) {
            // Both color slots are actively held by the primary visible pair -> read-only fallback (never evict!)
            const int ps = assigner.peek_slot(kb, now_ms);
            colors[bi] = (ps >= 0) ? ps : 0;
        } else {
            colors[bi] = assigner.assign(kb, now_ms, true, protected_k0);
        }
    }
    return colors;
}

} // namespace vicehud_npc_style
