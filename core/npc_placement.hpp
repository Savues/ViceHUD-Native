#pragma once
// ViceHUD Native v0.11.0 — Platform-independent C++20 NPC Overhead Subtitle Placement & Anti-Flicker Engine
// Pure layout, identity verification, grace timers, forbidden-zone avoidance, and smoothing.
// Zero platform or game-memory dependencies; driven identically by desktop replay tests and PS5 runtime.

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vicehud::npc {

struct CueKey {
    uint64_t session = 0;
    uint64_t instance = 0;
    uint64_t cue = 0;

    bool operator==(const CueKey&) const = default;
};

struct CueKeyHash {
    size_t operator()(const CueKey& k) const noexcept {
        uint64_t h = k.session * 0x9e3779b97f4a7c15ULL;
        h ^= k.instance + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        h ^= k.cue + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return static_cast<size_t>(h);
    }
};

struct ActorKey {
    uint64_t id = 0;
    uint64_t generation = 0;

    bool valid() const noexcept { return id != 0 || generation != 0; }
    bool operator==(const ActorKey&) const = default;
};

enum class Visibility : uint8_t {
    Unknown = 0,
    Clear,
    Blocked,
    Offscreen,
};

enum class Route : uint8_t {
    Hidden = 0,
    Bar,
    Head,
};

enum class PlacementMode : uint8_t {
    Bar = 0,
    Hybrid = 1,
};

enum class Reason : uint8_t {
    None = 0,
    Disabled,
    ModeBar,
    StoryPreempt,
    StoryCooldown,
    StorySkipped,
    PausedFreeze,
    MenuOpen,
    PlayerBusyBarOnly,
    SessionReset,
    NotAudible,
    RenderRejected,
    UnverifiedSpeaker,
    InvalidData,
    StaleSample,
    TooFar,
    TooShortForHead,
    TooShortForBarFallback,
    TooLongOverTwoLines,
    FontBelowMinReadable,
    VisibilityUnknown,
    OccludedGrace,
    OccludedFallback,
    OffscreenGrace,
    OffscreenFallback,
    ActorChangedFallback,
    LayoutConflictFallback,
    CapacityLimit,
    BarStickyAfterFallback,
    BarDirect,
    HeadShown,
    HeadKept,
};

const char* reason_name(Reason r) noexcept;
const char* route_name(Route r) noexcept;

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool valid() const noexcept;
    float right() const noexcept { return x + w; }
    float bottom() const noexcept { return y + h; }
    Rect expanded(float pad) const noexcept { return {x - pad, y - pad, w + 2.0f * pad, h + 2.0f * pad}; }
    bool intersects(const Rect& o) const noexcept {
        return x < o.right() && right() > o.x && y < o.bottom() && bottom() > o.y;
    }
    bool inside(const Rect& bounds) const noexcept {
        return x >= bounds.x && y >= bounds.y && right() <= bounds.right() && bottom() <= bounds.bottom();
    }
};

struct StageViewport {
    float stage_w = 3840.0f;
    float stage_h = 2160.0f;
    Rect safe_rect{96.0f, 54.0f, 3648.0f, 2052.0f}; // default 2.5% TV safe margin

    float ui_scale() const noexcept { return stage_h / 2160.0f; }

    static StageViewport preset_2160p() noexcept {
        return {3840.0f, 2160.0f, {96.0f, 54.0f, 3648.0f, 2052.0f}};
    }
    static StageViewport preset_1080p() noexcept {
        return {1920.0f, 1080.0f, {48.0f, 27.0f, 1824.0f, 1026.0f}};
    }
};

struct HeadSample {
    CueKey key{};
    ActorKey actor{};
    uint64_t observed_ms = 0;
    uint64_t visibility_ms = 0; // if 0, defaults to observed_ms
    float x = 0.0f;             // projected head anchor X in stage coordinates
    float y = 0.0f;             // projected head anchor Y in stage coordinates
    float distance_m = 0.0f;    // trigger distance in meters (e.g., player-to-head)
    float visual_distance_m = 0.0f; // optional camera-to-head distance for font scale/fade (<=0 uses distance_m)
    bool verified = false;      // strict CPed <-> WavePool binding verified
    bool projected = false;     // in front of camera & valid 2D projection
    Visibility visibility = Visibility::Unknown;
};

struct NpcCandidate {
    CueKey key{};
    std::string text;           // pure localized subtitle line (no speaker prefix)
    std::string sub_text;       // optional secondary English line for bilingual overhead mode
    uint32_t remaining_ms = 0;  // remaining playback duration from audio clock
    float measured_w = 0.0f;    // optional measured text box width in stage px (0 = auto-estimate)
    float measured_h = 0.0f;    // optional measured text box height in stage px (0 = auto-estimate)
    bool audible = true;
    bool has_head_sample = false;
    HeadSample sample{};
    bool render_rejected = false; // feedback from renderer if drawing this cue failed
};

struct PlacementConfig {
    PlacementMode mode = PlacementMode::Bar;
    int max_lines = 1;                  // 0=off, 1=single (default), 2=up to two concurrent NPC lines
    int max_head_slots = 1;             // M1=1 (single overhead), M2=2
    float head_distance_m = 10.0f;      // enter threshold D (5..15m); exit threshold D+1m
    int head_scale_pct = 100;           // 80..140%
    uint32_t smooth_tau_ms = 50u;       // 0 / 50 / 100 ms exponential follow time constant
    bool reduced_motion = false;        // short fade only
    bool allow_unknown_visibility = false; // strict default false; M1 zero-hook PS5 probe mode may enable

    void clamp() noexcept;
};

struct FrameInput {
    uint64_t now_ms = 0;
    uint64_t session_id = 1;
    bool enabled = true;
    bool paused = false;
    bool story_active = false;
    bool story_cooldown = false; // temporary inter-line suppression without permanently skipping new cues
    bool allow_bar_during_story = false; // v0.13.0: standalone independent bar allows eligible NPCs to fall back to Bar while Head hides
    bool menu_open = false;
    bool player_busy_bar_only = false; // driving / aiming / combat when reliably known
    StageViewport viewport = StageViewport::preset_2160p();
    std::vector<Rect> obstacles;       // currently visible lyrics / police cards / menu rects in stage px
    std::vector<NpcCandidate> candidates; // already sorted by existing NPC arbitration priority
};

struct Decision {
    CueKey key{};
    ActorKey actor{};
    int head_slot = -1; // 0..1 when route == Route::Head
    Route route = Route::Hidden;
    float x = 0.0f;     // top-left X of text box in stage coordinates
    float y = 0.0f;     // top-left Y of text box in stage coordinates
    float box_w = 0.0f;
    float box_h = 0.0f;
    float anchor_x = 0.0f;
    float anchor_y = 0.0f;
    float font_px = 44.0f;
    float scale = 1.0f;
    float alpha = 1.0f;
    uint32_t remaining_ms = 0;
    bool two_lines = false;
    std::string wrapped_text;
    std::string wrapped_sub_text;
    Reason reason = Reason::None;
};

struct WrapResult {
    bool fits = false;
    bool two_lines = false;
    std::string text;
    float est_w = 0.0f;
    float est_h = 0.0f;
};

// Natural CJK 1-or-2-line wrapper (no orphan punctuation, returns fits=false if >2 lines so caller falls back to Bar).
WrapResult wrap_overhead_text(const std::string& utf8, float font_px, float max_width_px);

// 3D World-Space Gimbal Stabilizer (OIS/Ronin-style hysteresis deadzone BEFORE camera projection):
//   - Completely absorbs talking head-nods, gestures, breathing & walking stride-bob in 3D world space (0 px jitter)
//   - Smoothly follows real walking / sitting / standing transitions
//   - Leaves camera rotation 100% lag-free because projection runs live on the stabilized 3D world anchor!
class HeadGimbal3D {
public:
    static constexpr float kDeadRadiusXY   = 0.16f;   // 16 cm horizontal deadzone (standing sway/head-turn)
    static constexpr float kSettleRadiusXY = 0.035f;  // 3.5 cm re-lock threshold after walking stops
    static constexpr float kDeadZ          = 0.14f;   // 14 cm vertical deadzone (nods + walking step-bob)
    static constexpr float kSettleZ        = 0.03f;   // 3.0 cm vertical re-lock threshold
    static constexpr float kSnapDistM      = 1.20f;   // instant snap on teleport / vehicle enter
    static constexpr float kTauXYMs        = 135.0f;  // silky horizontal gimbal follow
    static constexpr float kTauZMs         = 160.0f;  // silky vertical sit/stand/stair follow

    void reset() noexcept {
        initialized_ = false;
        moving_xy_ = false;
        moving_z_ = false;
        ax_ = ay_ = az_ = 0.0f;
    }

    bool update(float raw_x, float raw_y, float raw_z, float dt_ms,
                float& out_x, float& out_y, float& out_z) noexcept;

private:
    bool initialized_ = false;
    bool moving_xy_ = false;
    bool moving_z_ = false;
    float ax_ = 0.0f;
    float ay_ = 0.0f;
    float az_ = 0.0f;
};

// 2D Adaptive EIS Stabilizer (1-Euro Filter + Idle Micro-Lock AFTER camera projection):
//   - Oscillating walking camera-bob (~2Hz) cancels in velocity estimator -> low cutoff (~1.1Hz) heavy EIS damping
//   - Sustained camera pan builds coherent velocity -> cutoff ramps smoothly up to 16Hz+ (crisp, zero snap/rubber-band)
//   - Standing still -> 5.5px Schmitt micro-lock freezes idle camera breathing completely
class ScreenStabilizer1Euro {
public:
    static constexpr float kMinCutoffHz  = 0.75f;  // silky EIS damping for slow/oscillating walking bob
    static constexpr float kBetaNorm     = 24.0f;  // velocity responsiveness above bob deadband (normalized by stage_h)
    static constexpr float kVelDeadband  = 0.045f; // sustained velocity threshold before ramping cutoff (~97px/s @ 4K)
    static constexpr float kDerivCutoff  = 0.55f;  // velocity smoothing (cancels 2Hz footstep oscillation!)
    static constexpr float kIdleLockPx4K = 5.5f;   // 4K idle micro-lock radius (0.25% H)
    static constexpr float kIdleRelock4K = 1.6f;   // 4K re-lock settle radius

    void reset() noexcept {
        initialized_ = false;
        locked_ = true;
        prev_raw_x_ = prev_raw_y_ = 0.0f;
        edx_ = edy_ = 0.0f;
        fx_ = fy_ = 0.0f;
    }

    bool update(float raw_x, float raw_y, float dt_ms, float stage_h,
                float& out_x, float& out_y) noexcept;

private:
    bool initialized_ = false;
    bool locked_ = true;
    float prev_raw_x_ = 0.0f;
    float prev_raw_y_ = 0.0f;
    float edx_ = 0.0f;
    float edy_ = 0.0f;
    float fx_ = 0.0f;
    float fy_ = 0.0f;
};

class PlacementEngine {
public:
    static constexpr uint32_t kMinRemainForHeadMs = 400u;
    static constexpr uint32_t kMinRemainForBarFallbackMs = 400u;
    static constexpr uint32_t kOccludedGraceMs = 300u;
    static constexpr uint32_t kOffscreenGraceMs = 120u;
    static constexpr uint32_t kSampleStaleMs = 100u;
    static constexpr uint32_t kFadeInMs = 80u;
    static constexpr uint32_t kFadeOutMs = 100u;
    static constexpr float kBaseFontPx4K = 44.0f;
    static constexpr float kMinReadableFontPx4K = 34.0f;
    static constexpr float kMaxBoxWidthPx4K = 720.0f;
    static constexpr float kHeadGapPx4K = 24.0f;
    static constexpr float kObstaclePadPx4K = 12.0f;
    static constexpr float kMaxHorizShiftPx4K = 48.0f;
    static constexpr float kDeadzoneRatioH = 0.0015f; // ~3.24px at 2160p

    void reset();
    void clear_story_skipped() noexcept { story_skipped_cues_.clear(); }
    std::vector<Decision> update(const FrameInput& in, const PlacementConfig& raw_cfg);

    // Expose active slot count for diagnostics / tests
    int active_head_slots() const noexcept;

    // Fast 60Hz position/alpha update helper for an already-approved Head cue (shares exact safe/forbidden/anti-overlap math)
    static bool reposition_head_fast(float anchor_x, float anchor_y, float dist_m,
                                     float max_dist_m, float box_w, float box_h, float font_px,
                                     const StageViewport& vp, const std::vector<Rect>& obstacles,
                                     Rect& out_box, float& out_alpha,
                                     const std::vector<Rect>& placed_boxes = {},
                                     const std::vector<float>& other_anchor_xs = {});

private:
    struct SmoothPoint {
        bool has_pos = false;
        uint64_t last_observed_ms = 0;
        float x = 0.0f;
        float y = 0.0f;
    };

    struct HeadSlotState {
        bool occupied = false;
        CueKey key{};
        ActorKey actor{};
        uint64_t entered_ms = 0;
        uint64_t occluded_since_ms = 0;
        uint64_t offscreen_since_ms = 0;
        bool was_paused = false;
        SmoothPoint smooth{};
        Rect last_box{};
        float last_anchor_x = 0.0f;
        float last_anchor_y = 0.0f;
        float last_distance_m = 0.0f;
        float last_font_px = 44.0f;
        float last_scale = 1.0f;
        float last_alpha = 1.0f;
        bool last_two_lines = false;
        std::string last_wrapped;
    };

    uint64_t session_id_ = 0;
    uint64_t last_now_ms_ = 0;
    bool has_clock_ = false;
    bool was_paused_ = false;
    uint64_t pause_started_ms_ = 0;
    float last_stage_w_ = 0.0f;
    float last_stage_h_ = 0.0f;

    HeadSlotState slots_[2]{};
    std::unordered_set<CueKey, CueKeyHash> sticky_bar_cues_;
    std::unordered_set<CueKey, CueKeyHash> rejected_head_cues_;
    std::unordered_set<CueKey, CueKeyHash> story_skipped_cues_;

    int find_slot_by_cue(const CueKey& key) const noexcept;
    int find_free_slot(int max_slots) const noexcept;
    void clear_slot(int idx) noexcept;
    void clear_all_slots() noexcept;
    void shift_timers_for_pause(uint64_t delta_ms) noexcept;
    void prune_stale_sets(const std::vector<NpcCandidate>& cands);

    static bool sample_finite_and_valid(const HeadSample& s, uint64_t now_ms) noexcept;
    static float compute_distance_scale(float dist_m, float max_dist_m, float scale_pct, float ui_scale, float& out_font_px) noexcept;
    static float compute_distance_alpha(float dist_m, float max_dist_m) noexcept;
    static void update_smooth(SmoothPoint& sp, float raw_x, float raw_y, uint64_t observed_ms,
                              float font_px, float deadzone_px, uint32_t tau_ms) noexcept;
    static std::vector<Rect> build_forbidden_rects(const FrameInput& in, float ui_scale);
    static bool place_box(float anchor_x, float anchor_y, float box_w, float box_h, float font_px,
                          float ui_scale, const Rect& safe_rect, const std::vector<Rect>& forbidden,
                          const std::vector<Rect>& placed_boxes,
                          const std::vector<float>& other_anchor_xs,
                          Rect& out_box);
};

} // namespace vicehud::npc
