#pragma once
// ViceHUD Native v0.13.0 — Platform-Independent Dialogue Config Policy, Story Gate,
// Text Resolution & Process Liveness Helpers.
// Shared identically by ps5/vice_config.h, ps5/native_menu.h, ps5/main.cpp, and desktop CTest.

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <string>

namespace vicehud_dialogue {

inline constexpr float kTopDefaultY             = 150.0f;  // Below top compass (4K logical coords)
inline constexpr float kBottomDefaultY          = 2100.0f; // Legacy bottom bar baseline (4K logical coords)
inline constexpr float kCustomMinY              = 120.0f;
inline constexpr float kCustomMaxY              = 2145.0f;
inline constexpr float kTopAnchorSplitY         = 1080.0f; // < 1080: top-anchored (down); >= 1080: bottom-anchored (up)
inline constexpr float kBottomStoryDangerTopY   = 1650.0f; // Bottom region where independent bar may overlap native story
inline constexpr float kLineGapMin              = 0.0f;
inline constexpr float kLineGapMax              = 25.0f;
inline constexpr float kLineGapDefault          = 12.0f;
inline constexpr float kBgAlphaMin              = 0.0f;
inline constexpr float kBgAlphaMax              = 0.85f;
inline constexpr float kBgAlphaDefault          = 0.55f;

enum class DialogueRenderer : uint8_t {
    Native = 0,
    Custom = 1,
};

enum class DialogueLangMode : uint8_t {
    Translated = 0,
    Original   = 1,
    Bilingual  = 2,
};

enum class DialoguePosPreset : uint8_t {
    Bottom = 0,
    Top    = 1,
    Custom = 2,
};

enum class DialogueAnchor : uint8_t {
    Bottom = 0, // Anchors bottom edge at Y, stacks extra line UPWARD
    Top    = 1, // Anchors top edge at Y, stacks extra line DOWNWARD
};

enum class DialogueStoryPolicy : uint8_t {
    Yield       = 0, // Yield during main story subtitles + 2s cooldown
    Independent = 1, // Keep displaying Radio/NPC in standalone bar during story
};

enum class LyricsBannerMode : uint8_t {
    Off    = 0,
    CutIn  = 1,
    Always = 2,
};

inline std::string to_lower_ascii(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

inline const char* renderer_to_str(DialogueRenderer r) noexcept {
    return (r == DialogueRenderer::Custom) ? "custom" : "native";
}

inline const char* lang_mode_to_str(DialogueLangMode m) noexcept {
    switch (m) {
        case DialogueLangMode::Original:  return "original";
        case DialogueLangMode::Bilingual: return "bilingual";
        default:                          return "translated";
    }
}

inline const char* pos_preset_to_str(DialoguePosPreset p) noexcept {
    switch (p) {
        case DialoguePosPreset::Top:    return "top";
        case DialoguePosPreset::Custom: return "custom";
        default:                        return "bottom";
    }
}

inline const char* story_policy_to_str(DialogueStoryPolicy p) noexcept {
    return (p == DialogueStoryPolicy::Independent) ? "independent" : "yield";
}

inline bool parse_renderer_strict(const std::string& v, DialogueRenderer& out) noexcept {
    if (v == "native") { out = DialogueRenderer::Native; return true; }
    if (v == "custom") { out = DialogueRenderer::Custom; return true; }
    return false;
}

inline bool parse_lang_mode_strict(const std::string& v, DialogueLangMode& out) noexcept {
    if (v == "translated") { out = DialogueLangMode::Translated; return true; }
    if (v == "original")   { out = DialogueLangMode::Original; return true; }
    if (v == "bilingual")  { out = DialogueLangMode::Bilingual; return true; }
    return false;
}

inline bool parse_pos_preset_strict(const std::string& v, DialoguePosPreset& out) noexcept {
    if (v == "bottom") { out = DialoguePosPreset::Bottom; return true; }
    if (v == "top")    { out = DialoguePosPreset::Top; return true; }
    if (v == "custom") { out = DialoguePosPreset::Custom; return true; }
    return false;
}

inline bool parse_story_policy_strict(const std::string& v, DialogueStoryPolicy& out) noexcept {
    if (v == "yield")       { out = DialogueStoryPolicy::Yield; return true; }
    if (v == "independent") { out = DialogueStoryPolicy::Independent; return true; }
    return false;
}

inline DialogueRenderer parse_renderer_lenient(const std::string& v) {
    DialogueRenderer out = DialogueRenderer::Native;
    parse_renderer_strict(to_lower_ascii(v), out);
    return out;
}

inline DialogueLangMode parse_lang_mode_lenient(const std::string& v) {
    DialogueLangMode out = DialogueLangMode::Translated;
    parse_lang_mode_strict(to_lower_ascii(v), out);
    return out;
}

inline DialoguePosPreset parse_pos_preset_lenient(const std::string& v) {
    DialoguePosPreset out = DialoguePosPreset::Bottom;
    parse_pos_preset_strict(to_lower_ascii(v), out);
    return out;
}

inline DialogueStoryPolicy parse_story_policy_lenient(const std::string& v) {
    DialogueStoryPolicy out = DialogueStoryPolicy::Yield;
    parse_story_policy_strict(to_lower_ascii(v), out);
    return out;
}

inline LyricsBannerMode resolve_banner_mode(bool banner, bool station_keep) noexcept {
    if (!banner) return LyricsBannerMode::Off;
    return station_keep ? LyricsBannerMode::Always : LyricsBannerMode::CutIn;
}

struct DialoguePolicyInput {
    std::string renderer_str = "native";
    std::string lang_mode_str = "translated";
    std::string pos_preset_str = "bottom";
    float bar_y = kBottomDefaultY;
    std::string story_policy_str = "yield";
    bool bg_enabled = false;
    float bg_alpha = kBgAlphaDefault;
    bool anim_enabled = true;
    bool reduced_motion = false;
    bool card_installed = true;
    bool supports_backdrop = true;
};

struct EffectiveDialogueConfig {
    DialogueRenderer raw_renderer = DialogueRenderer::Native;
    DialogueRenderer effective_renderer = DialogueRenderer::Native;
    DialogueLangMode lang_mode = DialogueLangMode::Translated;
    DialoguePosPreset raw_pos_preset = DialoguePosPreset::Bottom;
    DialogueAnchor effective_anchor = DialogueAnchor::Bottom;
    float effective_y = kBottomDefaultY;
    DialogueStoryPolicy raw_story_policy = DialogueStoryPolicy::Yield;
    bool effective_story_yield = true;

    bool supports_backdrop = true;
    bool backdrop_effective = false;
    bool anim_effective = true;

    // UI clarity / warning flags (never mutate raw preferences!)
    bool renderer_forced_custom_by_bilingual = false;
    bool renderer_fallback_native_no_card = false;
    bool pos_inactive_in_native = false;
    bool story_policy_inactive_in_native = false;
    bool bottom_overlap_risk = false;
    bool backdrop_unavailable_on_build = false;

    bool use_standalone_bar() const noexcept { return effective_renderer == DialogueRenderer::Custom; }
    bool is_bilingual() const noexcept { return lang_mode == DialogueLangMode::Bilingual; }
};

inline EffectiveDialogueConfig resolve_effective_dialogue(const DialoguePolicyInput& in) {
    EffectiveDialogueConfig eff{};
    eff.raw_renderer     = parse_renderer_lenient(in.renderer_str);
    eff.lang_mode        = parse_lang_mode_lenient(in.lang_mode_str);
    eff.raw_pos_preset   = parse_pos_preset_lenient(in.pos_preset_str);
    eff.raw_story_policy = parse_story_policy_lenient(in.story_policy_str);
    eff.supports_backdrop = in.supports_backdrop;
    eff.backdrop_unavailable_on_build = !in.supports_backdrop;

    const float clamped_y = std::isfinite(in.bar_y)
        ? std::clamp(in.bar_y, kCustomMinY, kCustomMaxY)
        : kBottomDefaultY;

    // Bilingual mode requires standalone bar; preserve raw_renderer untouched.
    DialogueRenderer desired_renderer = eff.raw_renderer;
    if (eff.lang_mode == DialogueLangMode::Bilingual) {
        if (eff.raw_renderer == DialogueRenderer::Native) {
            eff.renderer_forced_custom_by_bilingual = true;
        }
        desired_renderer = DialogueRenderer::Custom;
    }

    if (desired_renderer == DialogueRenderer::Custom && !in.card_installed) {
        eff.effective_renderer = DialogueRenderer::Native;
        eff.renderer_fallback_native_no_card = true;
    } else {
        eff.effective_renderer = desired_renderer;
    }

    // Position & anchor: Native bar is fixed at bottom.
    if (eff.effective_renderer == DialogueRenderer::Native) {
        eff.effective_anchor = DialogueAnchor::Bottom;
        eff.effective_y = kBottomDefaultY;
        eff.pos_inactive_in_native = (eff.raw_pos_preset != DialoguePosPreset::Bottom);
    } else if (eff.raw_pos_preset == DialoguePosPreset::Top) {
        eff.effective_anchor = DialogueAnchor::Top;
        eff.effective_y = kTopDefaultY;
    } else if (eff.raw_pos_preset == DialoguePosPreset::Bottom) {
        eff.effective_anchor = DialogueAnchor::Bottom;
        eff.effective_y = kBottomDefaultY;
    } else {
        eff.effective_y = clamped_y;
        eff.effective_anchor = (clamped_y < kTopAnchorSplitY)
            ? DialogueAnchor::Top
            : DialogueAnchor::Bottom;
    }

    // Story yield policy: Native bar ALWAYS yields to main story subtitles.
    if (eff.effective_renderer == DialogueRenderer::Native) {
        eff.effective_story_yield = true;
        eff.story_policy_inactive_in_native = (eff.raw_story_policy == DialogueStoryPolicy::Independent);
    } else {
        eff.effective_story_yield = (eff.raw_story_policy == DialogueStoryPolicy::Yield);
    }

    // Overlap warning: independent standalone bar placed inside bottom story subtitle area.
    eff.bottom_overlap_risk =
        (eff.effective_renderer == DialogueRenderer::Custom) &&
        !eff.effective_story_yield &&
        (eff.effective_anchor == DialogueAnchor::Bottom) &&
        (eff.effective_y >= kBottomStoryDangerTopY);

    eff.backdrop_effective =
        (eff.effective_renderer == DialogueRenderer::Custom) &&
        in.supports_backdrop &&
        in.bg_enabled &&
        std::isfinite(in.bg_alpha) &&
        (in.bg_alpha > 0.001f);

    eff.anim_effective =
        (eff.effective_renderer == DialogueRenderer::Custom) &&
        in.anim_enabled &&
        !in.reduced_motion;

    return eff;
}

// Single authoritative story gate shared across entry cleanup, NPC fallback, submit gate, and tail cleanup.
inline bool should_block_dialogue_for_story(const EffectiveDialogueConfig& eff, bool story_hold) noexcept {
    return eff.effective_story_yield && story_hold;
}

// Effective text selection for Translated / Original / Bilingual modes.
// Original falls back to translation ONLY when original is empty; skips only if both are empty.
struct ResolvedDialogueText {
    std::string primary;
    std::string secondary;
    bool want_bilingual = false;
    bool skip = true;
};

inline ResolvedDialogueText resolve_dialogue_text(DialogueLangMode mode,
                                                  const std::string& translated,
                                                  const std::string& original,
                                                  bool original_renderable = true,
                                                  bool translated_renderable = true) {
    ResolvedDialogueText out{};
    const bool usable_trans = !translated.empty() && translated_renderable;
    const bool usable_orig  = !original.empty() && original_renderable;
    if (!usable_trans && !usable_orig) {
        // R1 P2-03: Never leak an unrenderable original (or empty/unrenderable translation) as tofu boxes!
        out.skip = true;
        return out;
    }
    out.skip = false;
    if (mode == DialogueLangMode::Original) {
        out.primary = usable_orig ? original : translated;
        out.secondary.clear();
        out.want_bilingual = false;
        return out;
    }
    if (mode == DialogueLangMode::Bilingual) {
        if (usable_trans) {
            out.primary = translated;
            if (usable_orig && original != translated) {
                out.secondary = original;
                out.want_bilingual = true;
            }
        } else {
            out.primary = original;
        }
        return out;
    }
    // Translated (default)
    out.primary = usable_trans ? translated : original;
    out.secondary.clear();
    out.want_bilingual = false;
    return out;
}

// Complete canonical display identity for a bottom/standalone subtitle line (R2 P1-02 + v0.14 R2-P1-01).
// Primary overload reuses an already-resolved ResolvedDialogueText directly so callers never re-parse
// or conflate secondary_renderable with original_renderable when translation is empty!
inline std::string make_dialogue_display_key(const ResolvedDialogueText& resolved,
                                             bool effective_bilingual,
                                             const std::string& formatted_primary,
                                             bool secondary_renderable = true) {
    if (resolved.skip || formatted_primary.empty()) return {};
    if (effective_bilingual && resolved.want_bilingual && !resolved.secondary.empty() && secondary_renderable) {
        std::string key;
        key.reserve(formatted_primary.size() + 1u + resolved.secondary.size());
        key += formatted_primary;
        key.push_back('\x1f');
        key += resolved.secondary;
        return key;
    }
    return formatted_primary;
}

inline std::string make_dialogue_display_key(DialogueLangMode mode,
                                             bool effective_bilingual,
                                             const std::string& formatted_primary,
                                             const std::string& translated,
                                             const std::string& original,
                                             bool original_renderable = true,
                                             bool translated_renderable = true) {
    const auto txt = resolve_dialogue_text(mode, translated, original, original_renderable, translated_renderable);
    return make_dialogue_display_key(txt, effective_bilingual, formatted_primary, original_renderable);
}

// ---- Process Liveness Helper (evaluates PR #3 c5f17f81 cleanly without false exits or arg-order UB) ----
enum class LivenessDecision : uint8_t {
    Alive = 0,
    TransientSkip = 1,
    ProcessGone = 2,
};

inline bool is_kill_confirmed_gone(int kill_rc, int err_no) noexcept {
    return (kill_rc != 0) && (err_no == ESRCH);
}

// Enforces strict sequencing: reset errno -> invoke probe -> capture errno -> classify (R2 P1-01).
// Eliminates unspecified C++ function-argument evaluation order bugs like is_kill_confirmed_gone(kill(pid, 0), errno).
template <typename ProbeFn>
inline bool probe_process_confirmed_gone(ProbeFn&& probe_fn, int* out_rc = nullptr, int* out_errno = nullptr) {
    errno = 0;
    const int rc = probe_fn();
    const int err = errno;
    if (out_rc) *out_rc = rc;
    if (out_errno) *out_errno = err;
    return is_kill_confirmed_gone(rc, err);
}

inline LivenessDecision evaluate_mem_liveness(bool mem_ok, int& fail_streak, int max_fails = 3) noexcept {
    if (mem_ok) {
        fail_streak = 0;
        return LivenessDecision::Alive;
    }
    ++fail_streak;
    if (fail_streak >= std::max(1, max_fails)) {
        return LivenessDecision::ProcessGone;
    }
    return LivenessDecision::TransientSkip;
}

} // namespace vicehud_dialogue
