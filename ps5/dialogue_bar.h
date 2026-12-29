#pragma once
// ViceHUD Native v0.13.0 — Platform-Independent Standalone Dialogue Bar Engine & Menu Card Layout.
// Shared identically by ps5/main.cpp (live + menu preview) and desktop CTest.
// Handles top/bottom/custom anchor stacking, single gap scaling, measure-before-reveal,
// finite 250ms fallback, stale measurement rejection, and collision-free 10-row menu layout.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

#include "dialogue_policy.h"
#include "gfx_html.h"
#include "gfx_protocol.h"
#include "lyric_layout.h"

namespace vicehud_bar {

inline constexpr float kBottomBarX       = 600.0f;
inline constexpr float kBottomBarW       = 2640.0f; // 600..3240 centered on 3840
inline constexpr float kTopBarX          = 840.0f;
inline constexpr float kTopBarW          = 2160.0f; // 840..3000 clear of top-left alerts & top-right HUD
inline constexpr float kSafeTopY         = 80.0f;
inline constexpr float kSafeBottomY      = 2145.0f;
inline constexpr uint64_t kMeasureWaitMs = 250ULL;
inline constexpr float kEntranceSlidePx  = 10.0f;
inline constexpr uint32_t kEntranceDurMs = 110u;
inline constexpr uint32_t kFadeOutDurMs  = 140u;

inline float bar_x_for_anchor(vicehud_dialogue::DialogueAnchor anchor) noexcept {
    return (anchor == vicehud_dialogue::DialogueAnchor::Top) ? kTopBarX : kBottomBarX;
}

inline float bar_w_for_anchor(vicehud_dialogue::DialogueAnchor anchor) noexcept {
    return (anchor == vicehud_dialogue::DialogueAnchor::Top) ? kTopBarW : kBottomBarW;
}

inline float scaled_line_gap(float line_gap, float font_scale) noexcept {
    const float g = std::isfinite(line_gap)
        ? std::clamp(line_gap, vicehud_dialogue::kLineGapMin, vicehud_dialogue::kLineGapMax)
        : vicehud_dialogue::kLineGapDefault;
    const float s = std::isfinite(font_scale)
        ? std::clamp(font_scale, 0.70f, 1.60f)
        : 1.00f;
    return g * s;
}

// Word-wrap aware height estimate for a standalone dialogue bar line (single-language or bilingual).
inline float estimate_dialogue_line_height(const std::string& tag,
                                           const std::string& primary,
                                           const std::string& secondary,
                                           int main_sz,
                                           int en_sz,
                                           float box_w) {
    std::string main_line = tag.empty() ? primary : (tag + ": " + primary);
    const int mlines = vicehud_lyric::estimate_wrapped_lines(main_line, main_sz, false, box_w);
    float h = static_cast<float>(mlines) * (static_cast<float>(main_sz) * 1.28f);
    if (!secondary.empty() && secondary != primary && vicehud_html::is_scaleform_safe_text(secondary)) {
        const int elines = vicehud_lyric::estimate_wrapped_lines(secondary, en_sz, false, box_w);
        h += static_cast<float>(elines) * (static_cast<float>(en_sz) * 1.24f) + 6.0f;
    }
    return std::max(h, 40.0f);
}

// Chronological [0..count-1] -> slot[0..1] index mapping so reading order is always top-to-bottom.
// Bottom anchor: slot 0 = bottom-most (newest), slot 1 = stacked upward above slot 0 (older).
// Top anchor:    slot 0 = top-most (older), slot 1 = stacked downward below slot 0 (newest).
inline std::array<int, 2> map_items_to_slots(vicehud_dialogue::DialogueAnchor anchor, size_t item_count) noexcept {
    if (item_count == 0u) return {-1, -1};
    if (item_count == 1u) return {0, -1};
    if (anchor == vicehud_dialogue::DialogueAnchor::Top) {
        return {0, 1};
    }
    return {1, 0};
}

struct DialogueBarLayout {
    float x = kBottomBarX;
    float w = kBottomBarW;
    float gap = 12.0f;
    float y[2] = {0.0f, 0.0f};
    float entrance_dy = kEntranceSlidePx; // +10 bottom-anchor (slide up), -10 top-anchor (slide down)
};

inline DialogueBarLayout solve_dialogue_bar_layout(vicehud_dialogue::DialogueAnchor anchor,
                                                   float anchor_y,
                                                   float font_scale,
                                                   float line_gap,
                                                   const bool visible[2],
                                                   const float heights[2]) noexcept {
    DialogueBarLayout out{};
    out.x = bar_x_for_anchor(anchor);
    out.w = bar_w_for_anchor(anchor);
    out.gap = scaled_line_gap(line_gap, font_scale);
    out.entrance_dy = (anchor == vicehud_dialogue::DialogueAnchor::Top) ? -kEntranceSlidePx : kEntranceSlidePx;

    const float ay = std::isfinite(anchor_y)
        ? std::clamp(anchor_y, vicehud_dialogue::kCustomMinY, vicehud_dialogue::kCustomMaxY)
        : vicehud_dialogue::kBottomDefaultY;
    const float h0 = std::max(24.0f, std::isfinite(heights[0]) ? heights[0] : 92.0f);
    const float h1 = std::max(24.0f, std::isfinite(heights[1]) ? heights[1] : 92.0f);

    if (anchor == vicehud_dialogue::DialogueAnchor::Top) {
        float cur_top = std::clamp(ay, kSafeTopY, kSafeBottomY - h0);
        if (visible[0]) {
            out.y[0] = cur_top;
            cur_top = out.y[0] + h0 + out.gap;
        }
        if (visible[1]) {
            float y1 = cur_top;
            if (y1 + h1 > kSafeBottomY) {
                y1 = std::max(visible[0] ? (out.y[0] + h0 + 4.0f) : kSafeTopY, kSafeBottomY - h1);
            }
            out.y[1] = std::max(kSafeTopY, y1);
        }
    } else {
        float cur_bot = std::clamp(ay, kSafeTopY + h0, kSafeBottomY);
        if (visible[0]) {
            out.y[0] = std::max(kSafeTopY, cur_bot - h0);
            cur_bot = out.y[0] - out.gap;
        }
        if (visible[1]) {
            float y1 = cur_bot - h1;
            if (y1 < kSafeTopY) {
                y1 = kSafeTopY;
            }
            out.y[1] = y1;
        }
    }
    return out;
}

// Pure measure-before-reveal & stale-measurement-rejection state machine for slots 0..1.
struct DialogueSlotState {
    bool visible = false;
    bool pending = false;
    bool revealed = false;
    uint64_t pending_since_ms = 0;
    uint32_t expected_html_seq = 0;
    uint32_t adopted_measured_seq = 0;
    float est_h = 92.0f;
    float active_h = 92.0f;
    std::string last_html;
    std::string last_primary;

    void reset() {
        visible = false;
        pending = false;
        revealed = false;
        pending_since_ms = 0;
        expected_html_seq = 0;
        adopted_measured_seq = 0;
        est_h = 92.0f;
        active_h = 92.0f;
        last_html.clear();
        last_primary.clear();
    }
};

struct DialogueBarTracker {
    DialogueSlotState slots[2]{};
    float calib_ratio = 1.05f;

    void reset_all() {
        slots[0].reset();
        slots[1].reset();
    }

    bool any_visible() const noexcept { return slots[0].visible || slots[1].visible; }
    bool any_pending() const noexcept {
        return (slots[0].visible && slots[0].pending) || (slots[1].visible && slots[1].pending);
    }

    void begin_line(int i, uint32_t html_seq, float est_h, float h_hint,
                    bool preview_mode, uint64_t now_ms,
                    const std::string& html, const std::string& primary) {
        auto& st = slots[i];
        st.visible = true;
        st.expected_html_seq = html_seq;
        st.est_h = std::max(32.0f, est_h);
        st.last_html = html;
        st.last_primary = primary;
        if (preview_mode) {
            st.pending = false;
            st.revealed = true;
            st.active_h = (h_hint > 20.0f && h_hint < vicehud_lyric::kMaxMeasuredHeightPx)
                ? h_hint
                : (st.est_h * calib_ratio);
        } else {
            st.pending = true;
            st.revealed = false;
            st.pending_since_ms = now_ms;
            st.active_h = st.est_h * calib_ratio;
        }
    }

    // Returns true if layout/reveal should be updated.
    // Strictly rejects stale measurements (mseq != expected_html_seq or already adopted).
    // Explicit 0.0f failure sentinel ends pending cleanly without corrupting active_h.
    bool on_measurement(int i, uint32_t mseq, float mh, bool& out_adopted_valid_height) {
        out_adopted_valid_height = false;
        auto& st = slots[i];
        if (!st.visible) return false;
        if (mseq != st.expected_html_seq) return false;
        if (mseq == st.adopted_measured_seq) return false;

        st.adopted_measured_seq = mseq;
        const bool was_pending = st.pending;
        st.pending = false;

        if (vicehud_lyric::is_valid_measured_height(mh)) {
            const bool delta = std::fabs(mh - st.active_h) > 2.0f;
            st.active_h = mh;
            out_adopted_valid_height = true;
            if (st.est_h > 25.0f) {
                const float r = mh / st.est_h;
                if (r > 0.75f && r < 1.45f) {
                    calib_ratio = std::clamp(calib_ratio * 0.65f + r * 0.35f, 0.85f, 1.35f);
                }
            }
            return was_pending || delta;
        }
        // Invalid/failure sentinel (e.g. 0.0f): preserve safe calibrated estimate and reveal immediately
        return was_pending;
    }

    bool check_timeouts(uint64_t now_ms, bool timed_out_slot[2]) noexcept {
        bool any = false;
        for (int i = 0; i < 2; ++i) {
            timed_out_slot[i] = false;
            auto& st = slots[i];
            if (st.visible && st.pending && now_ms >= st.pending_since_ms &&
                (now_ms - st.pending_since_ms) >= kMeasureWaitMs) {
                st.pending = false;
                timed_out_slot[i] = true;
                any = true;
            }
        }
        return any;
    }

    // Returns true for each slot that should transition from hidden (alpha=0) to revealed (alpha=1).
    bool compute_reveal_mask(bool reveal_slot[2]) noexcept {
        reveal_slot[0] = reveal_slot[1] = false;
        if (any_pending()) return false;
        bool any = false;
        for (int i = 0; i < 2; ++i) {
            if (slots[i].visible && !slots[i].revealed) {
                slots[i].revealed = true;
                reveal_slot[i] = true;
                any = true;
            }
        }
        return any;
    }
};

// ---- Pure 10-Row Adaptive Menu Card Geometry (zero slot collision with dialogue slots 12..13) ----
inline constexpr std::array<int, 5> kMenuRowSlots = {1, 2, 11, VH_MENU_ROW_SLOT3, VH_MENU_ROW_SLOT4};

struct MenuCardGeometry {
    float x = 1140.0f;
    float y = 470.0f;
    float w = 1320.0f;
    float h = 990.0f;
    float row_pitch = 192.0f;
    int blocks_used = 3;
};

inline MenuCardGeometry compute_menu_card_geometry(bool wide_menu,
                                                   float police_x,
                                                   float police_strip_w,
                                                   float lyrics_x,
                                                   int visible_count,
                                                   bool has_peek_next,
                                                   bool dialogue_preview_active,
                                                   vicehud_dialogue::DialogueAnchor dialogue_anchor) noexcept {
    MenuCardGeometry g{};
    const float base_w = wide_menu ? 1460.0f : 1320.0f;
    const float left_lim = std::max(60.0f, police_x + police_strip_w + 36.0f);
    const float right_lim = std::max(left_lim + 620.0f, lyrics_x - 36.0f);
    g.w = std::min(base_w, std::max(820.0f, right_lim - left_lim));
    g.x = std::floor(left_lim + std::max(0.0f, right_lim - left_lim - g.w) * 0.5f);
    g.x = std::min(g.x, 3840.0f - g.w - 24.0f);

    g.blocks_used = std::clamp((visible_count + (has_peek_next ? 1 : 0) + 1) / 2, 1, 5);
    g.row_pitch = 192.0f;
    g.h = 172.0f + static_cast<float>(g.blocks_used) * g.row_pitch + 204.0f;

    if (g.blocks_used >= 5) {
        if (dialogue_preview_active && dialogue_anchor == vicehud_dialogue::DialogueAnchor::Top) {
            g.y = 440.0f; // Leaves 40..90px below top 2-line preview while keeping footer at 1776
        } else {
            g.y = 410.0f; // Ends at 1746 -> 100+px clear above bottom 2-line preview
        }
    } else {
        g.y = 470.0f;
    }
    return g;
}

} // namespace vicehud_bar
