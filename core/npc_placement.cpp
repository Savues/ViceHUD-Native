#include "npc_placement.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace vicehud::npc {

namespace {

// Decode one UTF-8 codepoint starting at s[pos], returning codepoint and advancing pos.
uint32_t next_utf8(const std::string& s, size_t& pos) noexcept {
    if (pos >= s.size()) return 0;
    uint8_t c = static_cast<uint8_t>(s[pos]);
    if (c < 0x80u) {
        ++pos;
        return c;
    }
    if ((c & 0xE0u) == 0xC0u && pos + 1 < s.size()) {
        uint32_t cp = ((c & 0x1Fu) << 6) | (static_cast<uint8_t>(s[pos + 1]) & 0x3Fu);
        pos += 2;
        return cp;
    }
    if ((c & 0xF0u) == 0xE0u && pos + 2 < s.size()) {
        uint32_t cp = ((c & 0x0Fu) << 12) |
                      ((static_cast<uint8_t>(s[pos + 1]) & 0x3Fu) << 6) |
                      (static_cast<uint8_t>(s[pos + 2]) & 0x3Fu);
        pos += 3;
        return cp;
    }
    if ((c & 0xF8u) == 0xF0u && pos + 3 < s.size()) {
        uint32_t cp = ((c & 0x07u) << 18) |
                      ((static_cast<uint8_t>(s[pos + 1]) & 0x3Fu) << 12) |
                      ((static_cast<uint8_t>(s[pos + 2]) & 0x3Fu) << 6) |
                      (static_cast<uint8_t>(s[pos + 3]) & 0x3Fu);
        pos += 4;
        return cp;
    }
    ++pos;
    return c;
}

bool is_cjk_or_fullwidth(uint32_t cp) noexcept {
    return (cp >= 0x2E80u && cp <= 0x9FFFu) ||
           (cp >= 0xF900u && cp <= 0xFAFFu) ||
           (cp >= 0xFF00u && cp <= 0xFFEFu) ||
           (cp >= 0x3000u && cp <= 0x303Fu);
}

// Punctuation that must never start a wrapped line (line-start forbidden / kinsoku).
bool is_closing_or_pause_punct(uint32_t cp) noexcept {
    switch (cp) {
        case ',': case '.': case '!': case '?': case ';': case ':':
        case ')': case ']': case '}': case '"': case '\'':
        case 0x3001u: // 、
        case 0x3002u: // 。
        case 0xFF0Cu: // ，
        case 0xFF01u: // ！
        case 0xFF1Fu: // ？
        case 0xFF1Bu: // ；
        case 0xFF1Au: // ：
        case 0xFF09u: // ）
        case 0x300Bu: // 》
        case 0x300Du: // 」
        case 0x300Fu: // 』
        case 0x201Du: // ”
        case 0x2019u: // ’
        case 0x2026u: // …
            return true;
        default:
            return false;
    }
}

bool is_preferred_break_after(uint32_t cp) noexcept {
    if (cp == ' ' || cp == '\t') return true;
    return is_closing_or_pause_punct(cp);
}

struct GlyphSpan {
    size_t byte_start = 0;
    size_t byte_end = 0;
    uint32_t cp = 0;
    float advance = 0.0f;
};

std::vector<GlyphSpan> measure_glyphs(const std::string& utf8, float font_px) {
    std::vector<GlyphSpan> out;
    size_t pos = 0;
    while (pos < utf8.size()) {
        size_t s = pos;
        uint32_t cp = next_utf8(utf8, pos);
        if (cp == '\r' || cp == '\n') continue;
        float adv = is_cjk_or_fullwidth(cp) ? (font_px * 1.00f)
                  : (cp == ' ')             ? (font_px * 0.34f)
                                            : (font_px * 0.56f);
        out.push_back({s, pos, cp, adv});
    }
    return out;
}

float sum_width(const std::vector<GlyphSpan>& g, size_t a, size_t b) noexcept {
    float w = 0.0f;
    for (size_t i = a; i < b; ++i) w += g[i].advance;
    return w;
}

std::string slice_trimmed(const std::string& src, const std::vector<GlyphSpan>& g, size_t a, size_t b) {
    while (a < b && g[a].cp == ' ') ++a;
    while (b > a && g[b - 1].cp == ' ') --b;
    if (a >= b) return {};
    return src.substr(g[a].byte_start, g[b - 1].byte_end - g[a].byte_start);
}

bool is_finite_f(float v) noexcept { return std::isfinite(v); }

} // namespace

const char* reason_name(Reason r) noexcept {
    switch (r) {
        case Reason::None: return "none";
        case Reason::Disabled: return "disabled";
        case Reason::ModeBar: return "mode_bar";
        case Reason::StoryPreempt: return "story_preempt";
        case Reason::StoryCooldown: return "story_cooldown";
        case Reason::StorySkipped: return "story_skipped";
        case Reason::PausedFreeze: return "paused_freeze";
        case Reason::MenuOpen: return "menu_open";
        case Reason::PlayerBusyBarOnly: return "player_busy_bar";
        case Reason::SessionReset: return "session_reset";
        case Reason::NotAudible: return "not_audible";
        case Reason::RenderRejected: return "render_rejected";
        case Reason::UnverifiedSpeaker: return "unverified_speaker";
        case Reason::InvalidData: return "invalid_data";
        case Reason::StaleSample: return "stale_sample";
        case Reason::TooFar: return "too_far";
        case Reason::TooShortForHead: return "too_short_for_head";
        case Reason::TooShortForBarFallback: return "too_short_for_bar_fallback";
        case Reason::TooLongOverTwoLines: return "too_long_over_two_lines";
        case Reason::FontBelowMinReadable: return "font_below_min_readable";
        case Reason::VisibilityUnknown: return "visibility_unknown";
        case Reason::OccludedGrace: return "occluded_grace";
        case Reason::OccludedFallback: return "occluded_fallback";
        case Reason::OffscreenGrace: return "offscreen_grace";
        case Reason::OffscreenFallback: return "offscreen_fallback";
        case Reason::ActorChangedFallback: return "actor_changed_fallback";
        case Reason::LayoutConflictFallback: return "layout_conflict_fallback";
        case Reason::CapacityLimit: return "capacity_limit";
        case Reason::BarStickyAfterFallback: return "bar_sticky";
        case Reason::BarDirect: return "bar_direct";
        case Reason::HeadShown: return "head_shown";
        case Reason::HeadKept: return "head_kept";
    }
    return "unknown";
}

const char* route_name(Route r) noexcept {
    switch (r) {
        case Route::Hidden: return "Hidden";
        case Route::Bar:    return "Bar";
        case Route::Head:   return "Head";
    }
    return "Unknown";
}

bool Rect::valid() const noexcept {
    return is_finite_f(x) && is_finite_f(y) && is_finite_f(w) && is_finite_f(h) && w > 0.0f && h > 0.0f;
}

void PlacementConfig::clamp() noexcept {
    max_lines = std::clamp(max_lines, 0, 2);
    max_head_slots = std::clamp(max_head_slots, 1, 2);
    if (!is_finite_f(head_distance_m)) head_distance_m = 10.0f;
    head_distance_m = std::clamp(head_distance_m, 5.0f, 15.0f);
    head_scale_pct = std::clamp(head_scale_pct, 80, 140);
    smooth_tau_ms = std::clamp<uint32_t>(smooth_tau_ms, 0u, 300u);
}

WrapResult wrap_overhead_text(const std::string& utf8, float font_px, float max_width_px) {
    WrapResult res{};
    if (utf8.empty() || !is_finite_f(font_px) || font_px <= 1.0f || !is_finite_f(max_width_px) || max_width_px <= font_px) {
        return res;
    }
    auto glyphs = measure_glyphs(utf8, font_px);
    if (glyphs.empty()) return res;

    const float line_h = font_px * 1.28f;
    const float total_w = sum_width(glyphs, 0, glyphs.size());
    if (total_w <= max_width_px) {
        res.fits = true;
        res.two_lines = false;
        res.text = slice_trimmed(utf8, glyphs, 0, glyphs.size());
        res.est_w = total_w;
        res.est_h = line_h;
        return res;
    }

    // Two-line wrap: prefer natural break near 14..18 CJK chars (or balanced split), never orphan punctuation.
    size_t best_split = 0;
    float best_score = std::numeric_limits<float>::infinity();
    const float half_target = std::min(total_w * 0.52f, max_width_px * 0.96f);

    for (size_t split = 1; split < glyphs.size(); ++split) {
        // Skip leading spaces on line 2 when checking orphan punctuation
        size_t l2_start = split;
        while (l2_start < glyphs.size() && glyphs[l2_start].cp == ' ') ++l2_start;
        if (l2_start >= glyphs.size()) continue;
        if (is_closing_or_pause_punct(glyphs[l2_start].cp)) continue; // never start line 2 with punctuation

        // Also avoid a single orphan punctuation character left alone on line 2
        if (glyphs.size() - l2_start == 1 && is_closing_or_pause_punct(glyphs[l2_start].cp)) continue;

        float w1 = sum_width(glyphs, 0, split);
        float w2 = sum_width(glyphs, l2_start, glyphs.size());
        if (w1 > max_width_px || w2 > max_width_px) continue;

        float balance = std::fabs(w1 - half_target);
        // Prefer breaking right after punctuation or whitespace
        bool natural = is_preferred_break_after(glyphs[split - 1].cp);
        float score = balance - (natural ? font_px * 3.0f : 0.0f);
        if (score < best_score) {
            best_score = score;
            best_split = split;
        }
    }

    if (best_split == 0) {
        // Cannot fit in <= 2 lines without truncating -> caller falls back entire line to Bar
        res.fits = false;
        return res;
    }

    std::string l1 = slice_trimmed(utf8, glyphs, 0, best_split);
    std::string l2 = slice_trimmed(utf8, glyphs, best_split, glyphs.size());
    if (l1.empty() || l2.empty()) {
        res.fits = false;
        return res;
    }
    float w1 = sum_width(glyphs, 0, best_split);
    float w2 = sum_width(glyphs, best_split, glyphs.size());
    res.fits = true;
    res.two_lines = true;
    res.text = l1 + "\n" + l2;
    res.est_w = std::max(w1, w2);
    res.est_h = line_h * 2.08f;
    return res;
}

bool HeadGimbal3D::update(float raw_x, float raw_y, float raw_z, float dt_ms,
                          float& out_x, float& out_y, float& out_z) noexcept {
    if (!is_finite_f(raw_x) || !is_finite_f(raw_y) || !is_finite_f(raw_z)) {
        return false;
    }
    if (!initialized_) {
        ax_ = raw_x;
        ay_ = raw_y;
        az_ = raw_z;
        moving_xy_ = false;
        moving_z_ = false;
        initialized_ = true;
        out_x = ax_;
        out_y = ay_;
        out_z = az_;
        return true;
    }

    const float dx = raw_x - ax_;
    const float dy = raw_y - ay_;
    const float dz = raw_z - az_;
    const float d_xy = std::hypot(dx, dy);
    const float d_3d = std::sqrt(dx * dx + dy * dy + dz * dz);

    // Teleport / vehicle enter / huge jump -> snap cleanly
    if (d_3d >= kSnapDistM) {
        ax_ = raw_x;
        ay_ = raw_y;
        az_ = raw_z;
        moving_xy_ = false;
        moving_z_ = false;
        out_x = ax_;
        out_y = ay_;
        out_z = az_;
        return true;
    }

    const float dt = std::clamp(is_finite_f(dt_ms) ? dt_ms : 16.0f, 1.0f, 120.0f);

    // Horizontal XY Schmitt-trigger gimbal: frozen inside 16cm deadzone, silky follow once walking
    if (!moving_xy_) {
        if (d_xy > kDeadRadiusXY) moving_xy_ = true;
    }
    if (moving_xy_) {
        const float k_xy = 1.0f - std::exp(-dt / kTauXYMs);
        ax_ += dx * k_xy;
        ay_ += dy * k_xy;
        if (std::hypot(raw_x - ax_, raw_y - ay_) <= kSettleRadiusXY) {
            moving_xy_ = false;
        }
    }

    // Vertical Z Schmitt-trigger gimbal: absorbs talking nods + walking step-bob; glides on sit/stand/stairs
    if (!moving_z_) {
        if (std::fabs(dz) > kDeadZ) moving_z_ = true;
    }
    if (moving_z_) {
        const float k_z = 1.0f - std::exp(-dt / kTauZMs);
        az_ += dz * k_z;
        if (std::fabs(raw_z - az_) <= kSettleZ) {
            moving_z_ = false;
        }
    }

    out_x = ax_;
    out_y = ay_;
    out_z = az_;
    return true;
}

bool ScreenStabilizer1Euro::update(float raw_x, float raw_y, float dt_ms, float stage_h,
                                   float& out_x, float& out_y) noexcept {
    if (!is_finite_f(raw_x) || !is_finite_f(raw_y) || !is_finite_f(stage_h) || stage_h <= 100.0f) {
        return false;
    }
    if (!initialized_) {
        prev_raw_x_ = raw_x;
        prev_raw_y_ = raw_y;
        edx_ = edy_ = 0.0f;
        fx_ = raw_x;
        fy_ = raw_y;
        locked_ = true;
        initialized_ = true;
        out_x = fx_;
        out_y = fy_;
        return true;
    }

    const float dt_s = std::clamp((is_finite_f(dt_ms) ? dt_ms : 16.0f) * 0.001f, 0.004f, 0.120f);
    const float ui_scale = stage_h / 2160.0f;
    const float lock_r = kIdleLockPx4K * ui_scale;
    const float relock_r = kIdleRelock4K * ui_scale;

    auto calc_alpha = [](float cutoff_hz, float dt) noexcept -> float {
        constexpr float kTwoPi = 6.28318530718f;
        const float tau = 1.0f / (kTwoPi * cutoff_hz);
        return 1.0f / (1.0f + tau / dt);
    };

    // Velocity estimate smoothed at 1.0 Hz (oscillating 2Hz walking camera-bob cancels out!)
    const float vx = (raw_x - prev_raw_x_) / dt_s;
    const float vy = (raw_y - prev_raw_y_) / dt_s;
    prev_raw_x_ = raw_x;
    prev_raw_y_ = raw_y;

    const float a_d = calc_alpha(kDerivCutoff, dt_s);
    edx_ += a_d * (vx - edx_);
    edy_ += a_d * (vy - edy_);

    const float err = std::hypot(raw_x - fx_, raw_y - fy_);
    if (locked_) {
        if (err <= lock_r) {
            out_x = fx_;
            out_y = fy_;
            return true;
        }
        locked_ = false;
    }

    const float speed_norm = std::hypot(edx_, edy_) / stage_h;
    const float speed_excess = std::max(0.0f, speed_norm - kVelDeadband);
    const float cutoff = kMinCutoffHz + kBetaNorm * speed_excess;
    const float a_x = calc_alpha(cutoff, dt_s);
    fx_ += a_x * (raw_x - fx_);
    fy_ += a_x * (raw_y - fy_);

    if (std::hypot(raw_x - fx_, raw_y - fy_) <= relock_r && speed_norm < 0.015f) {
        fx_ = raw_x;
        fy_ = raw_y;
        locked_ = true;
    }

    out_x = fx_;
    out_y = fy_;
    return true;
}

void PlacementEngine::reset() {
    session_id_ = 0;
    last_now_ms_ = 0;
    has_clock_ = false;
    was_paused_ = false;
    pause_started_ms_ = 0;
    last_stage_w_ = 0.0f;
    last_stage_h_ = 0.0f;
    clear_all_slots();
    sticky_bar_cues_.clear();
    rejected_head_cues_.clear();
    story_skipped_cues_.clear();
}

int PlacementEngine::active_head_slots() const noexcept {
    int n = 0;
    for (const auto& s : slots_) {
        if (s.occupied) ++n;
    }
    return n;
}

int PlacementEngine::find_slot_by_cue(const CueKey& key) const noexcept {
    for (int i = 0; i < 2; ++i) {
        if (slots_[i].occupied && slots_[i].key == key) return i;
    }
    return -1;
}

int PlacementEngine::find_free_slot(int max_slots) const noexcept {
    int cap = std::clamp(max_slots, 1, 2);
    for (int i = 0; i < cap; ++i) {
        if (!slots_[i].occupied) return i;
    }
    return -1;
}

void PlacementEngine::clear_slot(int idx) noexcept {
    if (idx < 0 || idx >= 2) return;
    slots_[idx] = HeadSlotState{};
}

void PlacementEngine::clear_all_slots() noexcept {
    clear_slot(0);
    clear_slot(1);
}

void PlacementEngine::shift_timers_for_pause(uint64_t delta_ms) noexcept {
    if (delta_ms == 0) return;
    for (auto& s : slots_) {
        if (!s.occupied) continue;
        if (s.entered_ms != 0) s.entered_ms += delta_ms;
        if (s.occluded_since_ms != 0) s.occluded_since_ms += delta_ms;
        if (s.offscreen_since_ms != 0) s.offscreen_since_ms += delta_ms;
        if (s.smooth.last_observed_ms != 0) s.smooth.last_observed_ms += delta_ms;
    }
}

void PlacementEngine::prune_stale_sets(const std::vector<NpcCandidate>& cands) {
    if (sticky_bar_cues_.empty() && rejected_head_cues_.empty() && story_skipped_cues_.empty()) return;
    std::unordered_set<CueKey, CueKeyHash> present;
    present.reserve(cands.size());
    for (const auto& c : cands) present.insert(c.key);

    auto prune_set = [&](auto& st) {
        for (auto it = st.begin(); it != st.end();) {
            if (present.find(*it) == present.end()) it = st.erase(it);
            else ++it;
        }
    };
    prune_set(sticky_bar_cues_);
    prune_set(rejected_head_cues_);
    prune_set(story_skipped_cues_);
}

bool PlacementEngine::sample_finite_and_valid(const HeadSample& s, uint64_t now_ms) noexcept {
    if (!is_finite_f(s.x) || !is_finite_f(s.y) || !is_finite_f(s.distance_m)) return false;
    if (s.distance_m < 0.0f) return false;
    if (s.observed_ms > now_ms) return false; // future timestamp invalid
    if (now_ms - s.observed_ms > kSampleStaleMs) return false;
    return true;
}

float PlacementEngine::compute_distance_scale(float dist_m, float max_dist_m, float scale_pct,
                                              float ui_scale, float& out_font_px) noexcept {
    // 5m or closer = 1.0, linearly down to 0.80 at max_dist_m (clamped)
    float t = 0.0f;
    if (max_dist_m > 5.0f && dist_m > 5.0f) {
        t = std::clamp((dist_m - 5.0f) / (max_dist_m - 5.0f), 0.0f, 1.0f);
    }
    float dist_scale = 1.0f - 0.20f * t;
    float total_scale = dist_scale * (scale_pct * 0.01f);
    out_font_px = kBaseFontPx4K * ui_scale * total_scale;
    return total_scale;
}

float PlacementEngine::compute_distance_alpha(float dist_m, float max_dist_m) noexcept {
    float fade_start = max_dist_m * 0.80f;
    if (dist_m <= fade_start || max_dist_m <= fade_start) return 1.0f;
    float t = std::clamp((dist_m - fade_start) / (max_dist_m - fade_start), 0.0f, 1.0f);
    return 1.0f - 0.30f * t; // 100% -> 70% over last 20% of distance
}

void PlacementEngine::update_smooth(SmoothPoint& sp, float raw_x, float raw_y, uint64_t observed_ms,
                                    float font_px, float deadzone_px, uint32_t tau_ms) noexcept {
    if (!sp.has_pos) {
        sp.has_pos = true;
        sp.last_observed_ms = observed_ms;
        sp.x = raw_x;
        sp.y = raw_y;
        return;
    }
    // Duplicate observation timestamp must NOT accumulate smoothing
    if (observed_ms <= sp.last_observed_ms) {
        return;
    }
    const float dx = raw_x - sp.x;
    const float dy = raw_y - sp.y;
    const float dist = std::hypot(dx, dy);
    const uint64_t dt_ms = observed_ms - sp.last_observed_ms;
    sp.last_observed_ms = observed_ms;

    if (dist <= deadzone_px) {
        return; // inside micro-jitter deadzone
    }
    if (tau_ms == 0u || dist > font_px) {
        // Zero smoothing or fast camera pan lag > 1 font_px -> snap directly!
        sp.x = raw_x;
        sp.y = raw_y;
        return;
    }
    float k = 1.0f - std::exp(-static_cast<float>(dt_ms) / static_cast<float>(tau_ms));
    sp.x += dx * k;
    sp.y += dy * k;
}

std::vector<Rect> PlacementEngine::build_forbidden_rects(const FrameInput& in, float ui_scale) {
    std::vector<Rect> out;
    const float pad = kObstaclePadPx4K * ui_scale;
    const float sw = in.viewport.stage_w;
    const float sh = in.viewport.stage_h;

    // 1. Center crosshair safe zone: 10% W x 12% H around viewport center
    const float cw = sw * 0.10f;
    const float ch = sh * 0.12f;
    out.push_back({(sw - cw) * 0.5f, (sh - ch) * 0.5f, cw, ch});

    // 2. Bottom native subtitle bar protection: bottom 14% of viewport
    const float bh = sh * 0.14f;
    out.push_back({0.0f, sh - bh, sw, bh});

    // 3. External visible HUD obstacles (lyrics, police cards, menu, etc.), each padded by 12px * ui_scale
    for (const auto& r : in.obstacles) {
        if (r.valid()) out.push_back(r.expanded(pad));
    }
    return out;
}

bool PlacementEngine::place_box(float anchor_x, float anchor_y, float box_w, float box_h, float font_px,
                                float ui_scale, const Rect& safe_rect, const std::vector<Rect>& forbidden,
                                const std::vector<Rect>& placed_boxes,
                                const std::vector<float>& other_anchor_xs,
                                Rect& out_box) {
    const float head_gap = kHeadGapPx4K * ui_scale;
    const float max_shift_x = kMaxHorizShiftPx4K * ui_scale;
    const float pad = kObstaclePadPx4K * ui_scale;

    // Rule 2: horizontal offset from own anchor must NOT exceed 1/3 of horizontal distance to nearest other speaker
    float allowed_shift_x = max_shift_x;
    for (float ox : other_anchor_xs) {
        float sep = std::fabs(anchor_x - ox);
        if (sep < font_px) {
            return false; // Rule 3: anchors closer than one font height -> ambiguous overlap
        }
        allowed_shift_x = std::min(allowed_shift_x, sep / 3.0f);
    }

    const float base_x = anchor_x - box_w * 0.5f;
    const float base_y = anchor_y - head_gap - box_h;

    // Candidate offsets: center directly above head first, then lift +0.5 line, +1.0 line, then small horiz shifts
    const float dy_steps[3] = {0.0f, -font_px * 0.65f, -font_px * 1.30f};
    const float dx_fracs[5] = {0.0f, -0.5f, 0.5f, -1.0f, 1.0f};

    for (float dy : dy_steps) {
        for (float df : dx_fracs) {
            float dx = df * allowed_shift_x;
            if (df != 0.0f && allowed_shift_x < 4.0f * ui_scale) continue;
            Rect cand{base_x + dx, base_y + dy, box_w, box_h};
            if (!cand.inside(safe_rect)) continue;

            bool blocked = false;
            for (const auto& f : forbidden) {
                if (cand.intersects(f)) { blocked = true; break; }
            }
            if (blocked) continue;

            for (const auto& pb : placed_boxes) {
                if (cand.intersects(pb.expanded(pad))) { blocked = true; break; }
            }
            if (blocked) continue;

            out_box = cand;
            return true;
        }
    }
    return false;
}

bool PlacementEngine::reposition_head_fast(float anchor_x, float anchor_y, float dist_m,
                                           float max_dist_m, float box_w, float box_h, float font_px,
                                           const StageViewport& vp, const std::vector<Rect>& obstacles,
                                           Rect& out_box, float& out_alpha,
                                           const std::vector<Rect>& placed_boxes,
                                           const std::vector<float>& other_anchor_xs) {
    if (!is_finite_f(anchor_x) || !is_finite_f(anchor_y) || !is_finite_f(dist_m) || dist_m < 0.0f) {
        return false;
    }
    FrameInput tmp{};
    tmp.viewport = vp;
    tmp.obstacles = obstacles;
    const float ui_scale = vp.ui_scale();
    const auto forbidden = build_forbidden_rects(tmp, ui_scale);
    if (!place_box(anchor_x, anchor_y, box_w, box_h, font_px, ui_scale, vp.safe_rect,
                   forbidden, placed_boxes, other_anchor_xs, out_box)) {
        return false;
    }
    out_alpha = compute_distance_alpha(dist_m, max_dist_m);
    return true;
}

std::vector<Decision> PlacementEngine::update(const FrameInput& in, const PlacementConfig& raw_cfg) {
    PlacementConfig cfg = raw_cfg;
    cfg.clamp();

    std::vector<Decision> out;

    // 1. Session change or clock regression -> full reset (reject stale history/data)
    bool session_changed = (has_clock_ && in.session_id != session_id_);
    bool clock_regressed = (has_clock_ && in.now_ms < last_now_ms_);
    if (!has_clock_ || session_changed || clock_regressed) {
        reset();
        session_id_ = in.session_id;
        last_now_ms_ = in.now_ms;
        has_clock_ = true;
    }

    // 2. Stage resolution change -> reset smoothing history so coords don't glide across scale jump
    if (in.viewport.stage_w != last_stage_w_ || in.viewport.stage_h != last_stage_h_) {
        for (auto& s : slots_) s.smooth = SmoothPoint{};
        last_stage_w_ = in.viewport.stage_w;
        last_stage_h_ = in.viewport.stage_h;
    }

    // 3. Pause freeze: freeze grace timers & progress; re-verify visibility on resume
    if (in.paused) {
        if (!was_paused_) {
            was_paused_ = true;
            pause_started_ms_ = in.now_ms;
        }
        last_now_ms_ = in.now_ms;
        for (const auto& c : in.candidates) {
            Decision d{};
            d.key = c.key;
            d.remaining_ms = c.remaining_ms;
            d.route = Route::Hidden;
            d.reason = Reason::PausedFreeze;
            out.push_back(std::move(d));
        }
        return out;
    }
    if (was_paused_) {
        uint64_t paused_dur = (in.now_ms >= pause_started_ms_) ? (in.now_ms - pause_started_ms_) : 0ULL;
        shift_timers_for_pause(paused_dur);
        for (auto& s : slots_) {
            if (s.occupied) s.was_paused = true;
        }
        was_paused_ = false;
    }

    last_now_ms_ = in.now_ms;

    // Prune tracking sets for cues that have ended
    prune_stale_sets(in.candidates);

    // Clear any occupied head slot whose cue is no longer present or no longer audible
    for (int i = 0; i < 2; ++i) {
        if (!slots_[i].occupied) continue;
        bool still_alive = false;
        for (const auto& c : in.candidates) {
            if (c.key == slots_[i].key && c.audible && c.remaining_ms > 0u) {
                still_alive = true;
                break;
            }
        }
        if (!still_alive) clear_slot(i);
    }

    // 4. Global gates: disabled, max_lines==0, menu open, or story preemption
    if (!in.enabled || cfg.max_lines <= 0) {
        clear_all_slots();
        for (const auto& c : in.candidates) {
            Decision d{};
            d.key = c.key;
            d.remaining_ms = c.remaining_ms;
            d.route = Route::Hidden;
            d.reason = Reason::Disabled;
            out.push_back(std::move(d));
        }
        return out;
    }

    if (in.story_active || in.story_cooldown) {
        clear_all_slots();
        if (!in.allow_bar_during_story) {
            for (const auto& c : in.candidates) {
                if (in.story_active) {
                    story_skipped_cues_.insert(c.key);
                }
                Decision d{};
                d.key = c.key;
                d.remaining_ms = c.remaining_ms;
                d.route = Route::Hidden;
                d.reason = in.story_active ? Reason::StoryPreempt : Reason::StoryCooldown;
                out.push_back(std::move(d));
            }
            return out;
        }
        // Standalone independent bar mode: hide overhead bubbles during story, while falling back
        // eligible audible NPC cues to Bar (up to max_lines) without skipping them.
        std::unordered_set<CueKey, CueKeyHash> seen_story_keys;
        int bar_used = 0;
        for (const auto& c : in.candidates) {
            if (!seen_story_keys.insert(c.key).second) continue;
            Decision d{};
            d.key = c.key;
            d.remaining_ms = c.remaining_ms;
            if (story_skipped_cues_.count(c.key)) {
                d.route = Route::Hidden;
                d.reason = Reason::StorySkipped;
            } else if (!c.audible || c.remaining_ms == 0u) {
                d.route = Route::Hidden;
                d.reason = Reason::NotAudible;
            } else if (bar_used < cfg.max_lines) {
                d.route = Route::Bar;
                d.reason = (cfg.mode == PlacementMode::Bar) ? Reason::ModeBar : Reason::BarDirect;
                sticky_bar_cues_.insert(c.key);
                ++bar_used;
            } else {
                d.route = Route::Hidden;
                d.reason = Reason::CapacityLimit;
            }
            out.push_back(std::move(d));
        }
        return out;
    }

    if (in.menu_open) {
        clear_all_slots();
        for (const auto& c : in.candidates) {
            Decision d{};
            d.key = c.key;
            d.remaining_ms = c.remaining_ms;
            d.route = Route::Hidden;
            d.reason = Reason::MenuOpen;
            out.push_back(std::move(d));
        }
        return out;
    }

    // Deduplicate candidate list by CueKey (enforce uniqueness invariant!)
    std::vector<const NpcCandidate*> unique_cands;
    unique_cands.reserve(in.candidates.size());
    std::unordered_set<CueKey, CueKeyHash> seen_keys;
    for (const auto& c : in.candidates) {
        if (seen_keys.insert(c.key).second) {
            unique_cands.push_back(&c);
        }
    }

    // Record render rejections immediately
    for (const auto* cp : unique_cands) {
        if (cp->render_rejected) {
            rejected_head_cues_.insert(cp->key);
            int si = find_slot_by_cue(cp->key);
            if (si >= 0) clear_slot(si);
        }
    }

    // Pure Bar mode -> bypass all spatial/head logic cleanly
    if (cfg.mode == PlacementMode::Bar) {
        clear_all_slots();
        int bar_used = 0;
        for (const auto* cp : unique_cands) {
            const auto& c = *cp;
            Decision d{};
            d.key = c.key;
            d.remaining_ms = c.remaining_ms;
            if (story_skipped_cues_.count(c.key)) {
                d.route = Route::Hidden;
                d.reason = Reason::StorySkipped;
            } else if (!c.audible || c.remaining_ms == 0u) {
                d.route = Route::Hidden;
                d.reason = Reason::NotAudible;
            } else if (bar_used < cfg.max_lines) {
                d.route = Route::Bar;
                d.reason = Reason::ModeBar;
                ++bar_used;
            } else {
                d.route = Route::Hidden;
                d.reason = Reason::CapacityLimit;
            }
            out.push_back(std::move(d));
        }
        return out;
    }

    // Hybrid mode: resolve complete layout before committing decisions
    const float ui_scale = in.viewport.ui_scale();
    const float deadzone_px = in.viewport.stage_h * kDeadzoneRatioH;
    const float min_readable_px = kMinReadableFontPx4K * ui_scale;
    const float max_box_w = kMaxBoxWidthPx4K * ui_scale;
    const auto forbidden = build_forbidden_rects(in, ui_scale);

    const int effective_head_cap = std::min(cfg.max_head_slots, cfg.max_lines);
    if (effective_head_cap < 2 && slots_[1].occupied) {
        clear_slot(1);
    }

    // Pre-allocate Decisions in candidate order
    out.resize(unique_cands.size());
    std::vector<bool> decided(unique_cands.size(), false);
    std::vector<Rect> placed_boxes;
    int total_shown = 0;
    int head_shown = 0;

    // Collect known valid anchor Xs across audible verified candidates for mutual-separation checks
    auto gather_other_anchors = [&](size_t self_idx, float self_x) {
        std::vector<float> xs;
        for (size_t j = 0; j < unique_cands.size(); ++j) {
            if (j == self_idx) continue;
            const auto& o = *unique_cands[j];
            if (!o.audible || o.remaining_ms == 0u || !o.has_head_sample) continue;
            if (!o.sample.verified || !o.sample.projected) continue;
            if (!sample_finite_and_valid(o.sample, in.now_ms)) continue;
            if (o.sample.visibility == Visibility::Offscreen) continue;
            (void)self_x;
            xs.push_back(o.sample.x);
        }
        return xs;
    };

    auto finish_fallback = [&](Decision& d, const NpcCandidate& c, Reason fb_reason, bool from_head) {
        sticky_bar_cues_.insert(c.key);
        if (from_head && c.remaining_ms < kMinRemainForBarFallbackMs) {
            d.route = Route::Hidden;
            d.reason = Reason::TooShortForBarFallback;
            return;
        }
        if (total_shown < cfg.max_lines) {
            d.route = Route::Bar;
            d.reason = fb_reason;
            ++total_shown;
        } else {
            d.route = Route::Hidden;
            d.reason = Reason::CapacityLimit;
        }
    };

    // Pass 1: Evaluate already-active Head slots FIRST so stable speakers keep their slot & never swap history!
    for (int slot_idx = 0; slot_idx < effective_head_cap; ++slot_idx) {
        if (!slots_[slot_idx].occupied) continue;
        size_t ci = unique_cands.size();
        for (size_t i = 0; i < unique_cands.size(); ++i) {
            if (unique_cands[i]->key == slots_[slot_idx].key) { ci = i; break; }
        }
        if (ci == unique_cands.size()) {
            clear_slot(slot_idx);
            continue;
        }

        const auto& c = *unique_cands[ci];
        auto& d = out[ci];
        d.key = c.key;
        d.remaining_ms = c.remaining_ms;
        decided[ci] = true;

        if (story_skipped_cues_.count(c.key)) {
            clear_slot(slot_idx);
            d.route = Route::Hidden;
            d.reason = Reason::StorySkipped;
            continue;
        }
        if (!c.audible || c.remaining_ms == 0u) {
            clear_slot(slot_idx);
            d.route = Route::Hidden;
            d.reason = Reason::NotAudible;
            continue;
        }
        if (c.render_rejected || rejected_head_cues_.count(c.key)) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::RenderRejected, true);
            continue;
        }
        if (in.player_busy_bar_only) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::PlayerBusyBarOnly, true);
            continue;
        }
        if (!c.has_head_sample || !c.sample.verified) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::UnverifiedSpeaker, true);
            continue;
        }

        auto& st = slots_[slot_idx];
        const auto& smp = c.sample;

        // Identity / generation verification: NEVER transfer cue to a different actor or generation!
        if (!smp.actor.valid() || smp.actor != st.actor) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::ActorChangedFallback, true);
            continue;
        }

        // Sample sanity & freshness (>100ms stale -> invalid)
        if (!is_finite_f(smp.x) || !is_finite_f(smp.y) || !is_finite_f(smp.distance_m) ||
            smp.distance_m < 0.0f || smp.observed_ms > in.now_ms) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::InvalidData, true);
            continue;
        }
        if (in.now_ms - smp.observed_ms > kSampleStaleMs) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::StaleSample, true);
            continue;
        }

        // Distance exit hysteresis: D + 1m
        if (smp.distance_m > cfg.head_distance_m + 1.0f) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::TooFar, true);
            continue;
        }

        // Handle Offscreen / !projected: stop drawing immediately, hold up to 120ms before Bar fallback
        if (!smp.projected || smp.visibility == Visibility::Offscreen) {
            st.occluded_since_ms = 0;
            if (st.offscreen_since_ms == 0) st.offscreen_since_ms = in.now_ms;
            if (in.now_ms - st.offscreen_since_ms >= kOffscreenGraceMs) {
                clear_slot(slot_idx);
                finish_fallback(d, c, Reason::OffscreenFallback, true);
            } else {
                // Pending hidden hold (no edge clamping, no Bar duplicate!)
                d.route = Route::Hidden;
                d.reason = Reason::OffscreenGrace;
                d.actor = st.actor;
                // Reserve capacity slot so another cue doesn't hijack the pending slot during 120ms whip-pan
                ++total_shown;
                ++head_shown;
            }
            continue;
        }
        st.offscreen_since_ms = 0;

        // Handle Unknown visibility
        Visibility eff_vis = smp.visibility;
        if (eff_vis == Visibility::Unknown) {
            if (cfg.allow_unknown_visibility) {
                eff_vis = Visibility::Clear;
            } else {
                clear_slot(slot_idx);
                finish_fallback(d, c, Reason::VisibilityUnknown, true);
                continue;
            }
        }

        // Handle Occlusion grace (up to 300ms while actor & projection remain valid)
        float occ_alpha_mul = 1.0f;
        Reason keep_reason = Reason::HeadKept;
        if (eff_vis == Visibility::Blocked) {
            if (st.was_paused) {
                // Resumed from pause into blocked state -> re-verify failed, fall back immediately
                clear_slot(slot_idx);
                finish_fallback(d, c, Reason::OccludedFallback, true);
                continue;
            }
            if (st.occluded_since_ms == 0) st.occluded_since_ms = in.now_ms;
            uint64_t occ_elapsed = in.now_ms - st.occluded_since_ms;
            if (occ_elapsed >= kOccludedGraceMs) {
                clear_slot(slot_idx);
                finish_fallback(d, c, Reason::OccludedFallback, true);
                continue;
            }
            float t = static_cast<float>(occ_elapsed) / static_cast<float>(kOccludedGraceMs);
            occ_alpha_mul = 1.0f - 0.45f * t; // gently dim during short occlusion
            keep_reason = Reason::OccludedGrace;
        } else {
            st.occluded_since_ms = 0;
        }
        st.was_paused = false;

        // Compute distance-scaled font, wrap, smooth anchor, and validate placement
        const float vis_dist_m = (smp.visual_distance_m > 0.0f && is_finite_f(smp.visual_distance_m))
                                     ? smp.visual_distance_m
                                     : smp.distance_m;
        float font_px = kBaseFontPx4K * ui_scale;
        float sc = compute_distance_scale(vis_dist_m, cfg.head_distance_m,
                                          static_cast<float>(cfg.head_scale_pct), ui_scale, font_px);
        if (font_px < min_readable_px) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::FontBelowMinReadable, true);
            continue;
        }

        WrapResult wr = wrap_overhead_text(c.text, font_px, max_box_w);
        if (!wr.fits) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::TooLongOverTwoLines, true);
            continue;
        }
        float bw = (c.measured_w > 1.0f && c.measured_w <= max_box_w * 1.05f) ? c.measured_w : wr.est_w;
        float bh = (c.measured_h > 1.0f) ? c.measured_h : wr.est_h;

        std::string wrapped_sub;
        if (!c.sub_text.empty()) {
            const float sub_font_px = std::max(18.0f * ui_scale, std::round(font_px * 0.72f));
            WrapResult sub_wr = wrap_overhead_text(c.sub_text, sub_font_px, max_box_w * 1.15f);
            if (!sub_wr.fits) {
                clear_slot(slot_idx);
                finish_fallback(d, c, Reason::TooLongOverTwoLines, true);
                continue;
            }
            bw = std::max(bw, sub_wr.est_w);
            bh += sub_wr.est_h + 4.0f * ui_scale;
            wrapped_sub = std::move(sub_wr.text);
        }

        update_smooth(st.smooth, smp.x, smp.y, smp.observed_ms, font_px, deadzone_px, cfg.smooth_tau_ms);

        // First active slot keeps stability; check forbidden zones & already-placed boxes
        auto other_xs = gather_other_anchors(ci, st.smooth.x);
        // For an already-active slot, only enforce mutual separation against OTHER placed head slots
        // (Wait: if two actors are crossing, the FIRST slot keeps Head and the SECOND slot backs off!)
        std::vector<float> placed_anchor_xs;
        for (int p = 0; p < slot_idx; ++p) {
            if (slots_[p].occupied && slots_[p].offscreen_since_ms == 0) {
                placed_anchor_xs.push_back(slots_[p].last_anchor_x);
            }
        }
        (void)other_xs;

        Rect box{};
        if (!place_box(st.smooth.x, st.smooth.y, bw, bh, font_px, ui_scale,
                       in.viewport.safe_rect, forbidden, placed_boxes, placed_anchor_xs, box)) {
            clear_slot(slot_idx);
            finish_fallback(d, c, Reason::LayoutConflictFallback, true);
            continue;
        }

        // Fade-in (80ms) on initial entry only; fade-out (100ms) near cue end; never replay fade-in on occlusion recover
        float alpha = compute_distance_alpha(vis_dist_m, cfg.head_distance_m) * occ_alpha_mul;
        if (in.now_ms >= st.entered_ms && (in.now_ms - st.entered_ms) < kFadeInMs) {
            alpha *= static_cast<float>(in.now_ms - st.entered_ms) / static_cast<float>(kFadeInMs);
            alpha = std::max(alpha, 0.15f);
        }
        if (c.remaining_ms < kFadeOutMs) {
            alpha *= static_cast<float>(c.remaining_ms) / static_cast<float>(kFadeOutMs);
        }

        st.last_box = box;
        st.last_anchor_x = st.smooth.x;
        st.last_anchor_y = st.smooth.y;
        st.last_distance_m = smp.distance_m;
        st.last_font_px = font_px;
        st.last_scale = sc;
        st.last_alpha = alpha;
        st.last_two_lines = wr.two_lines;
        st.last_wrapped = wr.text;

        d.actor = st.actor;
        d.head_slot = slot_idx;
        d.route = Route::Head;
        d.x = box.x;
        d.y = box.y;
        d.box_w = box.w;
        d.box_h = box.h;
        d.anchor_x = st.smooth.x;
        d.anchor_y = st.smooth.y;
        d.font_px = font_px;
        d.scale = sc;
        d.alpha = std::clamp(alpha, 0.0f, 1.0f);
        d.two_lines = wr.two_lines;
        d.wrapped_text = wr.text;
        d.wrapped_sub_text = wrapped_sub;
        d.reason = keep_reason;

        placed_boxes.push_back(box);
        ++total_shown;
        ++head_shown;
    }

    // Pass 2: Evaluate all remaining (new or Bar-sticky) candidates in arbitration order
    for (size_t ci = 0; ci < unique_cands.size(); ++ci) {
        if (decided[ci]) continue;
        const auto& c = *unique_cands[ci];
        auto& d = out[ci];
        d.key = c.key;
        d.remaining_ms = c.remaining_ms;
        decided[ci] = true;

        if (story_skipped_cues_.count(c.key)) {
            d.route = Route::Hidden;
            d.reason = Reason::StorySkipped;
            continue;
        }
        if (!c.audible || c.remaining_ms == 0u) {
            d.route = Route::Hidden;
            d.reason = Reason::NotAudible;
            continue;
        }
        if (total_shown >= cfg.max_lines) {
            d.route = Route::Hidden;
            d.reason = Reason::CapacityLimit;
            continue;
        }

        // Rule: once a cue is in Bar or render-rejected, keep Bar until end of cue (no re-promotion!)
        if (rejected_head_cues_.count(c.key)) {
            d.route = Route::Bar;
            d.reason = Reason::RenderRejected;
            ++total_shown;
            continue;
        }
        if (sticky_bar_cues_.count(c.key)) {
            d.route = Route::Bar;
            d.reason = Reason::BarStickyAfterFallback;
            ++total_shown;
            continue;
        }

        // Helper for immediate new-cue Bar routing (never waits for spatial data!)
        auto route_new_to_bar = [&](Reason r) {
            sticky_bar_cues_.insert(c.key);
            d.route = Route::Bar;
            d.reason = r;
            ++total_shown;
        };

        if (in.player_busy_bar_only) { route_new_to_bar(Reason::PlayerBusyBarOnly); continue; }
        if (head_shown >= effective_head_cap) { route_new_to_bar(Reason::CapacityLimit); continue; }
        if (c.remaining_ms < kMinRemainForHeadMs) { route_new_to_bar(Reason::TooShortForHead); continue; }
        if (!c.has_head_sample || !c.sample.verified || !c.sample.actor.valid()) {
            route_new_to_bar(Reason::UnverifiedSpeaker);
            continue;
        }

        const auto& smp = c.sample;
        if (!is_finite_f(smp.x) || !is_finite_f(smp.y) || !is_finite_f(smp.distance_m) ||
            smp.distance_m < 0.0f || smp.observed_ms > in.now_ms) {
            route_new_to_bar(Reason::InvalidData);
            continue;
        }
        if (in.now_ms - smp.observed_ms > kSampleStaleMs) {
            route_new_to_bar(Reason::StaleSample);
            continue;
        }
        if (!smp.projected || smp.visibility == Visibility::Offscreen) {
            route_new_to_bar(Reason::OffscreenFallback);
            continue;
        }
        if (smp.visibility == Visibility::Blocked) {
            route_new_to_bar(Reason::OccludedFallback);
            continue;
        }
        if (smp.visibility == Visibility::Unknown && !cfg.allow_unknown_visibility) {
            route_new_to_bar(Reason::VisibilityUnknown);
            continue;
        }
        if (smp.distance_m > cfg.head_distance_m) {
            route_new_to_bar(Reason::TooFar);
            continue;
        }

        const float vis_dist_m = (smp.visual_distance_m > 0.0f && is_finite_f(smp.visual_distance_m))
                                     ? smp.visual_distance_m
                                     : smp.distance_m;
        float font_px = kBaseFontPx4K * ui_scale;
        float sc = compute_distance_scale(vis_dist_m, cfg.head_distance_m,
                                          static_cast<float>(cfg.head_scale_pct), ui_scale, font_px);
        if (font_px < min_readable_px) {
            route_new_to_bar(Reason::FontBelowMinReadable);
            continue;
        }

        WrapResult wr = wrap_overhead_text(c.text, font_px, max_box_w);
        if (!wr.fits) {
            route_new_to_bar(Reason::TooLongOverTwoLines);
            continue;
        }
        float bw = (c.measured_w > 1.0f && c.measured_w <= max_box_w * 1.05f) ? c.measured_w : wr.est_w;
        float bh = (c.measured_h > 1.0f) ? c.measured_h : wr.est_h;

        std::string wrapped_sub;
        if (!c.sub_text.empty()) {
            const float sub_font_px = std::max(18.0f * ui_scale, std::round(font_px * 0.72f));
            WrapResult sub_wr = wrap_overhead_text(c.sub_text, sub_font_px, max_box_w * 1.15f);
            if (!sub_wr.fits) {
                route_new_to_bar(Reason::TooLongOverTwoLines);
                continue;
            }
            bw = std::max(bw, sub_wr.est_w);
            bh += sub_wr.est_h + 4.0f * ui_scale;
            wrapped_sub = std::move(sub_wr.text);
        }

        // Check mutual separation against any already-placed head slot(s)
        std::vector<float> placed_anchor_xs;
        for (int p = 0; p < effective_head_cap; ++p) {
            if (slots_[p].occupied && slots_[p].offscreen_since_ms == 0) {
                placed_anchor_xs.push_back(slots_[p].last_anchor_x);
            }
        }
        Rect box{};
        if (!place_box(smp.x, smp.y, bw, bh, font_px, ui_scale,
                       in.viewport.safe_rect, forbidden, placed_boxes, placed_anchor_xs, box)) {
            route_new_to_bar(Reason::LayoutConflictFallback);
            continue;
        }

        int free_slot = find_free_slot(effective_head_cap);
        if (free_slot < 0) {
            route_new_to_bar(Reason::CapacityLimit);
            continue;
        }

        float alpha = compute_distance_alpha(vis_dist_m, cfg.head_distance_m);
        if (!cfg.reduced_motion && kFadeInMs > 0u) {
            alpha *= 0.25f; // initial frame of 80ms fade-in
        }

        auto& st = slots_[free_slot];
        st = HeadSlotState{};
        st.occupied = true;
        st.key = c.key;
        st.actor = smp.actor;
        st.entered_ms = in.now_ms;
        st.smooth = SmoothPoint{true, smp.observed_ms, smp.x, smp.y};
        st.last_box = box;
        st.last_anchor_x = smp.x;
        st.last_anchor_y = smp.y;
        st.last_distance_m = smp.distance_m;
        st.last_font_px = font_px;
        st.last_scale = sc;
        st.last_alpha = alpha;
        st.last_two_lines = wr.two_lines;
        st.last_wrapped = wr.text;

        d.actor = smp.actor;
        d.head_slot = free_slot;
        d.route = Route::Head;
        d.x = box.x;
        d.y = box.y;
        d.box_w = box.w;
        d.box_h = box.h;
        d.anchor_x = smp.x;
        d.anchor_y = smp.y;
        d.font_px = font_px;
        d.scale = sc;
        d.alpha = std::clamp(alpha, 0.0f, 1.0f);
        d.two_lines = wr.two_lines;
        d.wrapped_text = wr.text;
        d.wrapped_sub_text = wrapped_sub;
        d.reason = Reason::HeadShown;

        placed_boxes.push_back(box);
        ++total_shown;
        ++head_shown;
    }

    return out;
}

} // namespace vicehud::npc
