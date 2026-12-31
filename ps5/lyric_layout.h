#pragma once
// Pure, standalone vertical layout, reflow application, adaptive degradation, and
// metric-preserving mailbox flush logic for ViceHUD scrolling lyrics.
// Header-only and platform-independent so desktop CTest can verify all invariants directly.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "gfx_html.h"
#include "gfx_protocol.h"

namespace vicehud_lyric {

inline constexpr float kBaseClipH           = 620.0f;
inline constexpr float kMaxClipH            = 1240.0f;
inline constexpr float kMinClipH            = 240.0f;
inline constexpr float kScreenBottomSafeY   = 2120.0f;
inline constexpr float kDefaultLyricW       = 1280.0f;
inline constexpr float kBaseCurAnchorY      = 112.0f;
inline constexpr float kMaxAnchorScale      = 2.20f;
inline constexpr float kBaseGapPrev         = 22.0f;
inline constexpr float kBaseGapNxt          = 24.0f;
inline constexpr float kMinGapScale         = 8.0f;
inline constexpr float kReflowMinGapScale   = 4.0f;
inline constexpr float kReflowDeadbandPx    = 6.0f;
inline constexpr float kMinMeasuredHeightPx = 8.0f;
inline constexpr float kMaxMeasuredHeightPx = 600.0f; // matches card_stub.c measure_member("textHeight", ..., 8.0f, 600.0f)
inline constexpr float kMinCurScaleMul      = 0.40f;

inline int scale_font_px(int base_px, float scale) {
    return std::clamp(static_cast<int>(std::lround(static_cast<float>(base_px) * scale)), 12, 96);
}

// Unified lyric_clip viewport height shared by install(), on_config_reloaded(), and render_menu_frame().
// Preserves the exact 620 px viewport at scale <= 1.0 while scaling smoothly up to 1240 px at 2.0x-2.5x,
// bounded by the remaining vertical space on the 4K stage below lyrics_y.
inline float compute_clip_height(float font_scale, float lyrics_y) {
    const float ls = std::clamp(font_scale, 0.80f, 2.50f);
    const float desired = (ls <= 1.0f)
        ? kBaseClipH
        : std::clamp(kBaseClipH * std::max(1.0f, ls * 0.90f), kBaseClipH, kMaxClipH);
    const float avail_screen = std::clamp(kScreenBottomSafeY - lyrics_y, kMinClipH, 1400.0f);
    return std::min(desired, avail_screen);
}

// Fixed nominal Y anchor for the current lyric row inside lyric_clip.
// Identical to v0.12.0 for 0.80x..1.80x when clip_h is roomy, extends to 2.20x for large scales,
// and caps at 35% of clip_h if lyrics_y is placed close to the bottom of the screen.
inline float compute_cur_anchor_y(float font_scale, float clip_h) {
    const float ls = std::clamp(font_scale, 0.80f, 2.50f);
    const float nominal = kBaseCurAnchorY * std::min(ls, kMaxAnchorScale);
    const float max_anchor = std::max(0.0f, clip_h * 0.35f);
    return std::min(nominal, max_anchor);
}

// Decode next UTF-8 codepoint and advance index. Invalid bytes advance by 1 as U+FFFD.
inline uint32_t next_utf8_cp(const std::string& s, size_t& i) {
    const unsigned char c0 = static_cast<unsigned char>(s[i]);
    if (c0 < 0x80u) {
        ++i;
        return c0;
    }
    if ((c0 & 0xE0u) == 0xC0u && i + 1 < s.size()) {
        const unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
        if ((c1 & 0xC0u) == 0x80u) {
            i += 2;
            return ((c0 & 0x1Fu) << 6) | (c1 & 0x3Fu);
        }
    } else if ((c0 & 0xF0u) == 0xE0u && i + 2 < s.size()) {
        const unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
        const unsigned char c2 = static_cast<unsigned char>(s[i + 2]);
        if ((c1 & 0xC0u) == 0x80u && (c2 & 0xC0u) == 0x80u) {
            i += 3;
            return ((c0 & 0x0Fu) << 12) | ((c1 & 0x3Fu) << 6) | (c2 & 0x3Fu);
        }
    } else if ((c0 & 0xF8u) == 0xF0u && i + 3 < s.size()) {
        const unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
        const unsigned char c2 = static_cast<unsigned char>(s[i + 2]);
        const unsigned char c3 = static_cast<unsigned char>(s[i + 3]);
        if ((c1 & 0xC0u) == 0x80u && (c2 & 0xC0u) == 0x80u && (c3 & 0xC0u) == 0x80u) {
            i += 4;
            return ((c0 & 0x07u) << 18) | ((c1 & 0x3Fu) << 12) | ((c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
        }
    }
    ++i;
    return 0xFFFDu;
}

inline bool is_wide_glyph(uint32_t cp) {
    return (cp >= 0x1100u && cp <= 0x115Fu) ||
           (cp >= 0x2E80u && cp <= 0xA4CFu) ||
           (cp >= 0xAC00u && cp <= 0xD7AFu) ||
           (cp >= 0xF900u && cp <= 0xFAFFu) ||
           (cp >= 0xFE10u && cp <= 0xFE6Fu) ||
           (cp >= 0xFF00u && cp <= 0xFF60u) ||
           (cp >= 0xFFE0u && cp <= 0xFFE6u);
}

inline float estimate_cp_advance(uint32_t cp, int font_px, bool bold) {
    const float sz = static_cast<float>(font_px);
    if (is_wide_glyph(cp)) {
        return sz * (bold ? 1.04f : 1.00f);
    }
    if (cp == ' ' || cp == '\t') {
        return sz * 0.30f;
    }
    if (cp < 0x80u) {
        const char ch = static_cast<char>(cp);
        float f = 0.54f;
        if (ch == 'i' || ch == 'l' || ch == 'I' || ch == 'j' || ch == 't' || ch == 'f' ||
            ch == 'r' || ch == '.' || ch == ',' || ch == '\'' || ch == '!' || ch == ':' ||
            ch == ';' || ch == '|' || ch == '1') {
            f = 0.31f;
        } else if (ch == 'm' || ch == 'w' || ch == 'M' || ch == 'W' || ch == '@' || ch == '%') {
            f = 0.78f;
        } else if (ch >= 'A' && ch <= 'Z') {
            f = 0.64f;
        }
        return sz * f * (bold ? 1.06f : 1.00f);
    }
    return sz * (bold ? 0.62f : 0.58f);
}

// Word-wrap aware line-count estimator calibrated against Scaleform GFx TextField(wordWrap=true).
inline int estimate_wrapped_lines(const std::string& text, int font_px, bool bold, float box_w = kDefaultLyricW) {
    if (text.empty()) return 0;
    const float max_w = std::max(120.0f, box_w - 24.0f);
    int lines = 1;
    float cur_w = 0.0f;

    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        if (text[i] == '\r') {
            ++i;
            continue;
        }
        if (text[i] == '\n') {
            ++lines;
            cur_w = 0.0f;
            ++i;
            continue;
        }

        const uint32_t first_cp = next_utf8_cp(text, i);
        if (first_cp == ' ' || first_cp == '\t') {
            const float sp_w = estimate_cp_advance(first_cp, font_px, bold);
            if (cur_w > 0.0f) {
                cur_w += sp_w;
            }
            continue;
        }
        if (is_wide_glyph(first_cp)) {
            const float gw = estimate_cp_advance(first_cp, font_px, bold);
            if (cur_w > 0.0f && cur_w + gw > max_w) {
                ++lines;
                cur_w = gw;
            } else {
                cur_w += gw;
            }
            continue;
        }

        // Accumulate contiguous non-space, non-CJK word token for accurate English word wrapping
        float word_w = estimate_cp_advance(first_cp, font_px, bold);
        while (i < n) {
            if (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r') break;
            size_t peek = i;
            uint32_t cp = next_utf8_cp(text, peek);
            if (is_wide_glyph(cp)) break;
            word_w += estimate_cp_advance(cp, font_px, bold);
            i = peek;
        }

        if (cur_w > 0.0f && cur_w + word_w > max_w) {
            ++lines;
            cur_w = 0.0f;
        }
        if (word_w <= max_w) {
            cur_w += word_w;
        } else {
            const int extra = static_cast<int>(std::ceil(word_w / max_w)) - 1;
            lines += std::max(0, extra);
            cur_w = std::fmod(word_w, max_w);
            if (cur_w < 1.0f) cur_w = max_w;
        }
    }
    return std::max(1, lines);
}

// Calibrated against real PS5 4K Scaleform measurements (Issue #4 Shot A & Shot B):
//   - Wrapped line height ~ 1.30 * font_px
//   - Inter-language <br/> transition padding ~ 4 + 0.18 * sec_px
inline float estimate_lyric_block_height(const std::string& primary,
                                         const std::string& secondary,
                                         int prim_px,
                                         int sec_px,
                                         bool bold,
                                         float box_w = kDefaultLyricW) {
    float h = 0.0f;
    bool has_prim = false;
    if (!primary.empty()) {
        const int lines = estimate_wrapped_lines(primary, prim_px, bold, box_w);
        h += static_cast<float>(lines) * (static_cast<float>(prim_px) * 1.30f);
        has_prim = true;
    }
    if (!secondary.empty() && secondary != primary && vicehud_html::is_scaleform_safe_text(secondary)) {
        const int lines = estimate_wrapped_lines(secondary, sec_px, false, box_w);
        h += static_cast<float>(lines) * (static_cast<float>(sec_px) * 1.30f);
        if (has_prim) {
            h += 4.0f + static_cast<float>(sec_px) * 0.18f;
        }
    }
    return std::max(h, 34.0f);
}

// Extreme last-resort helper: UTF-8 safely trims primary text with "..." until its estimated
// wrapped height genuinely fits inside max_h (instead of pretending an overflowing block fits).
inline std::string truncate_text_to_fit_height(const std::string& text,
                                               int font_px,
                                               bool bold,
                                               float max_h,
                                               float box_w = kDefaultLyricW) {
    if (text.empty()) return {};
    const float line_h = std::max(14.0f, static_cast<float>(font_px) * 1.30f);
    const int max_lines = std::max(1, static_cast<int>(std::floor(max_h / line_h)));
    if (estimate_wrapped_lines(text, font_px, bold, box_w) <= max_lines) {
        return text;
    }
    // Binary search largest valid UTF-8 prefix (+ "...") whose wrapped lines <= max_lines
    std::vector<size_t> boundaries;
    boundaries.reserve(text.size() + 1);
    boundaries.push_back(0u);
    for (size_t i = 0; i < text.size();) {
        next_utf8_cp(text, i);
        boundaries.push_back(i);
    }
    size_t lo = 1u;
    size_t hi = boundaries.size() - 1u;
    size_t best = 1u;
    while (lo <= hi) {
        const size_t mid = lo + (hi - lo) / 2u;
        std::string cand = text.substr(0u, boundaries[mid]) + "...";
        if (estimate_wrapped_lines(cand, font_px, bold, box_w) <= max_lines) {
            best = mid;
            lo = mid + 1u;
        } else {
            if (mid == 0u) break;
            hi = mid - 1u;
        }
    }
    return text.substr(0u, boundaries[best]) + "...";
}

struct LyricLayoutInput {
    float font_scale = 1.0f;
    float lyrics_y = 824.0f;
    bool has_prev = false;
    bool has_cur = false;
    bool has_nxt = false;
    float prev_h = 0.0f;
    float cur_h = 0.0f;
    float cur_primary_only_h = 0.0f; // optional primary-only height for extreme fallback
    float nxt_h = 0.0f;
    bool prev_was_visible = false;   // used when is_reflow == true for anti-flap stability
    bool nxt_was_visible = false;    // used when is_reflow == true for anti-flap stability
    bool has_cur_y_actual = false;   // actual live Y of Current row during reflow (P1-03 consistency!)
    float cur_y_actual = 0.0f;
    bool is_reflow = false;
};

struct LyricLayoutResult {
    float clip_h = kBaseClipH;
    float y_cur = kBaseCurAnchorY;
    float y_prev = 0.0f;
    float y_nxt = 0.0f;
    float eff_cur_h = 0.0f;          // truthful effective Current height (never falsely clamped to clip_h)
    bool show_prev = false;
    bool show_cur = false;
    bool show_nxt = false;
    bool cur_lifted = false;         // true when Current sits above y_cur_nom
    bool cur_drop_secondary = false; // extreme fallback: drop secondary EN line when cur alone > clip_h
    bool cur_requires_truncate = false; // extreme fallback: even scaled primary > clip_h -> caller must truncate
    float cur_scale_mul = 1.0f;      // last-resort scale multiplier [kMinCurScaleMul..1.0]
    float avail_above = 0.0f;
    float avail_below = 0.0f;
    float gap_prev = kBaseGapPrev;
    float gap_nxt = kBaseGapNxt;
};

// Solves vertical placement inside lyric_clip with strict physical invariants:
//   1. Hard physical bounds ALWAYS hold on both initial layout AND reflow (P1-01 / P1-02):
//      - Visible Current never overflows [0, clip_h] (unless cur_requires_truncate signals caller to trim).
//      - Visible Previous always satisfies y_prev >= 0 and y_prev + prev_h < y_cur.
//      - Visible Next always satisfies y_nxt > y_cur + eff_cur_h and y_nxt + nxt_h <= clip_h.
//   2. Independent top/bottom budgets: hiding Previous is NEVER triggered when Current is anchored
//      and Next is the row lacking room below Current.
//   3. Single authoritative anchor (P1-03): during reflow, if has_cur_y_actual is provided,
//      out.y_cur starts at cur_y_actual (keeping Current steady without jumping downward if previously lifted,
//      and lifting upward immediately if cur grew past clip_h) and both Previous and Next are placed
//      relative to that exact out.y_cur.
//   4. Anti-flap hysteresis without violating physical bounds: initial placement requires min_gap (8*ls);
//      already-visible reflow rows may compress gap down to reflow_min_gap (4*ls, >= 4px) while still
//      strictly staying inside [0, clip_h] with positive separation.
inline LyricLayoutResult solve_lyric_vertical_layout(const LyricLayoutInput& in) {
    LyricLayoutResult out{};
    const float ls = std::clamp(in.font_scale, 0.80f, 2.50f);
    out.clip_h = compute_clip_height(ls, in.lyrics_y);

    const float y_cur_nom = compute_cur_anchor_y(ls, out.clip_h);
    const float std_gap_prev = kBaseGapPrev * ls;
    const float std_gap_nxt  = kBaseGapNxt * ls;
    const float min_gap_prev = std::max(8.0f, kMinGapScale * ls);
    const float min_gap_nxt  = std::max(8.0f, kMinGapScale * ls);
    const float rf_min_gap   = std::max(4.0f, kReflowMinGapScale * ls);

    // On reflow, keep the actual live Current anchor (clamped within [0, y_cur_nom]) so Current
    // never jumps downward mid-cue and every row is computed against the exact same anchor.
    out.y_cur = (in.is_reflow && in.has_cur_y_actual)
        ? std::clamp(in.cur_y_actual, 0.0f, y_cur_nom)
        : y_cur_nom;
    out.show_cur = in.has_cur;
    out.gap_prev = std_gap_prev;
    out.gap_nxt  = std_gap_nxt;

    float eff_cur_h = in.has_cur ? std::max(in.cur_h, 34.0f) : 0.0f;

    // 1. Current row placement & extreme Current-only fallback (ZERO positive overflow tolerance!)
    if (in.has_cur) {
        if (out.y_cur + eff_cur_h > out.clip_h) {
            if (eff_cur_h <= out.clip_h) {
                out.y_cur = std::max(0.0f, out.clip_h - eff_cur_h);
            } else {
                // Even lifting Current to y=0 cannot fit full bilingual Current row -> drop secondary line
                out.y_cur = 0.0f;
                out.cur_drop_secondary = true;
                const float prim_h = (in.cur_primary_only_h > 0.0f)
                    ? std::max(in.cur_primary_only_h, 24.0f)
                    : std::max(eff_cur_h * 0.60f, 24.0f);
                if (prim_h > out.clip_h) {
                    // Last-resort fallback: scale down current primary font; report truthful eff_cur_h!
                    out.cur_scale_mul = std::clamp((out.clip_h - 4.0f) / prim_h, kMinCurScaleMul, 1.0f);
                    eff_cur_h = prim_h * out.cur_scale_mul;
                    if (eff_cur_h > out.clip_h) {
                        // Even at kMinCurScaleMul the text still exceeds clip_h -> caller must truncate
                        out.cur_requires_truncate = true;
                    }
                } else {
                    eff_cur_h = prim_h;
                }
            }
        }
        out.cur_lifted = (out.y_cur + 0.5f < y_cur_nom);
    }
    out.eff_cur_h = eff_cur_h;

    // 2. Independent budgets above and below Current (or Next when has_cur==false)
    //    When has_cur==false && has_nxt==true, solve Next first (Next > Previous) so Previous's
    //    top ceiling uses the real Next Y and Previous/Next can NEVER overlap (R2-P2-02).
    if (!in.has_cur && in.has_nxt && in.nxt_h > 0.0f) {
        if (in.is_reflow && !in.nxt_was_visible) {
            out.show_nxt = false;
        } else if (in.nxt_h <= out.clip_h - out.y_cur) {
            out.show_nxt = true;
            out.y_nxt = out.y_cur;
        } else if (in.nxt_h <= out.clip_h) {
            out.show_nxt = true;
            out.y_nxt = std::max(0.0f, out.clip_h - in.nxt_h);
        } else {
            out.show_nxt = false;
        }
    }

    const float top_ceiling = in.has_cur ? out.y_cur : (out.show_nxt ? out.y_nxt : out.y_cur);
    out.avail_above = std::max(0.0f, top_ceiling);
    out.avail_below = in.has_cur
        ? std::max(0.0f, out.clip_h - (out.y_cur + eff_cur_h))
        : std::max(0.0f, out.clip_h - out.y_cur);

    // 3. Previous row — governed strictly by avail_above (NEVER exceeds [0, top_ceiling])
    if (in.has_prev && in.prev_h > 0.0f) {
        if (in.is_reflow && !in.prev_was_visible) {
            out.show_prev = false;
        } else {
            const float hard_min = (in.is_reflow && in.prev_was_visible) ? rf_min_gap : min_gap_prev;
            if (in.prev_h + std_gap_prev <= out.avail_above) {
                out.show_prev = true;
                out.gap_prev = std_gap_prev;
                out.y_prev = top_ceiling - in.prev_h - std_gap_prev;
            } else if (in.prev_h + hard_min <= out.avail_above) {
                out.show_prev = true;
                out.gap_prev = std::clamp(out.avail_above - in.prev_h, hard_min, std_gap_prev);
                out.y_prev = top_ceiling - in.prev_h - out.gap_prev;
            } else {
                out.show_prev = false;
            }
        }
    }

    // 4. Next row when Current is active — governed strictly by avail_below
    if (in.has_cur && in.has_nxt && in.nxt_h > 0.0f) {
        if (in.is_reflow && !in.nxt_was_visible) {
            out.show_nxt = false;
        } else {
            const float hard_min = (in.is_reflow && in.nxt_was_visible) ? rf_min_gap : min_gap_nxt;
            if (in.nxt_h + std_gap_nxt <= out.avail_below) {
                out.show_nxt = true;
                out.gap_nxt = std_gap_nxt;
                out.y_nxt = out.y_cur + eff_cur_h + std_gap_nxt;
            } else if (in.nxt_h + hard_min <= out.avail_below) {
                out.show_nxt = true;
                out.gap_nxt = std::clamp(out.avail_below - in.nxt_h, hard_min, std_gap_nxt);
                out.y_nxt = out.y_cur + eff_cur_h + out.gap_nxt;
            } else {
                out.show_nxt = false;
            }
        }
    }

    return out;
}

// Pure applied-state helper shared between main.cpp reflow_lyric_targets() and desktop tests.
// Guarantees that the deadband NEVER leaves a live displayed row clipping [0, clip_h] or overlapping Current!
struct AppliedRowState {
    bool visible = false;
    float y = 0.0f;
    float h = 0.0f;
};

struct AppliedLyricReflow {
    AppliedRowState prev{};
    AppliedRowState cur{};
    AppliedRowState nxt{};
    bool cur_moved = false;
    bool prev_moved = false;
    bool prev_faded = false;
    bool nxt_moved = false;
    bool nxt_faded = false;
};

// Measurement range contract shared with card_stub.c:
//   - Valid textHeight is strictly inside (kMinMeasuredHeightPx, kMaxMeasuredHeightPx) = (8, 600).
//   - card_stub.c writes measured_h = 0.0f as the explicit failure sentinel (never 32.0f).
inline bool is_valid_measured_height(float measured_h) {
    return measured_h > kMinMeasuredHeightPx && measured_h < kMaxMeasuredHeightPx;
}

// Pure measurement adoption gate (R2-P1-01 / R3-P2-01): ALWAYS adopts valid Scaleform measured_h
// in (8, 600) so even sub-6px growth participates in geometric safety checks (visual deadband lives
// strictly inside apply_lyric_reflow_state(), never suppressing clip/overlap correction).
inline bool adopt_lyric_measurement(float& est_h, bool& measured_done, float measured_h) {
    if (measured_done) return false;
    if (!is_valid_measured_height(measured_h)) return false;
    measured_done = true;
    if (std::fabs(measured_h - est_h) > 0.01f) {
        est_h = measured_h;
        return true;
    }
    return false;
}

inline AppliedLyricReflow apply_lyric_reflow_state(const AppliedRowState& old_prev,
                                                   const AppliedRowState& old_cur,
                                                   const AppliedRowState& old_nxt,
                                                   const LyricLayoutResult& lay) {
    AppliedLyricReflow out{};
    out.prev = old_prev;
    out.cur  = old_cur;
    out.nxt  = old_nxt;

    // 1. Current row: ALWAYS stay synchronized with lay.y_cur; illegal-position fixes apply even if < 0.5px (R2-P2-01)
    if (old_cur.visible) {
        const float cur_h = (lay.eff_cur_h > 0.0f) ? lay.eff_cur_h : old_cur.h;
        const bool old_cur_invalid = (old_cur.y < -1e-3f) || (old_cur.y + cur_h > lay.clip_h + 1e-3f);
        const float cur_delta = std::fabs(lay.y_cur - old_cur.y);
        if ((old_cur_invalid && cur_delta > 1e-4f) || cur_delta > 0.5f) {
            out.cur.y = lay.y_cur;
            out.cur_moved = true;
        }
    }

    const float live_cur_end = out.cur.visible
        ? (out.cur.y + ((lay.eff_cur_h > 0.0f) ? lay.eff_cur_h : out.cur.h))
        : lay.y_cur;

    // 2. Next row first (needed so !old_cur.visible top_ceiling uses live Next Y for R2-P2-02).
    //    When Current is absent, Next is the primary anchor row so use the 0.5px anchor deadband
    //    to guarantee |out.nxt.y - lay.y_nxt| < rf_min_gap and prevent any Previous/Next overlap.
    if (old_nxt.visible) {
        if (!lay.show_nxt) {
            out.nxt.visible = false;
            out.nxt_faded = true;
        } else {
            const bool old_nxt_invalid =
                (out.cur.visible && old_nxt.y < live_cur_end - 1e-3f) ||
                (old_nxt.y + old_nxt.h > lay.clip_h + 1e-3f) ||
                (old_nxt.y < -1e-3f);
            const float nxt_deadband = out.cur.visible ? kReflowDeadbandPx : 0.5f;
            const float nxt_delta = std::fabs(lay.y_nxt - old_nxt.y);
            if ((old_nxt_invalid && nxt_delta > 1e-4f) || nxt_delta > nxt_deadband) {
                out.nxt.y = lay.y_nxt;
                out.nxt_moved = true;
            }
        }
    }

    // 3. Previous row: deadband applies ONLY if old position still satisfies [0, live_top_ceiling] with no overlap
    const float live_top_ceiling = out.cur.visible ? out.cur.y : (out.nxt.visible ? out.nxt.y : lay.y_cur);
    if (old_prev.visible) {
        if (!lay.show_prev) {
            out.prev.visible = false;
            out.prev_faded = true;
        } else {
            const bool has_lower_row = out.cur.visible || out.nxt.visible;
            const bool old_prev_invalid =
                (old_prev.y < -1e-3f) ||
                (old_prev.y + old_prev.h > lay.clip_h + 1e-3f) ||
                (has_lower_row && old_prev.y + old_prev.h > live_top_ceiling + 1e-3f);
            const float prev_delta = std::fabs(lay.y_prev - old_prev.y);
            if ((old_prev_invalid && prev_delta > 1e-4f) || prev_delta > kReflowDeadbandPx) {
                out.prev.y = lay.y_prev;
                out.prev_moved = true;
            }
        }
    }

    return out;
}

// Payload-owned byte slices inside VhTextSlot that strictly exclude stub-written output fields
// (measured_seq, measured_w, measured_h), eliminating the whole-mailbox overwrite race without
// changing the VHMBOX06 binary layout.
struct SlotWriteSlice {
    size_t offset = 0;
    size_t length = 0;
};

inline std::array<SlotWriteSlice, 3> get_payload_owned_slot_slices(bool include_html) {
    constexpr size_t s0_off = 0u;
    constexpr size_t s0_len = offsetof(VhTextSlot, measured_seq);
    constexpr size_t s1_off = offsetof(VhTextSlot, bg_rect_idx);
    constexpr size_t s1_len = offsetof(VhTextSlot, measured_w) - s1_off;
    constexpr size_t s2_off = offsetof(VhTextSlot, bg_alpha);
    const size_t s2_len = (include_html ? sizeof(VhTextSlot) : offsetof(VhTextSlot, html)) - s2_off;
    return {{
        {s0_off, s0_len},
        {s1_off, s1_len},
        {s2_off, s2_len},
    }};
}

inline bool text_slot_payload_changed(const VhTextSlot& cur, const VhTextSlot& prev, bool& out_html_changed) {
    const auto* a = reinterpret_cast<const uint8_t*>(&cur);
    const auto* b = reinterpret_cast<const uint8_t*>(&prev);
    out_html_changed = (cur.html_seq != prev.html_seq) ||
                       (std::memcmp(cur.html, prev.html, VH_HTML_CAP) != 0);
    if (out_html_changed) return true;
    const auto slices = get_payload_owned_slot_slices(false);
    for (const auto& sl : slices) {
        if (std::memcmp(a + sl.offset, b + sl.offset, sl.length) != 0) {
            return true;
        }
    }
    return false;
}

inline void copy_text_slot_payload(VhTextSlot& dst, const VhTextSlot& src, bool include_html) {
    auto* d = reinterpret_cast<uint8_t*>(&dst);
    const auto* s = reinterpret_cast<const uint8_t*>(&src);
    const auto slices = get_payload_owned_slot_slices(include_html);
    for (const auto& sl : slices) {
        std::memcpy(d + sl.offset, s + sl.offset, sl.length);
    }
}

struct FlushStats {
    bool ok = true;
    size_t write_calls = 0;
    size_t bytes_written = 0;
};

// Incremental, metric-preserving, failure-safe mailbox flush with race-free master_visible ordering.
// Ordering invariant (prevents 1-frame menu flash & stale preview rect leaks on menu open/close):
//   - When turning OFF (shadow.master_visible == 0): write master_visible FIRST so card_stub hides immediately.
//   - When ON (shadow.master_visible != 0): write embed_fonts..rects[15] and ALL changed texts[0..16] FIRST,
//     and write master_visible LAST so card_stub NEVER observes master_visible==1 alongside stale menu/preview slots!
// Only updates last_flushed for slices whose write succeeded; any write failure immediately
// invalidates have_last_flushed and returns ok=false so the caller keeps dirty_=true and retries.
template <typename WriteFn>
inline FlushStats flush_mailbox_payload(const VhMailbox& shadow,
                                        VhMailbox& last_flushed,
                                        bool& have_last_flushed,
                                        WriteFn&& write_fn) {
    FlushStats stats{};
    constexpr size_t kMasterOff = offsetof(VhMailbox, master_visible);
    constexpr size_t kMasterLen = sizeof(shadow.master_visible);
    constexpr size_t kBodyOff   = offsetof(VhMailbox, embed_fonts);
    constexpr size_t kBodyLen   = offsetof(VhMailbox, texts) - kBodyOff;
    const auto* cur_base = reinterpret_cast<const uint8_t*>(&shadow);
    auto* prev_base = reinterpret_cast<uint8_t*>(&last_flushed);

    const bool full_sync = !have_last_flushed;
    const bool master_changed = full_sync ||
                                (std::memcmp(cur_base + kMasterOff, prev_base + kMasterOff, kMasterLen) != 0);
    const bool hide_now = (shadow.master_visible == 0u);

    auto flush_master = [&]() -> bool {
        if (!master_changed) return true;
        if (!write_fn(kMasterOff, cur_base + kMasterOff, kMasterLen)) {
            have_last_flushed = false;
            stats.ok = false;
            return false;
        }
        std::memcpy(prev_base + kMasterOff, cur_base + kMasterOff, kMasterLen);
        ++stats.write_calls;
        stats.bytes_written += kMasterLen;
        return true;
    };

    if (hide_now) {
        if (!flush_master()) return stats;
    }

    if (full_sync || std::memcmp(cur_base + kBodyOff, prev_base + kBodyOff, kBodyLen) != 0) {
        if (!write_fn(kBodyOff, cur_base + kBodyOff, kBodyLen)) {
            have_last_flushed = false;
            stats.ok = false;
            return stats;
        }
        std::memcpy(prev_base + kBodyOff, cur_base + kBodyOff, kBodyLen);
        ++stats.write_calls;
        stats.bytes_written += kBodyLen;
    }

    for (int i = 0; i < VH_MAX_TEXTS; ++i) {
        bool html_changed = full_sync;
        if (!full_sync && !text_slot_payload_changed(shadow.texts[i], last_flushed.texts[i], html_changed)) {
            continue;
        }
        const bool write_html = full_sync || html_changed;
        const auto slices = get_payload_owned_slot_slices(write_html);
        const size_t slot_off = offsetof(VhMailbox, texts) + static_cast<size_t>(i) * sizeof(VhTextSlot);
        const auto* slot_bytes = reinterpret_cast<const uint8_t*>(&shadow.texts[i]);
        auto* prev_slot_bytes = reinterpret_cast<uint8_t*>(&last_flushed.texts[i]);

        for (const auto& sl : slices) {
            if (!full_sync && std::memcmp(slot_bytes + sl.offset, prev_slot_bytes + sl.offset, sl.length) == 0) {
                continue;
            }
            if (!write_fn(slot_off + sl.offset, slot_bytes + sl.offset, sl.length)) {
                have_last_flushed = false;
                stats.ok = false;
                return stats;
            }
            std::memcpy(prev_slot_bytes + sl.offset, slot_bytes + sl.offset, sl.length);
            ++stats.write_calls;
            stats.bytes_written += sl.length;
        }
    }

    if (!hide_now) {
        if (!flush_master()) return stats;
    }

    have_last_flushed = true;
    return stats;
}

} // namespace vicehud_lyric
