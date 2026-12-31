#pragma once
// Persistent user configuration (/data/vicehud/config.ini) & Veyra Police Event State Machine
// Shared by v0.8.0 hot-reloadable HUD, Web Settings UI (port 10271), and Tactical Police Mode.

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#include "vice_lang.h"
#include "dialogue_policy.h"

#ifdef _WIN32
extern "C" __declspec(dllimport) int __stdcall MoveFileExA(const char* existing_name,
                                                           const char* new_name,
                                                           unsigned long flags);
#endif

struct ViceConfig {
    bool enabled = true;
    // v0.13.0 Unified Dialogue Subtitle Bar Configuration (decoupled renderer / language / position / story policy)
    std::string dialogue_renderer = "native";       // "native" (default) | "custom" (ViceHUD standalone 4K bar)
    std::string dialogue_lang_mode = "translated";  // "translated" (default) | "original" | "bilingual" (auto custom)
    std::string dialogue_pos_preset = "bottom";     // "bottom" (default, Y=2100) | "top" (Y=150) | "custom" (120..2145)
    float dialogue_bar_y = 2100.0f;                 // Custom 4K logical Y (120..2145; <1080 top-anchor, >=1080 bottom-anchor)
    std::string dialogue_story_policy = "yield";    // "yield" (default) | "independent"

    // Legacy mirror & standalone bar appearance settings
    bool bilingual_dialogue = false;    // Legacy mirror: true iff dialogue_lang_mode == "bilingual"
    float bilingual_font_scale = 1.00f; // Font scale for standalone 4K dialogue bar (0.70..1.60)
    float bilingual_bottom_y = 2100.0f; // Legacy bottom baseline Y mirror (1650..2145)
    float bilingual_line_gap = 12.0f;   // Vertical gap between 2 stacked lines in 4K px (0..25), scaled once by font_scale
    bool  bilingual_bg = false;         // Optional dark backdrop behind standalone 4K dialogue bar (01.003.001+)
    float bilingual_bg_alpha = 0.55f;   // Backdrop opacity (0.00..0.85, default 0.55)
    bool  bilingual_anim = true;        // Entrance slide+fade animation (default on; off = instant like native bar)

    std::string ui_lang = "auto";    // "auto" (follow .vhi + lang.ini), "zh-Hans", "zh-Hant", "en"
    bool police_tactical = true;    // false = Basic (v0.5.3 smoke strips), true = Tactical (animations + state machine)
    float police_bg_alpha = 0.42f;
    float police_x = 86.0f;
    float police_y = 606.0f;
    float police_font_scale = 1.0f; // Proportional scale (0.80..2.50): font, width & spacing scale together

    bool lyrics_enabled = true;
    bool lyrics_bilingual = true;
    bool lyrics_scroll = true;
    bool lyrics_show_prev = true;   // true = prev+cur+next scrolling, false = cur+next only
    bool lyrics_banner = true;
    bool lyrics_station_keep = false;   // true = keep banner/station visible while song plays (requires lyrics_banner)
    bool lyrics_hide_on_story = false; // false = keep lyrics during phone calls / story dialogue (default), true = auto-hide with 2.5s debounce
    uint32_t lyrics_anim_ms = 280u;
    float lyrics_x = 2480.0f;
    float lyrics_y = 824.0f;
    float lyrics_font_scale = 1.0f; // Proportional scale (0.80..2.50): lyrics + song/station banner scale together

    float npc_min_gain = 0.045f;    // Minimum audible gain for NPC speech (higher = closer only)
    float npc_keep_gain = 0.022f;   // Release hysteresis threshold for active NPC speech
    int npc_max_lines = 1;          // 0 = disabled, 1 = clean single NPC line (recommended), 2 = allow 2 NPC lines
    int npc_placement = 0;          // 0 = bar (default, legacy bottom bar), 1 = hybrid (overhead + bar fallback)
    int npc_head_distance_m = 10;   // Overhead enter distance D in meters (5..15, exit D+1)
    int npc_head_scale_pct = 100;   // Overhead font scale percentage (80..140)
    bool npc_speaker_colors = true; // v0.14.0: distinguish concurrent/alternating NPC speakers by tag color
    float pol_min_gain = 0.016f;    // Police speech onset gain
    float pol_keep_gain = 0.007f;   // Police speech release hysteresis gain
    uint32_t hysteresis_ms = 650u;  // Audio dip hold window (ms)
    float radio_world_gain = 0.350f;// World-speaker radio threshold when not tuned

    bool reduced_motion = false;    // true = gentle fade-only / minimal slide (friendly for MEMC / motion sensitivity)
    int menu_combo = 0;             // 0=触摸板左滑(默认), 1=右滑, 2=上滑, 3=下滑, 4=L1+R1+下, 5=关闭
    std::string menu_size = "standard"; // v0.14.0: "compact" | "standard" (default) | "large" (4K TV)

    static float sanitize_float(float v, float def_v, float lo, float hi) {
        if (!std::isfinite(v)) return def_v;
        return std::clamp(v, lo, hi);
    }

    vicehud_dialogue::EffectiveDialogueConfig effective_dialogue(bool card_installed = true,
                                                                 bool supports_backdrop = true) const {
        vicehud_dialogue::DialoguePolicyInput in{};
        in.renderer_str = dialogue_renderer;
        in.lang_mode_str = dialogue_lang_mode;
        in.pos_preset_str = dialogue_pos_preset;
        in.bar_y = dialogue_bar_y;
        in.story_policy_str = dialogue_story_policy;
        in.bg_enabled = bilingual_bg;
        in.bg_alpha = bilingual_bg_alpha;
        in.anim_enabled = bilingual_anim;
        in.reduced_motion = reduced_motion;
        in.card_installed = card_installed;
        in.supports_backdrop = supports_backdrop;
        return vicehud_dialogue::resolve_effective_dialogue(in);
    }

    void sync_legacy_mirrors() {
        bilingual_dialogue = (dialogue_lang_mode == "bilingual");
        if (dialogue_bar_y >= 1650.0f) {
            bilingual_bottom_y = sanitize_float(dialogue_bar_y, 2100.0f, 1650.0f, 2145.0f);
        } else {
            bilingual_bottom_y = sanitize_float(bilingual_bottom_y, 2100.0f, 1650.0f, 2145.0f);
        }
    }

    void clamp_all() {
        dialogue_renderer     = vicehud_dialogue::renderer_to_str(vicehud_dialogue::parse_renderer_lenient(dialogue_renderer));
        dialogue_lang_mode    = vicehud_dialogue::lang_mode_to_str(vicehud_dialogue::parse_lang_mode_lenient(dialogue_lang_mode));
        dialogue_pos_preset   = vicehud_dialogue::pos_preset_to_str(vicehud_dialogue::parse_pos_preset_lenient(dialogue_pos_preset));
        dialogue_bar_y        = sanitize_float(dialogue_bar_y, vicehud_dialogue::kBottomDefaultY,
                                               vicehud_dialogue::kCustomMinY, vicehud_dialogue::kCustomMaxY);
        dialogue_story_policy = vicehud_dialogue::story_policy_to_str(vicehud_dialogue::parse_story_policy_lenient(dialogue_story_policy));

        bilingual_font_scale = sanitize_float(bilingual_font_scale, 1.00f, 0.70f, 1.60f);
        bilingual_bottom_y   = sanitize_float(bilingual_bottom_y, 2100.0f, 1650.0f, 2145.0f);
        bilingual_line_gap   = sanitize_float(bilingual_line_gap, vicehud_dialogue::kLineGapDefault,
                                              vicehud_dialogue::kLineGapMin, vicehud_dialogue::kLineGapMax);
        bilingual_bg_alpha   = sanitize_float(bilingual_bg_alpha, vicehud_dialogue::kBgAlphaDefault,
                                              vicehud_dialogue::kBgAlphaMin, vicehud_dialogue::kBgAlphaMax);
        if (!lyrics_banner) {
            lyrics_station_keep = false;
        }
        police_bg_alpha   = sanitize_float(police_bg_alpha, 0.42f, 0.10f, 0.85f);
        police_x          = sanitize_float(police_x, 86.0f, 20.0f, 1800.0f);
        police_y          = sanitize_float(police_y, 606.0f, 120.0f, 1600.0f);
        police_font_scale = sanitize_float(police_font_scale, 1.0f, 0.80f, 2.50f);
        lyrics_anim_ms    = std::clamp<uint32_t>(lyrics_anim_ms, 0u, 600u);
        lyrics_x          = sanitize_float(lyrics_x, 2480.0f, 1400.0f, 3000.0f);
        lyrics_y          = sanitize_float(lyrics_y, 824.0f, 200.0f, 1600.0f);
        lyrics_font_scale = sanitize_float(lyrics_font_scale, 1.0f, 0.80f, 2.50f);
        npc_min_gain      = sanitize_float(npc_min_gain, 0.045f, 0.010f, 0.300f);
        npc_keep_gain     = sanitize_float(npc_keep_gain, 0.022f, 0.005f, npc_min_gain);
        npc_max_lines     = std::clamp(npc_max_lines, 0, 2);
        npc_placement     = (npc_placement == 1) ? 1 : 0;
        npc_head_distance_m = std::clamp(npc_head_distance_m, 5, 15);
        npc_head_scale_pct  = std::clamp(npc_head_scale_pct, 80, 140);
        pol_min_gain      = sanitize_float(pol_min_gain, 0.016f, 0.005f, 0.250f);
        pol_keep_gain     = sanitize_float(pol_keep_gain, 0.007f, 0.003f, pol_min_gain);
        hysteresis_ms     = std::clamp<uint32_t>(hysteresis_ms, 100u, 2000u);
        radio_world_gain  = sanitize_float(radio_world_gain, 0.350f, 0.050f, 1.000f);
        menu_combo        = std::clamp(menu_combo, 0, 5);
        {
            std::string ms_low = menu_size;
            for (auto& ch : ms_low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (ms_low == "compact" || ms_low == "standard" || ms_low == "large") menu_size = ms_low;
            else menu_size = "standard";
        }
        if (ui_lang != "auto" && ui_lang != "zh-Hans" && ui_lang != "zh-Hant" && ui_lang != "en") {
            ui_lang = "auto";
        }
        sync_legacy_mirrors();
    }

    static std::string trim(const std::string& s) {
        size_t a = 0, b = s.size();
        while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
        return s.substr(a, b - a);
    }

    struct MigrationState {
        bool seen_new_renderer = false;
        bool seen_new_lang_mode = false;
        bool seen_new_pos_preset = false;
        bool seen_new_bar_y = false;
        bool seen_new_story_policy = false;
        bool seen_old_bilingual = false;
        bool old_bilingual_val = false;
        bool seen_old_bottom_y = false;
        float old_bottom_y_val = 2100.0f;
        bool seen_lyrics_banner = false;
        bool seen_lyrics_station_keep = false;
    };

    void finalize_migration(const MigrationState& ms) {
        // Order-independent per-field migration: new keys strictly win over legacy keys.
        if (ms.seen_old_bilingual) {
            if (!ms.seen_new_renderer) {
                dialogue_renderer = ms.old_bilingual_val ? "custom" : "native";
            }
            if (!ms.seen_new_lang_mode) {
                dialogue_lang_mode = ms.old_bilingual_val ? "bilingual" : "translated";
            }
        }
        if (ms.seen_old_bottom_y) {
            const float safe_old_y = sanitize_float(ms.old_bottom_y_val, 2100.0f, 1650.0f, 2145.0f);
            if (!ms.seen_new_bar_y) {
                dialogue_bar_y = safe_old_y;
            }
            if (!ms.seen_new_pos_preset) {
                dialogue_pos_preset = (std::fabs(safe_old_y - 2100.0f) > 0.5f) ? "custom" : "bottom";
            }
        }
        // Banner 3-state consistency: turning banner off clears station_keep; turning station_keep on enables banner unless explicitly turned off.
        if (ms.seen_lyrics_banner && !lyrics_banner) {
            lyrics_station_keep = false;
        } else if (ms.seen_lyrics_station_keep && lyrics_station_keep && !ms.seen_lyrics_banner) {
            lyrics_banner = true;
        }
        clamp_all();
    }

    void apply_kv_tracked(const std::string& k, const std::string& v, MigrationState* ms) {
        if (k == "enabled") enabled = (v != "0" && v != "false");
        else if (k == "dialogue_renderer") {
            dialogue_renderer = vicehud_dialogue::renderer_to_str(vicehud_dialogue::parse_renderer_lenient(v));
            if (ms) ms->seen_new_renderer = true;
        }
        else if (k == "dialogue_lang_mode") {
            dialogue_lang_mode = vicehud_dialogue::lang_mode_to_str(vicehud_dialogue::parse_lang_mode_lenient(v));
            if (ms) ms->seen_new_lang_mode = true;
        }
        else if (k == "dialogue_pos_preset") {
            dialogue_pos_preset = vicehud_dialogue::pos_preset_to_str(vicehud_dialogue::parse_pos_preset_lenient(v));
            if (ms) ms->seen_new_pos_preset = true;
        }
        else if (k == "dialogue_bar_y") {
            dialogue_bar_y = std::strtof(v.c_str(), nullptr);
            if (ms) ms->seen_new_bar_y = true;
        }
        else if (k == "dialogue_story_policy") {
            dialogue_story_policy = vicehud_dialogue::story_policy_to_str(vicehud_dialogue::parse_story_policy_lenient(v));
            if (ms) ms->seen_new_story_policy = true;
        }
        else if (k == "bilingual_dialogue") {
            const bool bv = (v == "1" || v == "true");
            if (ms) {
                ms->seen_old_bilingual = true;
                ms->old_bilingual_val = bv;
            } else {
                bilingual_dialogue = bv;
                dialogue_renderer = bv ? "custom" : "native";
                dialogue_lang_mode = bv ? "bilingual" : "translated";
            }
        }
        else if (k == "bilingual_font_scale") bilingual_font_scale = std::strtof(v.c_str(), nullptr);
        else if (k == "bilingual_bottom_y") {
            const float yv = std::strtof(v.c_str(), nullptr);
            if (ms) {
                ms->seen_old_bottom_y = true;
                ms->old_bottom_y_val = yv;
            } else {
                bilingual_bottom_y = sanitize_float(yv, 2100.0f, 1650.0f, 2145.0f);
                dialogue_bar_y = bilingual_bottom_y;
                dialogue_pos_preset = (std::fabs(bilingual_bottom_y - 2100.0f) > 0.5f) ? "custom" : "bottom";
            }
        }
        else if (k == "bilingual_line_gap") bilingual_line_gap = std::strtof(v.c_str(), nullptr);
        else if (k == "bilingual_bg") bilingual_bg = (v == "1" || v == "true");
        else if (k == "bilingual_bg_alpha") bilingual_bg_alpha = std::strtof(v.c_str(), nullptr);
        else if (k == "bilingual_anim") bilingual_anim = (v != "0" && v != "false");
        else if (k == "ui_lang") ui_lang = v;
        else if (k == "police_mode") police_tactical = (v != "basic" && v != "0");
        else if (k == "police_tactical") police_tactical = (v != "0" && v != "false");
        else if (k == "police_bg_alpha") police_bg_alpha = std::strtof(v.c_str(), nullptr);
        else if (k == "police_x") police_x = std::strtof(v.c_str(), nullptr);
        else if (k == "police_y") police_y = std::strtof(v.c_str(), nullptr);
        else if (k == "police_font_scale") police_font_scale = std::strtof(v.c_str(), nullptr);
        else if (k == "lyrics_enabled") lyrics_enabled = (v != "0" && v != "false");
        else if (k == "lyrics_bilingual") lyrics_bilingual = (v != "0" && v != "false");
        else if (k == "lyrics_scroll") lyrics_scroll = (v != "0" && v != "false");
        else if (k == "lyrics_show_prev") lyrics_show_prev = (v != "0" && v != "false");
        else if (k == "lyrics_banner") {
            lyrics_banner = (v != "0" && v != "false");
            if (ms) ms->seen_lyrics_banner = true;
            else if (!lyrics_banner) lyrics_station_keep = false;
        }
        else if (k == "lyrics_station_keep") {
            lyrics_station_keep = (v == "1" || v == "true");
            if (ms) ms->seen_lyrics_station_keep = true;
            else if (lyrics_station_keep) lyrics_banner = true;
        }
        else if (k == "lyrics_hide_on_story") lyrics_hide_on_story = (v == "1" || v == "true");
        else if (k == "lyrics_anim_ms") lyrics_anim_ms = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
        else if (k == "lyrics_x") lyrics_x = std::strtof(v.c_str(), nullptr);
        else if (k == "lyrics_y") lyrics_y = std::strtof(v.c_str(), nullptr);
        else if (k == "lyrics_font_scale") lyrics_font_scale = std::strtof(v.c_str(), nullptr);
        else if (k == "npc_min_gain") npc_min_gain = std::strtof(v.c_str(), nullptr);
        else if (k == "npc_keep_gain") npc_keep_gain = std::strtof(v.c_str(), nullptr);
        else if (k == "npc_max_lines") npc_max_lines = static_cast<int>(std::strtol(v.c_str(), nullptr, 10));
        else if (k == "npc_placement") {
            std::string lv = v;
            for (auto& ch : lv) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            npc_placement = (lv == "hybrid" || lv == "1") ? 1 : 0; // missing or illegal -> bar
        }
        else if (k == "npc_head_distance_m") npc_head_distance_m = static_cast<int>(std::strtol(v.c_str(), nullptr, 10));
        else if (k == "npc_head_scale_pct") npc_head_scale_pct = static_cast<int>(std::strtol(v.c_str(), nullptr, 10));
        else if (k == "npc_speaker_colors") npc_speaker_colors = (v != "0" && v != "false");
        else if (k == "npc_enabled") {
            bool en = (v != "0" && v != "false");
            if (!en) npc_max_lines = 0;
            else if (npc_max_lines == 0) npc_max_lines = 1;
        }
        else if (k == "pol_min_gain") pol_min_gain = std::strtof(v.c_str(), nullptr);
        else if (k == "pol_keep_gain") pol_keep_gain = std::strtof(v.c_str(), nullptr);
        else if (k == "hysteresis_ms") hysteresis_ms = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
        else if (k == "radio_world_gain") radio_world_gain = std::strtof(v.c_str(), nullptr);
        else if (k == "reduced_motion") reduced_motion = (v == "1" || v == "true");
        else if (k == "menu_combo") menu_combo = static_cast<int>(std::strtol(v.c_str(), nullptr, 10));
        else if (k == "menu_size") {
            std::string lv = v;
            for (auto& ch : lv) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lv == "compact" || lv == "standard" || lv == "large") menu_size = lv;
            else menu_size = "standard";
        }
    }

    void apply_kv(const std::string& k, const std::string& v) {
        apply_kv_tracked(k, v, nullptr);
    }

    bool load(const char* path) {
        std::ifstream f(path);
        if (!f) return false;
        ViceConfig fresh{};
        MigrationState ms{};
        std::string line;
        while (std::getline(f, line)) {
            size_t hash = line.find('#');
            if (hash != std::string::npos) line.resize(hash);
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            fresh.apply_kv_tracked(trim(line.substr(0, eq)), trim(line.substr(eq + 1)), &ms);
        }
        fresh.finalize_migration(ms);
        *this = std::move(fresh);
        return true;
    }

    bool save(const char* path) const {
        if (!path || !path[0]) return false;
        std::string tmp_path = std::string(path) + ".tmp";
        FILE* f = std::fopen(tmp_path.c_str(), "wb");
        if (!f) return false;
        const bool legacy_bil = (dialogue_lang_mode == "bilingual");
        const float legacy_bot_y = (dialogue_bar_y >= 1650.0f)
            ? sanitize_float(dialogue_bar_y, 2100.0f, 1650.0f, 2145.0f)
            : sanitize_float(bilingual_bottom_y, 2100.0f, 1650.0f, 2145.0f);
        const bool eff_station_keep = lyrics_banner && lyrics_station_keep;
        int n = std::fprintf(f,
            "# ViceHUD Native v0.14.0 Configuration (Hot-Reloaded)\n"
            "enabled=%d\n"
            "dialogue_renderer=%s\n"
            "dialogue_lang_mode=%s\n"
            "dialogue_pos_preset=%s\n"
            "dialogue_bar_y=%.0f\n"
            "dialogue_story_policy=%s\n"
            "bilingual_dialogue=%d\n"
            "bilingual_font_scale=%.2f\n"
            "bilingual_bottom_y=%.0f\n"
            "bilingual_line_gap=%.0f\n"
            "bilingual_bg=%d\n"
            "bilingual_bg_alpha=%.2f\n"
            "bilingual_anim=%d\n"
            "ui_lang=%s\n"
            "police_mode=%s\n"
            "police_bg_alpha=%.2f\n"
            "police_x=%.0f\n"
            "police_y=%.0f\n"
            "police_font_scale=%.2f\n"
            "lyrics_enabled=%d\n"
            "lyrics_bilingual=%d\n"
            "lyrics_scroll=%d\n"
            "lyrics_show_prev=%d\n"
            "lyrics_banner=%d\n"
            "lyrics_station_keep=%d\n"
            "lyrics_hide_on_story=%d\n"
            "lyrics_anim_ms=%u\n"
            "lyrics_x=%.0f\n"
            "lyrics_y=%.0f\n"
            "lyrics_font_scale=%.2f\n"
            "npc_min_gain=%.3f\n"
            "npc_keep_gain=%.3f\n"
            "npc_max_lines=%d\n"
            "npc_placement=%s\n"
            "npc_head_distance_m=%d\n"
            "npc_head_scale_pct=%d\n"
            "npc_speaker_colors=%d\n"
            "pol_min_gain=%.3f\n"
            "pol_keep_gain=%.3f\n"
            "hysteresis_ms=%u\n"
            "radio_world_gain=%.3f\n"
            "reduced_motion=%d\n"
            "menu_combo=%d\n"
            "menu_size=%s\n",
            enabled ? 1 : 0,
            dialogue_renderer.c_str(),
            dialogue_lang_mode.c_str(),
            dialogue_pos_preset.c_str(),
            dialogue_bar_y,
            dialogue_story_policy.c_str(),
            legacy_bil ? 1 : 0,
            bilingual_font_scale, legacy_bot_y, bilingual_line_gap,
            bilingual_bg ? 1 : 0,
            bilingual_bg_alpha,
            bilingual_anim ? 1 : 0,
            ui_lang.c_str(),
            police_tactical ? "tactical" : "basic",
            police_bg_alpha, police_x, police_y, police_font_scale,
            lyrics_enabled ? 1 : 0,
            lyrics_bilingual ? 1 : 0,
            lyrics_scroll ? 1 : 0,
            lyrics_show_prev ? 1 : 0,
            lyrics_banner ? 1 : 0,
            eff_station_keep ? 1 : 0,
            lyrics_hide_on_story ? 1 : 0,
            lyrics_anim_ms,
            lyrics_x, lyrics_y, lyrics_font_scale,
            npc_min_gain, npc_keep_gain, npc_max_lines,
            npc_placement == 1 ? "hybrid" : "bar",
            npc_head_distance_m, npc_head_scale_pct,
            npc_speaker_colors ? 1 : 0,
            pol_min_gain, pol_keep_gain, hysteresis_ms, radio_world_gain,
            reduced_motion ? 1 : 0,
            menu_combo,
            menu_size.c_str());
        bool write_ok = (n > 0) && (std::fflush(f) == 0) && !std::ferror(f);
        bool close_ok = (std::fclose(f) == 0);
        if (!write_ok || !close_ok) {
            std::remove(tmp_path.c_str());
            return false;
        }
#ifdef _WIN32
        // Atomic replace on NTFS without ever deleting destination on failure
        if (MoveFileExA(tmp_path.c_str(), path, 0x1u /*MOVEFILE_REPLACE_EXISTING*/) == 0) {
            std::remove(tmp_path.c_str());
            return false;
        }
#else
        // POSIX rename atomically replaces destination; on failure preserve existing config untouched
        if (std::rename(tmp_path.c_str(), path) != 0) {
            std::remove(tmp_path.c_str());
            return false;
        }
#endif
        return true;
    }

    std::string to_json() const {
        char buf[2560];
        const bool legacy_bil = (dialogue_lang_mode == "bilingual");
        const float legacy_bot_y = (dialogue_bar_y >= 1650.0f)
            ? sanitize_float(dialogue_bar_y, 2100.0f, 1650.0f, 2145.0f)
            : sanitize_float(bilingual_bottom_y, 2100.0f, 1650.0f, 2145.0f);
        const bool eff_station_keep = lyrics_banner && lyrics_station_keep;
        std::snprintf(buf, sizeof(buf),
            "{\"version\":\"v0.14.0\",\"enabled\":%s,"
            "\"dialogue_renderer\":\"%s\",\"dialogue_lang_mode\":\"%s\","
            "\"dialogue_pos_preset\":\"%s\",\"dialogue_bar_y\":%.0f,"
            "\"dialogue_story_policy\":\"%s\","
            "\"bilingual_dialogue\":%s,\"bilingual_font_scale\":%.2f,"
            "\"bilingual_bottom_y\":%.0f,\"bilingual_line_gap\":%.0f,"
            "\"bilingual_bg\":%s,\"bilingual_bg_alpha\":%.2f,\"bilingual_anim\":%s,"
            "\"ui_lang\":\"%s\",\"police_tactical\":%s,"
            "\"police_bg_alpha\":%.2f,\"police_x\":%.0f,\"police_y\":%.0f,\"police_font_scale\":%.2f,"
            "\"lyrics_enabled\":%s,\"lyrics_bilingual\":%s,\"lyrics_scroll\":%s,"
            "\"lyrics_show_prev\":%s,\"lyrics_banner\":%s,\"lyrics_station_keep\":%s,"
            "\"lyrics_hide_on_story\":%s,\"lyrics_anim_ms\":%u,"
            "\"lyrics_x\":%.0f,\"lyrics_y\":%.0f,\"lyrics_font_scale\":%.2f,"
            "\"npc_min_gain\":%.3f,\"npc_keep_gain\":%.3f,\"npc_max_lines\":%d,"
            "\"npc_placement\":\"%s\",\"npc_head_distance_m\":%d,\"npc_head_scale_pct\":%d,\"npc_speaker_colors\":%s,"
            "\"pol_min_gain\":%.3f,\"pol_keep_gain\":%.3f,\"hysteresis_ms\":%u,"
            "\"radio_world_gain\":%.3f,\"reduced_motion\":%s,\"menu_combo\":%d,\"menu_size\":\"%s\"}",
            enabled ? "true" : "false",
            dialogue_renderer.c_str(),
            dialogue_lang_mode.c_str(),
            dialogue_pos_preset.c_str(),
            dialogue_bar_y,
            dialogue_story_policy.c_str(),
            legacy_bil ? "true" : "false",
            bilingual_font_scale, legacy_bot_y, bilingual_line_gap,
            bilingual_bg ? "true" : "false",
            bilingual_bg_alpha,
            bilingual_anim ? "true" : "false",
            ui_lang.c_str(),
            police_tactical ? "true" : "false",
            police_bg_alpha, police_x, police_y, police_font_scale,
            lyrics_enabled ? "true" : "false",
            lyrics_bilingual ? "true" : "false",
            lyrics_scroll ? "true" : "false",
            lyrics_show_prev ? "true" : "false",
            lyrics_banner ? "true" : "false",
            eff_station_keep ? "true" : "false",
            lyrics_hide_on_story ? "true" : "false",
            lyrics_anim_ms,
            lyrics_x, lyrics_y, lyrics_font_scale,
            npc_min_gain, npc_keep_gain, npc_max_lines,
            npc_placement == 1 ? "hybrid" : "bar",
            npc_head_distance_m, npc_head_scale_pct,
            npc_speaker_colors ? "true" : "false",
            pol_min_gain, pol_keep_gain, hysteresis_ms,
            radio_world_gain,
            reduced_motion ? "true" : "false",
            menu_combo,
            menu_size.c_str());
        return std::string(buf);
    }

    static bool is_valid_json_number(const std::string& v) {
        size_t i = 0, n = v.size();
        if (i < n && v[i] == '-') ++i;
        if (i >= n) return false;
        if (v[i] == '0') {
            ++i;
        } else if (v[i] >= '1' && v[i] <= '9') {
            while (i < n && v[i] >= '0' && v[i] <= '9') ++i;
        } else {
            return false;
        }
        if (i < n && v[i] == '.') {
            ++i;
            if (i >= n || v[i] < '0' || v[i] > '9') return false;
            while (i < n && v[i] >= '0' && v[i] <= '9') ++i;
        }
        if (i < n && (v[i] == 'e' || v[i] == 'E')) {
            ++i;
            if (i < n && (v[i] == '+' || v[i] == '-')) ++i;
            if (i >= n || v[i] < '0' || v[i] > '9') return false;
            while (i < n && v[i] >= '0' && v[i] <= '9') ++i;
        }
        return i == n;
    }

    static bool parse_strict_float(const std::string& v, bool is_string, float& out) {
        if (is_string || !is_valid_json_number(v)) return false;
        errno = 0;
        char* end = nullptr;
        float val = std::strtof(v.c_str(), &end);
        if (end != v.c_str() + v.size() || errno == ERANGE || !std::isfinite(val)) return false;
        out = val;
        return true;
    }

    static bool parse_strict_int(const std::string& v, bool is_string, int& out) {
        if (is_string || !is_valid_json_number(v)) return false;
        int val = 0;
        auto fc = std::from_chars(v.data(), v.data() + v.size(), val);
        if (fc.ec != std::errc() || fc.ptr != v.data() + v.size()) return false;
        out = val;
        return true;
    }

    static bool parse_strict_uint32(const std::string& v, bool is_string, uint32_t& out) {
        if (is_string || !is_valid_json_number(v) || v[0] == '-') return false;
        uint32_t val = 0;
        auto fc = std::from_chars(v.data(), v.data() + v.size(), val);
        if (fc.ec != std::errc() || fc.ptr != v.data() + v.size()) return false;
        out = val;
        return true;
    }

    static bool parse_strict_bool(const std::string& v, bool is_string, bool& out) {
        if (is_string) return false;
        if (v == "true") { out = true; return true; }
        if (v == "false") { out = false; return true; }
        return false;
    }

    static bool parse_json_string_token(const std::string& body, size_t& i, std::string& out) {
        const size_t n = body.size();
        if (i >= n || body[i] != '"') return false;
        ++i;
        out.clear();
        while (i < n) {
            unsigned char uc = static_cast<unsigned char>(body[i++]);
            if (uc < 0x20u) return false; // Unescaped control characters forbidden in JSON strings
            if (uc == '"') return true;
            if (uc == '\\') {
                if (i >= n) return false;
                char esc = body[i++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        if (i + 4 > n) return false;
                        uint32_t cp = 0;
                        for (int d = 0; d < 4; ++d) {
                            char h = body[i++];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= static_cast<uint32_t>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<uint32_t>(10 + h - 'a');
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<uint32_t>(10 + h - 'A');
                            else return false;
                        }
                        if (cp >= 0xD800u && cp <= 0xDFFFu) return false; // Reject lone/surrogate escapes for config keys/enums
                        if (cp < 0x80u) {
                            out.push_back(static_cast<char>(cp));
                        } else if (cp < 0x800u) {
                            out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
                            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                        } else {
                            out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
                            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
                            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                        }
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                out.push_back(static_cast<char>(uc));
            }
        }
        return false;
    }

    bool apply_json_field(const std::string& k, const std::string& v, bool is_string, MigrationState& ms) {
        if (k == "enabled") return parse_strict_bool(v, is_string, enabled);
        if (k == "dialogue_renderer") {
            vicehud_dialogue::DialogueRenderer r{};
            if (!is_string || !vicehud_dialogue::parse_renderer_strict(v, r)) return false;
            dialogue_renderer = v;
            ms.seen_new_renderer = true;
            return true;
        }
        if (k == "dialogue_lang_mode") {
            vicehud_dialogue::DialogueLangMode m{};
            if (!is_string || !vicehud_dialogue::parse_lang_mode_strict(v, m)) return false;
            dialogue_lang_mode = v;
            ms.seen_new_lang_mode = true;
            return true;
        }
        if (k == "dialogue_pos_preset") {
            vicehud_dialogue::DialoguePosPreset p{};
            if (!is_string || !vicehud_dialogue::parse_pos_preset_strict(v, p)) return false;
            dialogue_pos_preset = v;
            ms.seen_new_pos_preset = true;
            return true;
        }
        if (k == "dialogue_bar_y") {
            float yv = 0.0f;
            if (!parse_strict_float(v, is_string, yv)) return false;
            dialogue_bar_y = yv;
            ms.seen_new_bar_y = true;
            return true;
        }
        if (k == "dialogue_story_policy") {
            vicehud_dialogue::DialogueStoryPolicy sp{};
            if (!is_string || !vicehud_dialogue::parse_story_policy_strict(v, sp)) return false;
            dialogue_story_policy = v;
            ms.seen_new_story_policy = true;
            return true;
        }
        if (k == "bilingual_dialogue") {
            bool bv = false;
            if (!parse_strict_bool(v, is_string, bv)) return false;
            ms.seen_old_bilingual = true;
            ms.old_bilingual_val = bv;
            return true;
        }
        if (k == "bilingual_font_scale") return parse_strict_float(v, is_string, bilingual_font_scale);
        if (k == "bilingual_bottom_y") {
            float yv = 0.0f;
            if (!parse_strict_float(v, is_string, yv)) return false;
            ms.seen_old_bottom_y = true;
            ms.old_bottom_y_val = yv;
            return true;
        }
        if (k == "bilingual_line_gap") return parse_strict_float(v, is_string, bilingual_line_gap);
        if (k == "bilingual_bg") return parse_strict_bool(v, is_string, bilingual_bg);
        if (k == "bilingual_bg_alpha") return parse_strict_float(v, is_string, bilingual_bg_alpha);
        if (k == "bilingual_anim") return parse_strict_bool(v, is_string, bilingual_anim);
        if (k == "ui_lang") {
            if (!is_string) return false;
            if (v != "auto" && v != "zh-Hans" && v != "zh-Hant" && v != "en") return false;
            ui_lang = v;
            return true;
        }
        if (k == "police_mode") {
            if (!is_string) return false;
            if (v == "tactical") { police_tactical = true; return true; }
            if (v == "basic") { police_tactical = false; return true; }
            return false;
        }
        if (k == "police_tactical") return parse_strict_bool(v, is_string, police_tactical);
        if (k == "police_bg_alpha") return parse_strict_float(v, is_string, police_bg_alpha);
        if (k == "police_x") return parse_strict_float(v, is_string, police_x);
        if (k == "police_y") return parse_strict_float(v, is_string, police_y);
        if (k == "police_font_scale") return parse_strict_float(v, is_string, police_font_scale);
        if (k == "lyrics_enabled") return parse_strict_bool(v, is_string, lyrics_enabled);
        if (k == "lyrics_bilingual") return parse_strict_bool(v, is_string, lyrics_bilingual);
        if (k == "lyrics_scroll") return parse_strict_bool(v, is_string, lyrics_scroll);
        if (k == "lyrics_show_prev") return parse_strict_bool(v, is_string, lyrics_show_prev);
        if (k == "lyrics_banner") {
            if (!parse_strict_bool(v, is_string, lyrics_banner)) return false;
            ms.seen_lyrics_banner = true;
            return true;
        }
        if (k == "lyrics_station_keep") {
            if (!parse_strict_bool(v, is_string, lyrics_station_keep)) return false;
            ms.seen_lyrics_station_keep = true;
            return true;
        }
        if (k == "lyrics_hide_on_story") return parse_strict_bool(v, is_string, lyrics_hide_on_story);
        if (k == "lyrics_anim_ms") return parse_strict_uint32(v, is_string, lyrics_anim_ms);
        if (k == "lyrics_x") return parse_strict_float(v, is_string, lyrics_x);
        if (k == "lyrics_y") return parse_strict_float(v, is_string, lyrics_y);
        if (k == "lyrics_font_scale") return parse_strict_float(v, is_string, lyrics_font_scale);
        if (k == "npc_min_gain") return parse_strict_float(v, is_string, npc_min_gain);
        if (k == "npc_keep_gain") return parse_strict_float(v, is_string, npc_keep_gain);
        if (k == "npc_max_lines") return parse_strict_int(v, is_string, npc_max_lines);
        if (k == "npc_placement") {
            if (!is_string) return false;
            if (v == "hybrid") { npc_placement = 1; return true; }
            if (v == "bar") { npc_placement = 0; return true; }
            return false;
        }
        if (k == "npc_head_distance_m") return parse_strict_int(v, is_string, npc_head_distance_m);
        if (k == "npc_head_scale_pct") return parse_strict_int(v, is_string, npc_head_scale_pct);
        if (k == "npc_speaker_colors") return parse_strict_bool(v, is_string, npc_speaker_colors);
        if (k == "npc_enabled") {
            bool en = false;
            if (!parse_strict_bool(v, is_string, en)) return false;
            if (!en) npc_max_lines = 0;
            else if (npc_max_lines == 0) npc_max_lines = 1;
            return true;
        }
        if (k == "pol_min_gain") return parse_strict_float(v, is_string, pol_min_gain);
        if (k == "pol_keep_gain") return parse_strict_float(v, is_string, pol_keep_gain);
        if (k == "hysteresis_ms") return parse_strict_uint32(v, is_string, hysteresis_ms);
        if (k == "radio_world_gain") return parse_strict_float(v, is_string, radio_world_gain);
        if (k == "reduced_motion") return parse_strict_bool(v, is_string, reduced_motion);
        if (k == "menu_combo") return parse_strict_int(v, is_string, menu_combo);
        if (k == "menu_size") {
            if (!is_string) return false;
            if (v != "compact" && v != "standard" && v != "large") return false;
            menu_size = v;
            return true;
        }
        if (k == "version") return is_string; // Read-only metadata emitted by to_json()
        return false; // Reject unknown fields / typos strictly
    }

    // Strict typed zero-dependency flat JSON parser for {"key": val, ...}.
    // Rejects truncated bodies, invalid numbers (NaN/Inf/trailing chars), bad booleans,
    // invalid enums, and unknown keys without mutating *this on failure.
    bool apply_json(const std::string& body) {
        size_t n = body.size();
        size_t i = 0;
        auto skip_ws = [&]() {
            while (i < n && std::isspace(static_cast<unsigned char>(body[i]))) ++i;
        };
        skip_ws();
        if (i >= n || body[i] != '{') return false;
        ++i;
        skip_ws();
        if (i < n && body[i] == '}') {
            ++i;
            skip_ws();
            return i == n;
        }

        ViceConfig tmp = *this;
        MigrationState ms{};
        int pairs = 0;
        while (i < n) {
            skip_ws();
            std::string key;
            if (!parse_json_string_token(body, i, key) || key.empty()) return false;

            skip_ws();
            if (i >= n || body[i] != ':') return false;
            ++i;
            skip_ws();
            if (i >= n) return false;

            std::string val;
            bool is_string = false;
            if (body[i] == '"') {
                is_string = true;
                if (!parse_json_string_token(body, i, val)) return false;
            } else {
                size_t vs = i;
                while (i < n && body[i] != ',' && body[i] != '}' && !std::isspace(static_cast<unsigned char>(body[i]))) {
                    ++i;
                }
                if (i == vs) return false;
                val = body.substr(vs, i - vs);
            }

            if (!tmp.apply_json_field(key, val, is_string, ms)) return false;
            ++pairs;

            skip_ws();
            if (i >= n) return false;
            if (body[i] == ',') {
                ++i;
                continue;
            }
            if (body[i] == '}') {
                ++i;
                skip_ws();
                if (i != n || pairs <= 0) return false;
                tmp.finalize_migration(ms);
                *this = std::move(tmp);
                return true;
            }
            return false;
        }
        return false;
    }
};

enum class PoliceTacticalKind : uint8_t {
    None = 0,
    NormalDispatch,
    AirUnit,
    EmergencySupport,
    Roadblock,
    OfficerDown,
    TargetLost,
    PursuitRegained,
    StandDown,
};

struct PoliceTacticalUpdate {
    PoliceTacticalKind kind = PoliceTacticalKind::None;
    uint32_t bar_rgb = 0xE2E8F0u; // Cold white default for ordinary dispatch
    const char* tag_hex = "#E2E8F0";
    const char* status_title = nullptr;
    const char* status_detail = nullptr;
    uint32_t hold_ms = 0;
    bool breathing = false;
    bool clear_all = false;
};

inline bool contains_ci(const std::string& hay, const char* needle) {
    if (!needle || !needle[0]) return false;
    size_t nlen = std::strlen(needle);
    if (hay.size() < nlen) return false;
    for (size_t i = 0; i + nlen <= hay.size(); ++i) {
        size_t j = 0;
        for (; j < nlen; ++j) {
            unsigned char a = static_cast<unsigned char>(hay[i + j]);
            unsigned char b = static_cast<unsigned char>(needle[j]);
            if (std::tolower(a) != std::tolower(b)) break;
        }
        if (j == nlen) return true;
    }
    return false;
}

inline PoliceTacticalUpdate classify_tactical_event(const std::string& role,
                                                    const std::string& text,
                                                    const std::string& en,
                                                    const vicehud_lang::ViceLang& lang) {
    auto has_kw = [&](const std::string& kw_list) -> bool {
        return vicehud_lang::match_pipe_keywords(text, en, kw_list);
    };

    // 1. Stand down / pursuit cleared
    if (has_kw(lang.kw_stand_down)) {
        return {PoliceTacticalKind::StandDown, 0x94A3B8u, "#CBD5E1", nullptr, nullptr, 0, false, true};
    }

    // 2. Roadblock / Spike Strip (Red #EF4444)
    if (has_kw(lang.kw_roadblock)) {
        return {PoliceTacticalKind::Roadblock, 0xEF4444u, "#FCA5A5",
                lang.tac_roadblock_title.c_str(),
                lang.tac_roadblock_detail.c_str(), 22000u, false, false};
    }

    // 3. Officer Down (Red #EF4444)
    if (has_kw(lang.kw_officer_down)) {
        return {PoliceTacticalKind::OfficerDown, 0xEF4444u, "#FCA5A5",
                lang.tac_officer_down_title.c_str(),
                lang.tac_officer_down_detail.c_str(), 18000u, false, false};
    }

    // 4. Target Lost / Searching (Amber #F59E0B + breathing border/accent)
    if (has_kw(lang.kw_target_lost)) {
        return {PoliceTacticalKind::TargetLost, 0xF59E0Bu, "#FCD34D",
                lang.tac_target_lost_title.c_str(),
                lang.tac_target_lost_detail.c_str(), 24000u, true, false};
    }

    // 5. Regained visual / active pursuit
    if (has_kw(lang.kw_regained)) {
        return {PoliceTacticalKind::PursuitRegained, 0x38BDF8u, "#7DD3FC",
                lang.tac_regained_title.c_str(),
                lang.tac_regained_detail.c_str(), 10000u, false, false};
    }

    // 6. Emergency Support / SWAT / Military (Amber #F59E0B, Military Red #EF4444)
    if (role == "military" || contains_ci(role, "military") || has_kw(lang.kw_military)) {
        return {PoliceTacticalKind::EmergencySupport, 0xEF4444u, "#FCA5A5",
                lang.tac_military_title.c_str(),
                lang.tac_military_detail.c_str(), 22000u, false, false};
    }
    if (has_kw(lang.kw_backup)) {
        return {PoliceTacticalKind::EmergencySupport, 0xF59E0Bu, "#FCD34D",
                lang.tac_backup_title.c_str(),
                lang.tac_backup_detail.c_str(), 18000u, false, false};
    }

    // 7. Air Unit (Cyan #38BDF8) — strictly exclude central/dispatch/airport roles to avoid false triggers
    bool is_dispatch_role = contains_ci(role, "dispatch") || contains_ci(role, "central") || contains_ci(role, "airport");
    if ((role == "air_unit" || (!is_dispatch_role && contains_ci(role, "heli"))) || has_kw(lang.kw_air)) {
        return {PoliceTacticalKind::AirUnit, 0x38BDF8u, "#7DD3FC",
                lang.tac_air_title.c_str(),
                lang.tac_air_detail.c_str(), 14000u, false, false};
    }

    // 8. Ordinary Dispatch (Cold White #E2E8F0)
    return {PoliceTacticalKind::NormalDispatch, 0xE2E8F0u, "#E2E8F0", nullptr, nullptr, 0, false, false};
}

inline PoliceTacticalUpdate classify_tactical_event(const std::string& role,
                                                    const std::string& zh,
                                                    const std::string& en,
                                                    bool trad = false) {
    static const vicehud_lang::ViceLang kHans = vicehud_lang::ViceLang::make_preset(vicehud_lang::LangPreset::ZhHans);
    static const vicehud_lang::ViceLang kHant = vicehud_lang::ViceLang::make_preset(vicehud_lang::LangPreset::ZhHant);
    return classify_tactical_event(role, zh, en, trad ? kHant : kHans);
}

// ---- Collision-Free 5-Slot Virtual Lyric Pool Allocator ----
// Pass 1 preserves existing on-screen slot identities (smooth mid-flight scroll without jumps).
// Pass 2 assigns distinct free/recyclable slots via a reservation bitmask so cur & nxt never collide.
struct LyricSlotAssignment {
    int prev = -1;
    int cur  = -1;
    int nxt  = -1;
};

template <typename SlotT>
inline LyricSlotAssignment assign_lyric_pool_slots(
    const SlotT* pool,
    uint32_t track_id,
    bool want_prev, size_t prev_idx,
    bool want_cur,  size_t cur_idx,
    bool want_nxt,  size_t nxt_idx)
{
    LyricSlotAssignment out{};
    uint32_t reserved = 0;

    auto find_existing = [&](bool want, size_t cue_idx) -> int {
        if (!want) return -1;
        for (int i = 0; i < 5; ++i) {
            if ((reserved & (1u << i)) != 0u) continue;
            if (pool[i].role >= 1 && pool[i].track_id == track_id && pool[i].cue_idx == cue_idx) {
                reserved |= (1u << i);
                return i;
            }
        }
        return -1;
    };

    auto alloc_fresh = [&]() -> int {
        for (int i = 0; i < 5; ++i) {
            if ((reserved & (1u << i)) == 0u && pool[i].role == -1) {
                reserved |= (1u << i);
                return i;
            }
        }
        int best = -1;
        uint64_t best_t = UINT64_MAX;
        for (int i = 0; i < 5; ++i) {
            if ((reserved & (1u << i)) == 0u && pool[i].role == 0 && pool[i].free_after_ms < best_t) {
                best_t = pool[i].free_after_ms;
                best = i;
            }
        }
        if (best >= 0) {
            reserved |= (1u << best);
            return best;
        }
        for (int i = 0; i < 5; ++i) {
            if ((reserved & (1u << i)) == 0u && pool[i].role != 2) {
                reserved |= (1u << i);
                return i;
            }
        }
        for (int i = 0; i < 5; ++i) {
            if ((reserved & (1u << i)) == 0u) {
                reserved |= (1u << i);
                return i;
            }
        }
        return -1;
    };

    out.cur  = find_existing(want_cur,  cur_idx);
    out.prev = find_existing(want_prev, prev_idx);
    out.nxt  = find_existing(want_nxt,  nxt_idx);

    if (want_cur  && out.cur  < 0) out.cur  = alloc_fresh();
    if (want_nxt  && out.nxt  < 0) out.nxt  = alloc_fresh();
    if (want_prev && out.prev < 0) out.prev = alloc_fresh();

    return out;
}
