#include "dialogue_bar.h"
#include "dialogue_policy.h"
#include "gfx_html.h"
#include "gfx_protocol.h"
#include "native_menu.h"
#include "npc_speaker_style.h"
#include "stub_recovery.h"
#include "vice_config.h"
#include "vice_lang.h"
#include "web_proto.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

void write_text_file(const std::filesystem::path& p, const std::string& content) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    check(f.good(), "failed to open temp file for writing");
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
    check(f.good(), "failed to write temp file");
}

void test_01_legacy_migration_order_independence_and_json() {
    auto dir = std::filesystem::temp_directory_path() / "vicehud_v013_cfg_test";
    std::filesystem::create_directories(dir);

    // 1A. Legacy bilingual_dialogue=1 + custom bottom_y=1960
    {
        auto f = dir / "legacy_custom_y.ini";
        write_text_file(f, "bilingual_dialogue=1\nbilingual_bottom_y=1960\nbilingual_font_scale=1.20\n");
        ViceConfig c;
        check(c.load(f.string().c_str()), "1A: load legacy custom_y");
        check(c.dialogue_renderer == "custom", "1A: legacy bil=1 -> renderer=custom");
        check(c.dialogue_lang_mode == "bilingual", "1A: legacy bil=1 -> lang_mode=bilingual");
        check(c.dialogue_pos_preset == "custom", "1A: legacy bottom_y=1960 != 2100 -> pos_preset=custom");
        check(std::fabs(c.dialogue_bar_y - 1960.0f) < 0.1f, "1A: dialogue_bar_y=1960");
        check(c.bilingual_dialogue == true, "1A: mirror bilingual_dialogue=true");
        check(std::fabs(c.bilingual_bottom_y - 1960.0f) < 0.1f, "1A: mirror bilingual_bottom_y=1960");
    }

    // 1B. Legacy bilingual_dialogue=1 + default bottom_y=2100 -> bottom preset
    {
        auto f = dir / "legacy_default_y.ini";
        write_text_file(f, "bilingual_dialogue=1\nbilingual_bottom_y=2100\n");
        ViceConfig c;
        check(c.load(f.string().c_str()), "1B: load legacy default_y");
        check(c.dialogue_renderer == "custom" && c.dialogue_lang_mode == "bilingual", "1B: custom+bilingual");
        check(c.dialogue_pos_preset == "bottom" && std::fabs(c.dialogue_bar_y - 2100.0f) < 0.1f, "1B: bottom@2100");
    }

    // 1C. Legacy bilingual_dialogue=0 -> native + translated + bottom
    {
        auto f = dir / "legacy_off.ini";
        write_text_file(f, "bilingual_dialogue=0\nbilingual_bottom_y=2100\n");
        ViceConfig c;
        check(c.load(f.string().c_str()), "1C: load legacy off");
        check(c.dialogue_renderer == "native" && c.dialogue_lang_mode == "translated" && c.dialogue_pos_preset == "bottom",
              "1C: legacy off -> native/translated/bottom");
    }

    // 1D. Out-of-order mixed INI: new-before-old vs old-before-new MUST produce identical state!
    {
        auto f_new_first = dir / "mixed_new_first.ini";
        auto f_old_first = dir / "mixed_old_first.ini";
        write_text_file(f_new_first,
            "dialogue_renderer=native\n"
            "dialogue_lang_mode=original\n"
            "dialogue_pos_preset=top\n"
            "dialogue_bar_y=180\n"
            "bilingual_dialogue=1\n"
            "bilingual_bottom_y=2020\n"
            "lyrics_banner=0\n"
            "lyrics_station_keep=1\n");
        write_text_file(f_old_first,
            "bilingual_dialogue=1\n"
            "bilingual_bottom_y=2020\n"
            "lyrics_station_keep=1\n"
            "lyrics_banner=0\n"
            "dialogue_bar_y=180\n"
            "dialogue_pos_preset=top\n"
            "dialogue_lang_mode=original\n"
            "dialogue_renderer=native\n");

        ViceConfig a, b;
        check(a.load(f_new_first.string().c_str()) && b.load(f_old_first.string().c_str()), "1D: load both mixed INIs");
        check(a.dialogue_renderer == "native" && b.dialogue_renderer == "native", "1D: new renderer wins regardless of order");
        check(a.dialogue_lang_mode == "original" && b.dialogue_lang_mode == "original", "1D: new lang_mode wins regardless of order");
        check(a.dialogue_pos_preset == "top" && b.dialogue_pos_preset == "top", "1D: new pos_preset wins regardless of order");
        check(std::fabs(a.dialogue_bar_y - 180.0f) < 0.1f && std::fabs(b.dialogue_bar_y - 180.0f) < 0.1f, "1D: new bar_y wins regardless of order");
        check(!a.bilingual_dialogue && !b.bilingual_dialogue, "1D: mirror bilingual_dialogue follows new lang_mode");
        check(!a.lyrics_banner && !a.lyrics_station_keep && !b.lyrics_banner && !b.lyrics_station_keep,
              "1D: lyrics_banner=0 eliminates lyrics_station_keep conflict in both orders");
    }

    // 1E. save() -> load() -> save() idempotence across rich v0.13.0 config
    {
        auto f1 = dir / "idem1.ini";
        auto f2 = dir / "idem2.ini";
        ViceConfig c;
        c.dialogue_renderer = "custom";
        c.dialogue_lang_mode = "translated";
        c.dialogue_pos_preset = "top";
        c.dialogue_bar_y = 150.0f;
        c.dialogue_story_policy = "independent";
        c.bilingual_font_scale = 1.15f;
        c.bilingual_line_gap = 16.0f;
        c.bilingual_bg = true;
        c.bilingual_bg_alpha = 0.65f;
        c.bilingual_anim = false;
        c.lyrics_banner = true;
        c.lyrics_station_keep = true;
        check(c.save(f1.string().c_str()), "1E: save f1");

        ViceConfig loaded;
        check(loaded.load(f1.string().c_str()), "1E: load f1");
        check(loaded.dialogue_renderer == "custom" && loaded.dialogue_lang_mode == "translated" &&
              loaded.dialogue_pos_preset == "top" && loaded.dialogue_story_policy == "independent" &&
              std::fabs(loaded.dialogue_bar_y - 150.0f) < 0.1f &&
              std::fabs(loaded.bilingual_line_gap - 16.0f) < 0.1f &&
              loaded.bilingual_bg && std::fabs(loaded.bilingual_bg_alpha - 0.65f) < 1e-3f &&
              !loaded.bilingual_anim && loaded.lyrics_banner && loaded.lyrics_station_keep,
              "1E: all v0.13.0 fields survived save/load");
        check(loaded.save(f2.string().c_str()), "1E: save f2");
        check(loaded.to_json() == c.to_json(), "1E: JSON representation is strictly idempotent");
    }

    // 1F. Partial Web JSON updates must NOT reset unrelated fields; invalid values (incl. story_policy=auto) rejected
    {
        ViceConfig c;
        c.dialogue_renderer = "custom";
        c.dialogue_lang_mode = "original";
        c.dialogue_pos_preset = "top";
        c.dialogue_bar_y = 165.0f;
        c.dialogue_story_policy = "independent";
        c.bilingual_line_gap = 18.0f;
        c.lyrics_banner = true;
        c.lyrics_station_keep = true;

        check(c.apply_json("{\"bilingual_bg\":true,\"bilingual_bg_alpha\":0.70}"), "1F: partial JSON accepted");
        check(c.bilingual_bg && std::fabs(c.bilingual_bg_alpha - 0.70f) < 1e-3f, "1F: target fields updated");
        check(c.dialogue_renderer == "custom" && c.dialogue_lang_mode == "original" &&
              c.dialogue_pos_preset == "top" && c.dialogue_story_policy == "independent" &&
              std::fabs(c.dialogue_bar_y - 165.0f) < 0.1f &&
              std::fabs(c.bilingual_line_gap - 18.0f) < 0.1f && c.lyrics_station_keep,
              "1F: unrelated fields preserved on partial JSON update");

        // Reject unsupported story policy "auto" and invalid enums without mutating state
        check(!c.apply_json("{\"dialogue_story_policy\":\"auto\"}"), "1F: dialogue_story_policy=auto strictly rejected");
        check(!c.apply_json("{\"dialogue_renderer\":\"magic\"}"), "1F: invalid renderer rejected");
        check(!c.apply_json("{\"dialogue_lang_mode\":\"jp\"}"), "1F: invalid lang_mode rejected");
        check(!c.apply_json("{\"dialogue_pos_preset\":\"middle\"}"), "1F: invalid pos_preset rejected");
        check(!c.apply_json("{\"dialogue_bar_y\":nan}"), "1F: NaN bar_y rejected");
        check(c.dialogue_story_policy == "independent" && c.dialogue_renderer == "custom",
              "1F: rejected JSON leaves config untouched");

        // 3-state banner conflict elimination via partial JSON
        check(c.apply_json("{\"lyrics_banner\":false}"), "1F: disable lyrics_banner");
        check(!c.lyrics_banner && !c.lyrics_station_keep, "1F: disabling lyrics_banner clears lyrics_station_keep");
    }

    std::filesystem::remove_all(dir);
}

void test_02_text_resolution() {
    using namespace vicehud_dialogue;

    // Translated mode
    auto t1 = resolve_dialogue_text(DialogueLangMode::Translated, "中文译文", "English line");
    check(!t1.skip && t1.primary == "中文译文" && t1.secondary.empty() && !t1.want_bilingual, "2A: translated normal");
    auto t2 = resolve_dialogue_text(DialogueLangMode::Translated, "", "English only");
    check(!t2.skip && t2.primary == "English only" && !t2.want_bilingual, "2A: translated missing -> original fallback");

    // Original mode: falls back to translation ONLY when original missing; skips only when both empty
    auto o1 = resolve_dialogue_text(DialogueLangMode::Original, "中文译文", "English line");
    check(!o1.skip && o1.primary == "English line" && o1.secondary.empty() && !o1.want_bilingual, "2B: original prefers original");
    auto o2 = resolve_dialogue_text(DialogueLangMode::Original, "中文译文", "");
    check(!o2.skip && o2.primary == "中文译文" && o2.secondary.empty(), "2B: original missing falls back to translation");
    auto o3 = resolve_dialogue_text(DialogueLangMode::Original, "", "");
    check(o3.skip, "2B: both empty skipped");

    // Bilingual mode
    auto b1 = resolve_dialogue_text(DialogueLangMode::Bilingual, "中文译文", "English line");
    check(!b1.skip && b1.primary == "中文译文" && b1.secondary == "English line" && b1.want_bilingual, "2C: bilingual pair");
    auto b2 = resolve_dialogue_text(DialogueLangMode::Bilingual, "Same text", "Same text");
    check(!b2.skip && b2.primary == "Same text" && !b2.want_bilingual && b2.secondary.empty(), "2C: identical text deduplicated");
    auto b3 = resolve_dialogue_text(DialogueLangMode::Bilingual, "", "English only");
    check(!b3.skip && b3.primary == "English only" && !b3.want_bilingual, "2C: bilingual with only original");
}

void test_03_effective_policy_and_story_matrix() {
    using namespace vicehud_dialogue;

    // Native + top + independent -> effective stays native/bottom/yield, inactive hints flagged
    {
        DialoguePolicyInput in{};
        in.renderer_str = "native";
        in.lang_mode_str = "translated";
        in.pos_preset_str = "top";
        in.story_policy_str = "independent";
        auto eff = resolve_effective_dialogue(in);
        check(!eff.use_standalone_bar() && eff.effective_anchor == DialogueAnchor::Bottom &&
              std::fabs(eff.effective_y - kBottomDefaultY) < 0.1f && eff.effective_story_yield &&
              eff.pos_inactive_in_native && eff.story_policy_inactive_in_native && !eff.bottom_overlap_risk,
              "3A: native overrides pos/story cleanly and surfaces inactive flags");
    }

    // Native + bilingual -> forced custom standalone bar
    {
        DialoguePolicyInput in{};
        in.renderer_str = "native";
        in.lang_mode_str = "bilingual";
        in.pos_preset_str = "top";
        auto eff = resolve_effective_dialogue(in);
        check(eff.use_standalone_bar() && eff.renderer_forced_custom_by_bilingual &&
              eff.effective_anchor == DialogueAnchor::Top && std::fabs(eff.effective_y - kTopDefaultY) < 0.1f,
              "3B: bilingual forces standalone custom renderer");
    }

    // Custom + card not installed -> fallback native + yield
    {
        DialoguePolicyInput in{};
        in.renderer_str = "custom";
        in.lang_mode_str = "bilingual";
        in.pos_preset_str = "top";
        in.story_policy_str = "independent";
        in.card_installed = false;
        auto eff = resolve_effective_dialogue(in);
        check(!eff.use_standalone_bar() && eff.renderer_fallback_native_no_card && eff.effective_story_yield,
              "3C: no card_installed falls back safely to native+yield");
    }

    // Bottom overlap risk warning + 01.002.001 backdrop gating + Custom anchor split
    {
        DialoguePolicyInput in{};
        in.renderer_str = "custom";
        in.pos_preset_str = "bottom";
        in.story_policy_str = "independent";
        in.bg_enabled = true;
        in.bg_alpha = 0.6f;
        in.supports_backdrop = false; // 01.002.001
        auto eff = resolve_effective_dialogue(in);
        check(eff.bottom_overlap_risk && !eff.backdrop_effective && eff.backdrop_unavailable_on_build,
              "3D: bottom+independent flags overlap risk, 002 disables backdrop");

        in.pos_preset_str = "custom";
        in.bar_y = 1079.0f;
        in.supports_backdrop = true;
        auto eff_top = resolve_effective_dialogue(in);
        check(eff_top.effective_anchor == DialogueAnchor::Top && !eff_top.bottom_overlap_risk && eff_top.backdrop_effective,
              "3D: custom Y=1079 -> Top anchor, no overlap risk, backdrop active on 003");

        in.bar_y = 1080.0f;
        auto eff_bot = resolve_effective_dialogue(in);
        check(eff_bot.effective_anchor == DialogueAnchor::Bottom && !eff_bot.bottom_overlap_risk,
              "3D: custom Y=1080 -> Bottom anchor, clear of danger zone (<1650)");

        in.bar_y = 1800.0f;
        auto eff_danger = resolve_effective_dialogue(in);
        check(eff_danger.effective_anchor == DialogueAnchor::Bottom && eff_danger.bottom_overlap_risk,
              "3D: custom Y=1800 + independent -> bottom overlap risk");
    }

    // Complete 3 x 3 Story State Matrix:
    // Modes: [0] Native, [1] Custom+Yield, [2] Custom+Independent
    // States: [0] normal (story_hold=false), [1] story_active (story_hold=true), [2] story_cooldown (story_hold=true)
    struct ModeCase { const char* r; const char* sp; bool expect_block_on_hold; };
    const ModeCase modes[3] = {
        {"native", "independent", true},  // Native always yields even if raw policy was independent
        {"custom", "yield",       true},
        {"custom", "independent", false}, // Issue #5: independent standalone bar keeps displaying during story & cooldown
    };
    for (int m = 0; m < 3; ++m) {
        DialoguePolicyInput in{};
        in.renderer_str = modes[m].r;
        in.story_policy_str = modes[m].sp;
        in.pos_preset_str = "top";
        auto eff = resolve_effective_dialogue(in);
        // Normal gameplay -> never blocked
        check(!should_block_dialogue_for_story(eff, false), "3x3 matrix: normal never blocked");
        // Story active (story_hold=true)
        check(should_block_dialogue_for_story(eff, true) == modes[m].expect_block_on_hold,
              "3x3 matrix: story_active matches policy");
        // Story cooldown (story_hold=true)
        check(should_block_dialogue_for_story(eff, true) == modes[m].expect_block_on_hold,
              "3x3 matrix: story_cooldown matches policy");
    }
}

void test_04_dialogue_bar_layout_and_state_machine() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;

    // 4A. Single gap scaling (NEVER double-scaled!)
    check(std::fabs(scaled_line_gap(12.0f, 1.50f) - 18.0f) < 1e-4f, "4A: gap scaled once (12 * 1.5 = 18)");
    check(std::fabs(scaled_line_gap(0.0f, 1.60f) - 0.0f) < 1e-4f, "4A: gap 0 stays 0");
    check(std::fabs(scaled_line_gap(99.0f, 1.00f) - 25.0f) < 1e-4f, "4A: gap clamped to 25");

    // 4B. Top anchor (Y=150, X=840, W=2160, downward stack, entrance_dy = -10)
    {
        auto map_top = map_items_to_slots(DialogueAnchor::Top, 2);
        check(map_top[0] == 0 && map_top[1] == 1, "4B: Top anchor maps older->slot0(top), newer->slot1(below)");
        bool vis[2] = {true, true};
        float hs[2] = {90.0f, 80.0f};
        auto lay = solve_dialogue_bar_layout(DialogueAnchor::Top, 150.0f, 1.50f, 12.0f, vis, hs);
        check(std::fabs(lay.x - kTopBarX) < 1e-3f && std::fabs(lay.w - kTopBarW) < 1e-3f, "4B: Top X=840 W=2160");
        check(std::fabs(lay.entrance_dy - (-kEntranceSlidePx)) < 1e-3f, "4B: Top entrance slides down (-10 -> 0)");
        check(std::fabs(lay.y[0] - 150.0f) < 1e-3f, "4B: Top slot 0 at Y=150");
        check(std::fabs(lay.y[1] - (150.0f + 90.0f + 18.0f)) < 1e-3f, "4B: Top slot 1 stacked down with single-scaled 18px gap");
    }

    // 4C. Bottom anchor (Y=2100, X=600, W=2640, upward stack, entrance_dy = +10)
    {
        auto map_bot = map_items_to_slots(DialogueAnchor::Bottom, 2);
        check(map_bot[0] == 1 && map_bot[1] == 0, "4C: Bottom anchor maps newer->slot0(bottom), older->slot1(above)");
        bool vis[2] = {true, true};
        float hs[2] = {90.0f, 80.0f};
        auto lay = solve_dialogue_bar_layout(DialogueAnchor::Bottom, 2100.0f, 1.50f, 12.0f, vis, hs);
        check(std::fabs(lay.x - kBottomBarX) < 1e-3f && std::fabs(lay.w - kBottomBarW) < 1e-3f, "4C: Bottom X=600 W=2640");
        check(std::fabs(lay.entrance_dy - kEntranceSlidePx) < 1e-3f, "4C: Bottom entrance slides up (+10 -> 0)");
        check(std::fabs(lay.y[0] - (2100.0f - 90.0f)) < 1e-3f, "4C: Bottom slot 0 bottom at Y=2100");
        check(std::fabs(lay.y[1] - (2010.0f - 18.0f - 80.0f)) < 1e-3f, "4C: Bottom slot 1 stacked up with single-scaled 18px gap");
    }

    // 4D. Measure-before-reveal, stale seq rejection, 0.0f failure sentinel, and 250ms timeout fallback
    {
        DialogueBarTracker tr;
        DialogueHeightCacheKey k1{DialogueLangMode::Translated, false, 40, 30, kBottomBarW, "NPC", "L1", ""};
        DialogueHeightCacheKey k2{DialogueLangMode::Translated, false, 40, 30, kBottomBarW, "NPC", "L2", ""};
        tr.begin_line(0, 10u, 80.0f, {}, k1, false, 1000ULL, "<p>L1</p>", "L1", "");
        tr.begin_line(1, 20u, 70.0f, {}, k2, false, 1000ULL, "<p>L2</p>", "L2", "");
        check(tr.any_visible() && tr.any_pending(), "4D: both slots start pending");

        bool reveal[2] = {false, false};
        check(!tr.compute_reveal_mask(reveal), "4D: must NOT reveal while pending");

        // Stale mseq (9 != 10) rejected
        bool valid_h = false;
        check(!tr.on_measurement(0, 9u, 95.0f, valid_h), "4D: stale mseq rejected");
        check(!valid_h && tr.slots[0].pending, "4D: stale mseq keeps slot pending");

        // Valid mseq on slot 0 -> adopts exact measured height, still waits for slot 1
        check(tr.on_measurement(0, 10u, 96.0f, valid_h), "4D: valid mseq adopted on slot 0");
        check(valid_h && !tr.slots[0].pending && std::fabs(tr.slots[0].active_h - 96.0f) < 1e-3f, "4D: slot 0 height=96");
        check(!tr.compute_reveal_mask(reveal), "4D: waits for slot 1 before atomic reveal");

        // Duplicate mseq rejected
        check(!tr.on_measurement(0, 10u, 110.0f, valid_h), "4D: duplicate mseq rejected");

        // Explicit 0.0f failure sentinel on slot 1 -> ends pending without corrupting safe estimate!
        const float safe_est1 = tr.slots[1].active_h;
        check(tr.on_measurement(1, 20u, 0.0f, valid_h), "4D: 0.0f sentinel ends pending cleanly");
        check(!valid_h && !tr.slots[1].pending && std::fabs(tr.slots[1].active_h - safe_est1) < 1e-3f,
              "4D: 0.0f sentinel preserves safe calibrated estimate");

        // Now both settled -> atomic reveal fires once!
        check(tr.compute_reveal_mask(reveal) && reveal[0] && reveal[1], "4D: both slots reveal atomically");
        check(!tr.compute_reveal_mask(reveal), "4D: reveal mask fires only once");

        // 250ms timeout fallback when measurement never arrives
        DialogueBarTracker tr2;
        DialogueHeightCacheKey ks{DialogueLangMode::Translated, false, 40, 30, kBottomBarW, "NPC", "Slow", ""};
        tr2.begin_line(0, 30u, 85.0f, {}, ks, false, 5000ULL, "<p>Slow</p>", "Slow", "");
        bool tout[2] = {false, false};
        check(!tr2.check_timeouts(5249ULL, tout), "4D: not timed out at 249ms");
        check(tr2.check_timeouts(5250ULL, tout) && tout[0] && !tr2.slots[0].pending, "4D: timed out cleanly at 250ms");
        check(tr2.compute_reveal_mask(reveal) && reveal[0], "4D: reveals via calibrated estimate after 250ms timeout");

        // Preview mode adopts cached measured height ONLY when layout key matches and estimate is consistent
        DialogueBarTracker tr3;
        DialogueHeightCacheKey kp{DialogueLangMode::Bilingual, true, 40, 30, kBottomBarW, "NPC", "Prev", "Prev EN"};
        CachedDialogueHeight ch{true, 104.5f, kp};
        tr3.begin_line(0, 40u, 96.0f, ch, kp, true, 6000ULL, "<p>Prev</p>", "Prev", "Prev EN");
        check(!tr3.slots[0].pending && tr3.slots[0].revealed && std::fabs(tr3.slots[0].active_h - 104.5f) < 1e-3f,
              "4D: preview mode adopts matching valid cached height immediately");
    }
}

void test_05_menu_slots_submenu_prompts_and_i18n() {
    using namespace vicehud_menu;
    using namespace vicehud_lang;

    // 5A. Zero slot collision between 5 menu row slots and dialogue slots 12..13 / pill slot 14
    for (int sl : vicehud_bar::kMenuRowSlots) {
        check(sl != VH_BILINGUAL_SLOT && sl != VH_BILINGUAL_SLOT2 && sl != VH_PILL_SLOT,
              "5A: menu row slots NEVER collide with dialogue slots 12..13 or pill slot 14");
    }

    ViceConfig cfg;
    cfg.menu_combo = 4; // L1+R1+Down
    auto L = ViceLang::make_preset(LangPreset::En);
    NativeMenuController ctrl;
    uint64_t t = 1000;
    auto press = [&](uint32_t btns, bool supports_bg = true) {
        PadSample ps{};
        ps.connected = true;
        ps.buttons = btns;
        t += 400;
        auto o = ctrl.update(ps, true, cfg, L, t, supports_bg);
        ps.buttons = 0;
        t += 400;
        ctrl.update(ps, true, cfg, L, t, supports_bg);
        return o;
    };

    // Open menu (hold L1+R1+Down >= 350ms, then release)
    {
        PadSample ps{};
        ps.connected = true;
        ps.buttons = VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN;
        t += 400; ctrl.update(ps, true, cfg, L, t, true);
        t += 400; ctrl.update(ps, true, cfg, L, t, true);
        ps.buttons = 0;
        t += 400; ctrl.update(ps, true, cfg, L, t, true);
    }
    check(ctrl.is_open(), "5B: menu opened");

    // Tab 0 has 6 rows (v0.14.0 adds Menu Display Size + 2-step Reset All Defaults); row 1 enters Dialogue Submenu (10 rows)
    auto v0 = ctrl.build_view(cfg, L, true);
    check(v0.total_rows == 6 && v0.submenu == 0, "5B: Tab 0 has 6 rows");

    press(VH_BTN_DOWN);  // row 1: Dialogue Subtitles >
    press(VH_BTN_CROSS); // enter submenu
    auto vs = ctrl.build_view(cfg, L, true);
    check(vs.submenu == kSubmenuDialogue && vs.total_rows == 10 && vs.visible_count == 10 && !vs.has_peek_next,
          "5B: Dialogue Submenu shows all 10 rows with zero scroll clipping");

    // 5C. While in Native mode, adjusting Position (row 2) prompts user cleanly; [Square] switches to Standalone!
    press(VH_BTN_DOWN); // row 1 (lang_mode)
    press(VH_BTN_DOWN); // row 2 (pos_preset)
    press(VH_BTN_RIGHT); // changes pos_preset to top while renderer is native -> guidance toast!
    auto vs_prompt = ctrl.build_view(cfg, L, true);
    check(cfg.dialogue_renderer == "native" && cfg.dialogue_pos_preset == "top", "5C: raw preference saved even while native");
    check(vs_prompt.toast == L.toast_need_standalone, "5C: displays toast_need_standalone when adjusting inactive pos in native");

    press(VH_BTN_SQUARE); // quick-switch to standalone bar!
    auto vs_sw = ctrl.build_view(cfg, L, true);
    check(cfg.dialogue_renderer == "custom" && vs_sw.toast == L.toast_switched_standalone,
          "5C: [Square] switches directly to custom standalone bar");

    // 5D. Switching to bilingual then trying to select Native renderer shows guidance toast (never silently fails)
    press(VH_BTN_UP);    // row 1 (lang_mode)
    press(VH_BTN_RIGHT); // original
    press(VH_BTN_RIGHT); // bilingual
    check(cfg.dialogue_lang_mode == "bilingual", "5D: switched to bilingual");
    press(VH_BTN_UP);    // row 0 (renderer)
    press(VH_BTN_LEFT);  // attempt native while bilingual
    auto vs_bil = ctrl.build_view(cfg, L, true);
    check(cfg.dialogue_renderer == "custom" && vs_bil.toast == L.toast_need_single_lang,
          "5D: bilingual blocks switch to native with clear toast");

    // 5E. Bottom + Independent overlap warning
    press(VH_BTN_DOWN);  // row 1 (lang_mode)
    press(VH_BTN_RIGHT); // back to translated
    press(VH_BTN_DOWN);  // row 2 (pos_preset = top)
    press(VH_BTN_LEFT);  // bottom
    press(VH_BTN_DOWN);  // row 3 (story_policy = yield)
    press(VH_BTN_RIGHT); // independent -> bottom overlap warning!
    auto vs_ov = ctrl.build_view(cfg, L, true);
    check(cfg.dialogue_pos_preset == "bottom" && cfg.dialogue_story_policy == "independent" &&
          vs_ov.toast == L.toast_bottom_overlap,
          "5E: bottom+independent emits clear overlap risk toast");

    // 5F. 01.002.001 backdrop gating (rows 7 & 8 disabled with explicit reason)
    for (int i = 0; i < 4; ++i) press(VH_BTN_DOWN, false); // row 7 (bilingual_bg)
    auto vs_002 = ctrl.build_view(cfg, L, false);
    check(vs_002.row == 7 && vs_002.rows[7].value == L.val_unsupported_002 &&
          vs_002.rows[8].value == L.val_unsupported_002,
          "5F: 01.002.001 displays unsupported tag on backdrop rows");
    press(VH_BTN_RIGHT, false);
    auto vs_002_after = ctrl.build_view(cfg, L, false);
    check(!cfg.bilingual_bg && vs_002_after.toast == L.toast_bg_unsupported_002,
          "5F: 01.002.001 blocks backdrop toggle with clear explanation toast");

    // 5G. Selecting row 9 (10th row) on Dialogue Submenu + Lyrics tab: menu card geometry uses 5 blocks cleanly
    press(VH_BTN_DOWN, true); // row 8
    press(VH_BTN_DOWN, true); // row 9 (last row)
    auto vs_last = ctrl.build_view(cfg, L, true);
    check(vs_last.row == 9 && vs_last.visible_count == 10, "5G: Dialogue Submenu reaches 10th row");
    auto mg_top = vicehud_bar::compute_menu_card_geometry(true, 110.0f, 728.0f, 2480.0f, 10, false, true, vicehud_dialogue::DialogueAnchor::Top);
    auto mg_bot = vicehud_bar::compute_menu_card_geometry(true, 110.0f, 728.0f, 2480.0f, 10, false, true, vicehud_dialogue::DialogueAnchor::Bottom);
    check(mg_top.blocks_used == 5 && mg_top.y >= 420.0f && mg_top.y + mg_top.h < 2000.0f, "5G: 5-block top-preview card fits cleanly");
    check(mg_bot.blocks_used == 5 && mg_bot.y + mg_bot.h < 1850.0f, "5G: 5-block bottom-preview card clears bottom bar");

    // Circle exits submenu back to Tab 0 (menu stays open!)
    press(VH_BTN_CIRCLE);
    check(ctrl.is_open() && ctrl.current_submenu() == 0, "5G: Circle exits submenu to Tab 0 without closing menu");

    // Switch to Lyrics tab (Tab 1, 10 rows), verify 3-state banner on row 4 and selecting 10th row
    press(VH_BTN_R1);
    auto vl = ctrl.build_view(cfg, L, true);
    check(vl.tab == 1 && vl.total_rows == 10 && vl.visible_count == 10, "5G: Lyrics tab displays all 10 rows");
    for (int i = 0; i < 4; ++i) press(VH_BTN_DOWN); // row 4: lyrics banner (default Cut-in)
    check(cfg.lyrics_banner && !cfg.lyrics_station_keep, "5G: banner starts Cut-in");
    press(VH_BTN_RIGHT); // Always
    check(cfg.lyrics_banner && cfg.lyrics_station_keep, "5G: banner -> Always");
    press(VH_BTN_RIGHT); // Off
    check(!cfg.lyrics_banner && !cfg.lyrics_station_keep, "5G: banner -> Off (conflict-free)");
    press(VH_BTN_RIGHT); // Cut-in
    check(cfg.lyrics_banner && !cfg.lyrics_station_keep, "5G: banner wraps back to Cut-in");

    // 5H. Non-Chinese custom lang.ini (Korean) carries zero hardcoded CJK in menu/preview strings
    auto ko = ViceLang::make_preset(LangPreset::En);
    check(ko.apply_kv("code", "ko"), "5H: ko code");
    check(ko.apply_kv("sub_0_label", "렌더러"), "5H: ko sub_0_label");
    check(ko.apply_kv("val_station_keep", "항상 표시"), "5H: ko val_station_keep");
    check(ko.apply_kv("prev_bil_line", "차 진짜 멋지네, 다들 쳐다본다!"), "5H: ko prev_bil_line");
    check(ko.apply_kv("prev_bil_line2", "해변 쪽에 경찰차가 몰려오고 있어."), "5H: ko prev_bil_line2");
    check(ko.m_sub_label[0] == "렌더러" && ko.val_station_keep == "항상 표시", "5H: ko keys applied");
    // Ensure English base fallback never injects Chinese UTF-8 bytes (0xE4..0xE9 CJK range) into non-Chinese preset
    auto has_cjk = [](const std::string& s) {
        for (size_t i = 0; i + 2 < s.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(s[i]);
            if (c >= 0xE4u && c <= 0xE9u) return true;
        }
        return false;
    };
    check(!has_cjk(ko.prev_police_line) && !has_cjk(ko.prev_bil_line) && !has_cjk(ko.prev_bil_line2) &&
          !has_cjk(ko.m_sub_label[1]) && !has_cjk(ko.toast_need_standalone),
          "5H: non-Chinese lang pack contains zero hardcoded CJK fallback bytes");
}

void test_06_liveness_recovery_and_abi() {
    using namespace vicehud_dialogue;
    using namespace vicehud_recovery;

    // 6A. Process liveness helpers (refining PR #3 c5f17f81)
    check(is_kill_confirmed_gone(-1, ESRCH), "6A: ESRCH confirms process gone");
    check(!is_kill_confirmed_gone(-1, EPERM), "6A: EPERM does not falsely exit");
    check(!is_kill_confirmed_gone(-1, EINTR), "6A: EINTR does not falsely exit");
    check(!is_kill_confirmed_gone(0, 0), "6A: rc=0 alive");

    int streak = 0;
    check(evaluate_mem_liveness(false, streak, 3) == LivenessDecision::TransientSkip && streak == 1, "6A: 1st mem fail -> skip");
    check(evaluate_mem_liveness(false, streak, 3) == LivenessDecision::TransientSkip && streak == 2, "6A: 2nd mem fail -> skip");
    check(evaluate_mem_liveness(true, streak, 3) == LivenessDecision::Alive && streak == 0, "6A: read ok resets streak");
    check(evaluate_mem_liveness(false, streak, 3) == LivenessDecision::TransientSkip, "6A: fail 1");
    check(evaluate_mem_liveness(false, streak, 3) == LivenessDecision::TransientSkip, "6A: fail 2");
    check(evaluate_mem_liveness(false, streak, 3) == LivenessDecision::ProcessGone, "6A: 3rd consecutive fail -> ProcessGone");

    // 6B. PadBridge V6 (+0x2000) -> V7 (+0x3800) recovery planner
    {
        PadRecoveryInput in{};
        in.matches_orig_call = true;
        auto d = plan_pad_recovery(in, 0x500000ULL);
        check(d.action == PadInstallAction::FreshInstall && !d.blocks_card_install && d.recovered_orig_fn == 0x500000ULL,
              "6B: FreshInstall");
    }
    {
        PadRecoveryInput in{};
        in.matches_our_call = true;
        in.legacy_mbox_magic = VH_PAD_MAGIC;
        in.legacy_mbox_orig_fn = 0x500123ULL;
        auto d = plan_pad_recovery(in, 0x500000ULL);
        check(d.action == PadInstallAction::MigrateFromLegacyV6 && !d.blocks_card_install &&
              d.recovered_orig_fn == 0x500123ULL, "6B: MigrateFromLegacyV6 off +0x2000");
    }
    {
        PadRecoveryInput in{};
        in.matches_our_call = true; // Hooked, yet neither +0x3800 nor +0x2000 confirmed -> MUST block card install!
        auto d = plan_pad_recovery(in, 0x500000ULL);
        check(d.action == PadInstallAction::RefuseUnconfirmedHook && d.blocks_card_install,
              "6B: Unconfirmed pad hook refuses install and blocks VHMBOX07 write");
    }

    // 6C. PoliceCardBridge V6 -> V7 recovery planner
    {
        CardRecoveryInput in{};
        in.pad_blocks_card_install = true;
        auto d = plan_card_recovery(in);
        check(!d.allow_install && d.action == CardInstallAction::RefusePadOverlapRisk && d.need_restart_warning,
              "6C: blocks card install when legacy pad hook unconfirmed");
    }
    {
        CardRecoveryInput in{};
        in.cave_is_orig = false;
        in.cave_matches_stub = false;
        in.acq_points_to_cave = true;
        in.cave_card_addr = 0x700000ULL;
        in.cur_acq = 0x700000ULL;
        in.mbox_magic = VH_MBOX_MAGIC_V7;
        in.mbox_orig_acq = 0x600000ULL;
        auto d = plan_card_recovery(in);
        check(d.allow_install && d.action == CardInstallAction::HotUpgradeLegacyV7 && d.orig_acq == 0x600000ULL,
              "6C: recovers legacy VHMBOX07 (v0.13.0) hook cleanly");
    }
    {
        CardRecoveryInput in{};
        in.cave_is_orig = false;
        in.cave_matches_stub = false;
        in.acq_points_to_cave = true;
        in.cave_card_addr = 0x700000ULL;
        in.cur_acq = 0x700000ULL;
        in.mbox_magic = VH_MBOX_MAGIC_V6;
        in.mbox_orig_acq = 0x600000ULL;
        auto d = plan_card_recovery(in);
        check(d.allow_install && d.action == CardInstallAction::HotUpgradeLegacyV6 && d.orig_acq == 0x600000ULL,
              "6C: recovers legacy VHMBOX06 hook cleanly");
    }
    {
        CardRecoveryInput in{};
        in.cave_matches_stub = true;
        in.acq_points_to_cave = true;
        in.cave_card_addr = 0x700000ULL;
        in.cur_acq = 0x700000ULL;
        in.mbox_magic = 0x1234ULL; // corrupted magic
        in.mbox_orig_acq = 0x700000ULL; // self-loop!
        auto d = plan_card_recovery(in);
        check(!d.allow_install && d.action == CardInstallAction::RefuseUnconfirmedHook && d.need_restart_warning,
              "6C: refuses corrupted/self-loop hook cleanly");
    }

    // 6D. Protocol VHMBOX08 ABI invariants (compile-time & runtime)
    check(VH_MAX_TEXTS == 17 && VH_MAX_RECTS == 16 && VH_HTML_CAP == 640, "6D: VHMBOX08 dimensions (17 texts, 16 rects)");
    check(sizeof(VhMailbox) <= VH_PAD_MBOX_OFFSET, "6D: VhMailbox fits strictly below pad mailbox +0x3800");
    check(offsetof(VhMailbox, revision) == 0x18u && offsetof(VhMailbox, master_visible) == 0x28u,
          "6D: VHMBOX08 preserves VHMBOX06/VHMBOX07 header offsets for hot-upgrade");

    // 6E. RuntimeStatus v0.14.0 JSON serialization
    vicehud_web::RuntimeStatus rs;
    rs.build = "01.002.001";
    rs.supports_dialogue_backdrop = false;
    rs.card_installed = true;
    rs.card_warning = "test warning";
    std::string js = rs.to_json();
    check(js.find("\"version\":\"v0.14.0\"") != std::string::npos, "6E: RuntimeStatus version v0.14.0");
    check(js.find("\"supports_dialogue_backdrop\":false") != std::string::npos, "6E: supports_dialogue_backdrop serialized");
    check(js.find("\"card_installed\":true") != std::string::npos, "6E: card_installed serialized");
    check(js.find("\"card_warning\":\"test warning\"") != std::string::npos, "6E: card_warning serialized");
}

// R2 P1-01: Actual call-sequencing regression for probe_process_confirmed_gone()
void test_07_r2_p101_liveness_probe_order() {
    using namespace vicehud_dialogue;

    // 1. Pre-existing dirty errno=ESRCH MUST be cleared before invoking probe
    errno = ESRCH;
    int seen_errno_at_entry = -1;
    int out_rc = 0, out_err = -1;
    bool gone_stale = probe_process_confirmed_gone([&]() -> int {
        seen_errno_at_entry = errno;
        return -1; // does NOT set errno -> must not falsely inherit stale ESRCH!
    }, &out_rc, &out_err);
    check(seen_errno_at_entry == 0, "P1-01: errno is reset to 0 before probe call");
    check(!gone_stale && out_rc == -1 && out_err == 0, "P1-01: stale pre-call ESRCH never causes false exit");

    // 2. Probe sets errno=ESRCH DURING call -> must be observed AFTER probe returns!
    errno = 0;
    bool gone_esrch = probe_process_confirmed_gone([&]() -> int {
        errno = ESRCH;
        return -1;
    }, &out_rc, &out_err);
    check(gone_esrch && out_rc == -1 && out_err == ESRCH, "P1-01: post-call ESRCH reliably detected");

    // 3. Probe sets EPERM or EINTR -> must NOT falsely report process gone
    bool gone_eperm = probe_process_confirmed_gone([&]() -> int { errno = EPERM; return -1; });
    bool gone_eintr = probe_process_confirmed_gone([&]() -> int { errno = EINTR; return -1; });
    check(!gone_eperm && !gone_eintr, "P1-01: EPERM/EINTR never report process gone");

    // 4. Probe returns 0 (alive) even if errno had stale ESRCH before call
    errno = ESRCH;
    bool gone_ok = probe_process_confirmed_gone([&]() -> int { return 0; }, &out_rc, &out_err);
    check(!gone_ok && out_rc == 0 && out_err == 0, "P1-01: alive process returns false cleanly");
}

// R2 P1-02: Complete display identity across dedup, sticky order, subset, minimum dwell, and submit
void test_08_r2_p102_display_identity_scheduler() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;

    auto make_cand = [](size_t idx, int prio, float gain, uint16_t slot, uint32_t rem,
                        const std::string& tag, const std::string& zh, const std::string& en,
                        DialogueLangMode mode, bool eff_bilingual) {
        const auto txt = resolve_dialogue_text(mode, zh, en);
        const std::string fmt = "~HC_0x00~" + tag + ":~s~ " + txt.primary;
        const std::string key = make_dialogue_display_key(mode, eff_bilingual, fmt, zh, en, true);
        BottomScheduleCandidate c{};
        c.prio = prio;
        c.sub_prio = 0;
        c.gain = gain;
        c.slot = slot;
        c.rem_ms = rem;
        c.asset = "a" + std::to_string(idx);
        c.formatted = fmt;
        c.display_key = key;
        c.user_index = idx;
        return c;
    };

    // 8A. Bilingual: same role + same translation + DIFFERENT original -> distinct keys, NOT merged!
    {
        auto c0 = make_cand(0, 2, 0.80f, 1, 2500, "NPC", "嘿！", "Hey, watch it!", DialogueLangMode::Bilingual, true);
        auto c1 = make_cand(1, 2, 0.70f, 2, 2500, "NPC", "嘿！", "Hey, over here!", DialogueLangMode::Bilingual, true);
        check(c0.formatted == c1.formatted, "P1-02A: primary formatted matches");
        check(c0.display_key != c1.display_key, "P1-02A: bilingual display_key distinguishes different originals");

        BottomPresenterState own{};
        auto r = evaluate_bottom_schedule({c0, c1}, own, 2, false, false, 1000ULL);
        check(r.should_submit && r.picked_indices.size() == 2u,
              "P1-02A: concurrent cues with same translation & different originals are NOT merged");

        // Update active state to c0 alone; next cue is c1 (same zh, different en)
        own.own_prio = 2;
        own.own_keys = {c0.display_key};
        own.own_display_sig = c0.display_key;
        own.own_shown_ms = 1000ULL;
        own.own_expire_ms = 4000ULL;

        // Within 1400ms dwell -> held because c1 is a genuinely DIFFERENT line (not matched to own_keys[0])
        auto r_dwell = evaluate_bottom_schedule({c1}, own, 1, true, false, 1500ULL);
        check(r_dwell.hold_min_dwell && !r_dwell.should_submit,
              "P1-02A: minimum dwell recognizes different original as a distinct line");

        // After dwell expires -> MUST submit c1 so stale secondary "Hey, watch it!" is replaced!
        auto r_swap = evaluate_bottom_schedule({c1}, own, 1, true, false, 2600ULL);
        check(!r_swap.hold_min_dwell && r_swap.should_submit && r_swap.desired_sig == c1.display_key,
              "P1-02A: submits updated secondary instead of keeping stale bilingual text");

        // Subset check: active = [c0, c1]; incoming c2 (same zh, THIRD en) must NOT be treated as subset!
        auto c2 = make_cand(2, 2, 0.75f, 3, 2500, "NPC", "嘿！", "Hey, stop!", DialogueLangMode::Bilingual, true);
        own.own_keys = {c0.display_key, c1.display_key};
        own.own_display_sig = join_dialogue_display_keys(own.own_keys);
        auto r_not_sub = evaluate_bottom_schedule({c2}, own, 2, true, false, 2600ULL);
        check(!r_not_sub.is_subset_of_current && r_not_sub.should_submit,
              "P1-02A: different secondary text is NOT falsely suppressed as subset");

        // Whereas incoming [c0] alone IS a true subset of [c0, c1]
        auto r_sub = evaluate_bottom_schedule({c0}, own, 2, true, false, 2600ULL);
        check(r_sub.is_subset_of_current && !r_sub.should_submit,
              "P1-02A: identical bilingual cue remains suppressed as subset");

        // Sticky order: active = [c1, c0]; when both remain active, c1 stays first even though c0 has higher gain!
        own.own_keys = {c1.display_key, c0.display_key};
        own.own_display_sig = join_dialogue_display_keys(own.own_keys);
        auto r_sticky = evaluate_bottom_schedule({c0, c1}, own, 2, true, false, 2600ULL);
        check(r_sticky.picked_indices.size() == 2u && r_sticky.picked_indices[0] == 1u &&
              r_sticky.picked_indices[1] == 0u && !r_sticky.should_submit,
              "P1-02A: sticky order preserves exact full bilingual identity");
    }

    // 8B. Bilingual: same original + DIFFERENT translation
    {
        auto c0 = make_cand(0, 2, 0.8f, 1, 2500, "NPC", "嘿！", "Hey!", DialogueLangMode::Bilingual, true);
        auto c1 = make_cand(1, 2, 0.7f, 2, 2500, "NPC", "喂！", "Hey!", DialogueLangMode::Bilingual, true);
        check(c0.display_key != c1.display_key, "P1-02B: same original + different translation -> distinct keys");
        auto r = evaluate_bottom_schedule({c0, c1}, {}, 2, false, false, 1000ULL);
        check(r.should_submit && r.picked_indices.size() == 2u, "P1-02B: both kept");
    }

    // 8C. Bilingual: missing original vs present original
    {
        auto c_no_en = make_cand(0, 3, 0.8f, 1, 2500, "Radio", "欢迎收听", "", DialogueLangMode::Bilingual, true);
        auto c_no_en2 = make_cand(1, 3, 0.7f, 2, 2500, "Radio", "欢迎收听", "", DialogueLangMode::Bilingual, true);
        auto c_en = make_cand(2, 3, 0.8f, 3, 2500, "Radio", "欢迎收听", "Welcome to the show", DialogueLangMode::Bilingual, true);
        check(c_no_en.display_key == c_no_en2.display_key, "P1-02C: identical missing-original lines share key");
        check(c_no_en.display_key != c_en.display_key, "P1-02C: missing original vs present original have distinct keys");

        BottomPresenterState own{};
        own.own_prio = 3;
        own.own_keys = {c_no_en.display_key};
        own.own_display_sig = c_no_en.display_key;
        own.own_shown_ms = 1000ULL;
        own.own_expire_ms = 4000ULL;
        auto r = evaluate_bottom_schedule({c_en}, own, 2, true, false, 2000ULL);
        check(r.should_submit, "P1-02C: adding original text triggers re-submit cleanly");
    }

    // 8D. Single-language modes (Translated & Original) + Native fallback when card unavailable
    {
        // Translated: different unused originals share identity -> no spurious re-submit
        auto t0 = make_cand(0, 2, 0.8f, 1, 2500, "NPC", "嘿！", "Hey, watch it!", DialogueLangMode::Translated, false);
        auto t1 = make_cand(1, 2, 0.8f, 2, 2500, "NPC", "嘿！", "Hey, over here!", DialogueLangMode::Translated, false);
        check(t0.display_key == t1.display_key, "P1-02D: Translated mode ignores unused original differences");

        // Bilingual requested, but effective_bilingual=false (card not installed -> native fallback)
        auto nb0 = make_cand(0, 2, 0.8f, 1, 2500, "NPC", "嘿！", "Hey, watch it!", DialogueLangMode::Bilingual, false);
        auto nb1 = make_cand(1, 2, 0.8f, 2, 2500, "NPC", "嘿！", "Hey, over here!", DialogueLangMode::Bilingual, false);
        check(nb0.display_key == nb1.display_key, "P1-02D: native fallback keeps primary-only identity");

        // Original mode: different originals are distinct; missing original falls back to translation
        auto o0 = make_cand(0, 2, 0.8f, 1, 2500, "NPC", "嘿！", "Hey, watch it!", DialogueLangMode::Original, false);
        auto o1 = make_cand(1, 2, 0.8f, 2, 2500, "NPC", "嘿！", "Hey, over here!", DialogueLangMode::Original, false);
        auto o_miss = make_cand(2, 2, 0.8f, 3, 2500, "NPC", "嘿！", "", DialogueLangMode::Original, false);
        check(o0.display_key != o1.display_key && o0.display_key != o_miss.display_key,
              "P1-02D: Original mode distinguishes originals and handles missing original fallback");
    }
}

// R2 P1-03: Menu card preview collision avoidance across custom Y, scale, gap, bilingual & row counts
void test_09_r2_p103_menu_preview_collision_avoidance() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;

    // 9A. Exact R1 review reproduction: 10-row menu + custom Y=900 (preview Y=900..1094) -> ZERO overlap!
    {
        ViceConfig cfg;
        cfg.dialogue_renderer = "custom";
        cfg.dialogue_pos_preset = "custom";
        cfg.dialogue_bar_y = 900.0f;
        cfg.bilingual_font_scale = 1.0f;
        cfg.bilingual_line_gap = 12.0f;
        auto eff = cfg.effective_dialogue(true, true);
        check(std::fabs(eff.effective_y - 900.0f) < 1e-3f && eff.effective_anchor == DialogueAnchor::Top,
              "P1-03 repro: real config Y=900 preserved");

        bool vis[2] = {true, true};
        float hs[2] = {91.0f, 91.0f};
        auto lay = solve_dialogue_bar_layout(eff.effective_anchor, eff.effective_y,
                                             cfg.bilingual_font_scale, cfg.bilingual_line_gap, vis, hs);
        auto pb = compute_dialogue_preview_bounds(lay, vis, hs, false);
        auto mg = compute_menu_card_geometry(false, 110.0f, 728.0f, 2480.0f, 10, false, true, eff.effective_anchor, pb);
        const bool clear_above = (mg.y + mg.h <= pb.top - kMenuPreviewClearance + 0.5f);
        const bool clear_below = (mg.y >= pb.bottom + kMenuPreviewClearance - 0.5f);
        check(clear_above || clear_below, "P1-03 repro: 10-row menu avoids custom Y=900 preview completely");
        check(mg.y >= kMenuSafeTop - 0.5f && mg.y + mg.h <= kMenuSafeBot + 0.5f, "P1-03 repro: stays inside stage safe bounds");
        for (int r = 0; r < 10; ++r) {
            auto win = slice_menu_window(r, 10, 0, 10, mg.max_visible_rows);
            check(r >= win.scroll && r < win.scroll + win.visible_count, "P1-03 repro: selected row always visible in sliced window");
        }
    }

    // 9B. Full combinatorial sweep: 14 positions x 4 scales x 3 gaps x 2 lang modes x 4 row counts x 2 backdrop states = 2,688 cases!
    size_t cases = 0;
    const float ys[] = {120.f, 150.f, 260.f, 450.f, 700.f, 900.f, 1079.f, 1080.f, 1250.f, 1500.f, 1750.f, 1950.f, 2100.f, 2145.f};
    const float scales[] = {0.70f, 1.00f, 1.30f, 1.60f};
    const float gaps[] = {0.0f, 12.0f, 25.0f};
    const int row_counts[] = {4, 5, 7, 10};

    for (float y : ys) {
        const DialogueAnchor anc = (y < kTopAnchorSplitY) ? DialogueAnchor::Top : DialogueAnchor::Bottom;
        const float box_w = bar_w_for_anchor(anc);
        for (float sc : scales) {
            const int main_sz = std::clamp(static_cast<int>(std::lround(40.0f * sc)), 12, 96);
            const int en_sz   = std::clamp(static_cast<int>(std::lround(30.0f * sc)), 12, 96);
            for (float gap : gaps) {
                for (bool bil : {false, true}) {
                    const std::string en1 = bil ? kCanonicalPrevBil1En : "";
                    const std::string en2 = bil ? kCanonicalPrevBil2En : "";
                    const float h0 = estimate_dialogue_line_height("路人", "这辆车酷毙了，回头率绝对拉满！", en1, main_sz, en_sz, box_w) * 1.05f;
                    const float h1 = estimate_dialogue_line_height("电台", "刚才那辆车开得也太快了，差点撞到我。", en2, main_sz, en_sz, box_w) * 1.05f;
                    bool vis[2] = {true, true};
                    float hs[2] = {h0, h1};
                    auto lay = solve_dialogue_bar_layout(anc, y, sc, gap, vis, hs);
                    for (bool bg : {false, true}) {
                        auto pb = compute_dialogue_preview_bounds(lay, vis, hs, bg);
                        for (int rc : row_counts) {
                            auto mg = compute_menu_card_geometry(true, 110.0f, 728.0f, 2480.0f, rc, false, true, anc, pb);
                            check(mg.y >= kMenuSafeTop - 0.5f && mg.y + mg.h <= kMenuSafeBot + 0.5f,
                                  "P1-03 sweep: card strictly inside safe vertical bounds");
                            const bool above_ok = (mg.y + mg.h <= pb.top - kMenuPreviewClearance + 0.5f);
                            const bool below_ok = (mg.y >= pb.bottom + kMenuPreviewClearance - 0.5f);
                            check(above_ok || below_ok, "P1-03 sweep: zero overlap with dialogue preview");
                            if ((std::fabs(y - 150.0f) < 0.1f || std::fabs(y - 2100.0f) < 0.1f) &&
                                std::fabs(sc - 1.0f) < 0.01f && std::fabs(gap - 12.0f) < 0.1f && rc == 10) {
                                check(mg.max_visible_rows == 10 && mg.blocks_used == 5,
                                      "P1-03 sweep: Top/Bottom presets keep full 10 rows without scrolling");
                            }
                            for (int r = 0; r < rc; ++r) {
                                auto win = slice_menu_window(r, rc, 0, rc, mg.max_visible_rows);
                                check(win.visible_count >= 1 && r >= win.scroll && r < win.scroll + win.visible_count,
                                      "P1-03 sweep: sliced window always contains selected row");
                            }
                            ++cases;
                        }
                    }
                }
            }
        }
    }
    std::cout << "  [menu_preview collision sweep] verified " << cases
              << " (Y x scale x gap x bilingual x rows x backdrop) combinations with 0 overlaps\n";
}

// R2 P2-01: Semantic pairing for fallback menu previews across zh-Hans, zh-Hant, en & custom lang.ini
void test_10_r2_p201_semantic_preview_pairing() {
    using namespace vicehud_bar;

    // Built-in zh-Hans / zh-Hant: paired pool entries
    auto zh = resolve_fallback_preview_pair(false, "zh-Hans", "简体句", "繁體句", "Pool EN", "Custom", kCanonicalPrevBil2En);
    check(zh.primary == "简体句" && zh.en == "Pool EN", "P2-01: zh-Hans uses paired pool entry");
    auto tw = resolve_fallback_preview_pair(false, "zh-Hant", "简体句", "繁體句", "Pool EN", "Custom", kCanonicalPrevBil2En);
    check(tw.primary == "繁體句" && tw.en == "Pool EN", "P2-01: zh-Hant uses paired pool entry");

    // Built-in en: primary == en == pool_en (never mismatched!)
    auto en = resolve_fallback_preview_pair(false, "en", "简体句", "繁體句", "Random Pool EN", "Fixed EN", kCanonicalPrevBil2En);
    check(en.primary == "Random Pool EN" && en.en == "Random Pool EN", "P2-01: built-in en self-paired cleanly");

    // Custom external lang.ini (e.g. Korean): fixed lang.ini preview ALWAYS pairs with its canonical English twin, NOT random pool!
    auto ko_pol = resolve_fallback_preview_pair(true, "ko", "简体", "繁體", "Unrelated Random Police EN",
                                                "2-L-4 수신, 항공 지원대 워싱턴 비치로 이동 중.", kCanonicalPrevPoliceEn);
    check(ko_pol.primary == "2-L-4 수신, 항공 지원대 워싱턴 비치로 이동 중." && ko_pol.en == kCanonicalPrevPoliceEn,
          "P2-01: custom lang.ini police preview paired with canonical police EN");

    auto ko_l1 = resolve_fallback_preview_pair(true, "ko", "简体", "繁體", "Unrelated Random NPC EN 1",
                                               "차 진짜 멋지네, 다들 쳐다본다!", kCanonicalPrevBil1En);
    check(ko_l1.primary == "차 진짜 멋지네, 다들 쳐다본다!" && ko_l1.en == kCanonicalPrevBil1En,
          "P2-01: custom lang.ini dialogue line 1 paired with canonical EN 1");

    auto ko_l2 = resolve_fallback_preview_pair(true, "ko", "简体", "繁體", "Unrelated Random NPC EN 2",
                                               "방금 그 차 엄청 빨랐어, 치일 뻔했네.", kCanonicalPrevBil2En);
    check(ko_l2.primary == "방금 그 차 엄청 빨랐어, 치일 뻔했네." && ko_l2.en == kCanonicalPrevBil2En,
          "P2-01: custom lang.ini dialogue line 2 paired with canonical EN 2 (never random pool EN)");
}

// R3 R2-P1-01: Historical preview height cache invalidation across layout conditions & estimate conflicts
void test_11_r3_p101_height_cache_invalidation() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;

    const std::string tag = "路人";
    const std::string zh  = "这辆车酷毙了，回头率绝对拉满！";
    const std::string en1 = "That ride is clean, turning heads all down the strip!";
    const std::string en2 = "Look at that car, everybody on Ocean Drive is staring!";

    auto make_key = [&](DialogueLangMode lm, bool bil, int main_sz, int en_sz, float box_w,
                        const std::string& p, const std::string& s) {
        DialogueHeightCacheKey k{};
        k.lang_mode = lm;
        k.want_bilingual = bil && !s.empty();
        k.main_sz = main_sz;
        k.en_sz = en_sz;
        k.box_w = box_w;
        k.tag = tag;
        k.primary = p;
        k.secondary = k.want_bilingual ? s : "";
        return k;
    };

    // 11A. Exact R2 review reproduction: historical single-language 52px cached at 1.0x,
    //      then switched to 1.6x bilingual (est_h = 147.44px) -> MUST reject 52px and use current estimate!
    {
        const auto k_mono_1x = make_key(DialogueLangMode::Translated, false, 40, 30, kBottomBarW, zh, "");
        const CachedDialogueHeight cached_52{true, 52.0f, k_mono_1x};
        const auto k_bil_16x = make_key(DialogueLangMode::Bilingual, true, 64, 48, kBottomBarW, zh, en1);
        const float est_16x = estimate_dialogue_line_height(tag, zh, en1, 64, 48, kBottomBarW);
        check(std::fabs(est_16x - 147.44f) < 1.0f, "R2-P1-01 repro: 1.6x bilingual estimate matches ~147.44px");
        check(!is_cached_dialogue_height_usable(cached_52, k_bil_16x, est_16x, 1.05f),
              "R2-P1-01 repro: cached 52px mono height rejected for 1.6x bilingual");

        DialogueBarTracker tr;
        tr.begin_line(0, 1u, est_16x, cached_52, k_bil_16x, true, 1000ULL, "<p>bil16</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est_16x * tr.calib_ratio) < 1e-3f &&
                  tr.slots[0].active_h > 140.0f,
              "R2-P1-01 repro: tracker refuses stale 52px and uses calibrated 1.6x estimate");
        check(tr.slots[0].last_raw_zh == zh && tr.slots[0].last_raw_en == en1 &&
                  tr.slots[0].last_layout_key.matches(k_bil_16x),
              "R2-P1-01 repro: tracker preserves exact raw pair and layout key");
    }

    // 11B. All 7 required layout-change & conflict scenarios:
    // (1) Single-language -> Bilingual (same 1.0x font scale & width)
    {
        const auto k_mono = make_key(DialogueLangMode::Translated, false, 40, 30, kBottomBarW, zh, "");
        const CachedDialogueHeight ch{true, 52.0f, k_mono};
        const auto k_bil = make_key(DialogueLangMode::Bilingual, true, 40, 30, kBottomBarW, zh, en1);
        const float est_bil = estimate_dialogue_line_height(tag, zh, en1, 40, 30, kBottomBarW);
        DialogueBarTracker tr;
        tr.begin_line(0, 2u, est_bil, ch, k_bil, true, 2000ULL, "<p>m2b</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est_bil * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (1): mono -> bilingual invalidates cached height");
    }

    // (2) Bilingual -> Single-language (same 1.0x font scale & width)
    {
        const auto k_bil = make_key(DialogueLangMode::Bilingual, true, 40, 30, kBottomBarW, zh, en1);
        const CachedDialogueHeight ch{true, 96.0f, k_bil};
        const auto k_mono = make_key(DialogueLangMode::Translated, false, 40, 30, kBottomBarW, zh, "");
        const float est_mono = estimate_dialogue_line_height(tag, zh, "", 40, 30, kBottomBarW);
        DialogueBarTracker tr;
        tr.begin_line(0, 3u, est_mono, ch, k_mono, true, 3000ULL, "<p>b2m</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est_mono * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (2): bilingual -> mono invalidates cached height");
    }

    // (3) Small font -> Large font (0.7x -> 1.6x, same bilingual mode & width)
    {
        const auto k_small = make_key(DialogueLangMode::Bilingual, true, 28, 21, kBottomBarW, zh, en1);
        const CachedDialogueHeight ch{true, 68.0f, k_small};
        const auto k_large = make_key(DialogueLangMode::Bilingual, true, 64, 48, kBottomBarW, zh, en1);
        const float est_large = estimate_dialogue_line_height(tag, zh, en1, 64, 48, kBottomBarW);
        DialogueBarTracker tr;
        tr.begin_line(0, 4u, est_large, ch, k_large, true, 4000ULL, "<p>s2l</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est_large * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (3): small font -> large font invalidates cached height");
    }

    // (4) Large font -> Small font (1.6x -> 0.7x, same bilingual mode & width)
    {
        const auto k_large = make_key(DialogueLangMode::Bilingual, true, 64, 48, kBottomBarW, zh, en1);
        const CachedDialogueHeight ch{true, 152.0f, k_large};
        const auto k_small = make_key(DialogueLangMode::Bilingual, true, 28, 21, kBottomBarW, zh, en1);
        const float est_small = estimate_dialogue_line_height(tag, zh, en1, 28, 21, kBottomBarW);
        DialogueBarTracker tr;
        tr.begin_line(0, 5u, est_small, ch, k_small, true, 5000ULL, "<p>l2s</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est_small * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (4): large font -> small font invalidates cached height");
    }

    // (5) Top (2160px) <-> Bottom (2640px) width switch
    {
        const auto k_bot = make_key(DialogueLangMode::Bilingual, true, 40, 30, kBottomBarW, zh, en1);
        const CachedDialogueHeight ch_bot{true, 95.0f, k_bot};
        const auto k_top = make_key(DialogueLangMode::Bilingual, true, 40, 30, kTopBarW, zh, en1);
        const float est_top = estimate_dialogue_line_height(tag, zh, en1, 40, 30, kTopBarW);
        DialogueBarTracker tr;
        tr.begin_line(0, 6u, est_top, ch_bot, k_top, true, 6000ULL, "<p>b2t</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est_top * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (5a): bottom 2640px -> top 2160px width change invalidates cached height");

        const CachedDialogueHeight ch_top{true, 128.0f, k_top};
        const float est_bot = estimate_dialogue_line_height(tag, zh, en1, 40, 30, kBottomBarW);
        tr.begin_line(0, 7u, est_bot, ch_top, k_bot, true, 7000ULL, "<p>t2b</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est_bot * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (5b): top 2160px -> bottom 2640px width change invalidates cached height");
    }

    // (6) Same translation, different original text
    {
        const auto k_en1 = make_key(DialogueLangMode::Bilingual, true, 40, 30, kBottomBarW, zh, en1);
        const CachedDialogueHeight ch_en1{true, 96.0f, k_en1};
        const auto k_en2 = make_key(DialogueLangMode::Bilingual, true, 40, 30, kBottomBarW, zh, en2);
        const float est_en2 = estimate_dialogue_line_height(tag, zh, en2, 40, 30, kBottomBarW);
        DialogueBarTracker tr;
        tr.begin_line(0, 8u, est_en2, ch_en1, k_en2, true, 8000ULL, "<p>diff_en</p>", zh, en2);
        check(std::fabs(tr.slots[0].active_h - est_en2 * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (6): same translation + different original invalidates cached height");
    }

    // (7) Historical height strongly conflicting with current estimate (even if layout key matches!)
    {
        const auto k_same = make_key(DialogueLangMode::Bilingual, true, 64, 48, kBottomBarW, zh, en1);
        const float est = estimate_dialogue_line_height(tag, zh, en1, 64, 48, kBottomBarW); // ~147.44
        const CachedDialogueHeight ch_too_small{true, 52.0f, k_same};
        const CachedDialogueHeight ch_too_large{true, 310.0f, k_same};
        const CachedDialogueHeight ch_reasonable{true, 156.0f, k_same};
        check(!is_cached_dialogue_height_usable(ch_too_small, k_same, est, 1.05f),
              "R2-P1-01 (7a): cached height << current estimate rejected by sanity ratio");
        check(!is_cached_dialogue_height_usable(ch_too_large, k_same, est, 1.05f),
              "R2-P1-01 (7b): cached height >> current estimate rejected by sanity ratio");
        check(is_cached_dialogue_height_usable(ch_reasonable, k_same, est, 1.05f),
              "R2-P1-01 (7c): matching key + consistent cached height validly accepted");

        DialogueBarTracker tr;
        tr.begin_line(0, 9u, est, ch_too_small, k_same, true, 9000ULL, "<p>c1</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - est * tr.calib_ratio) < 1e-3f,
              "R2-P1-01 (7d): tracker falls back to estimate when cached height conflicts");
        tr.begin_line(0, 10u, est, ch_reasonable, k_same, true, 10000ULL, "<p>c2</p>", zh, en1);
        check(std::fabs(tr.slots[0].active_h - 156.0f) < 1e-3f,
              "R2-P1-01 (7e): tracker reuses matching consistent cached height");
    }
}

// R3 R2-P2-01: Horizontal menu space shortage degradation across legal coordinates, scales & preview toggles
void test_12_r3_p201_horizontal_menu_degradation() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;

    auto police_clear = [](const MenuCardGeometry& mg, float px, float pw) {
        if (!mg.show_police_preview) return true;
        const float pol_l = px - 14.0f;
        const float pol_r = px + pw + 18.0f;
        return (mg.x >= pol_r + kMenuSideClearance - 0.5f) ||
               (mg.x + mg.w <= pol_l - kMenuSideClearance + 0.5f);
    };
    auto lyrics_clear = [](const MenuCardGeometry& mg, float lx) {
        if (!mg.show_lyrics_preview) return true;
        const float lyr_l = lx;
        const float lyr_r = lx + kMenuLyricsPreviewW;
        return (mg.x >= lyr_r + kMenuSideClearance - 0.5f) ||
               (mg.x + mg.w <= lyr_l - kMenuSideClearance + 0.5f);
    };

    // 12A. Exact R2 review reproduction under R5 edit-focus model:
    //      police_x=86, police_font_scale=2.0 (strip_w=1456 -> right 1596), lyrics_x=2000 (left 1964)
    //      - Tab 0 (General, focus=None): menu stays centered at X=1920, colliding auxiliary previews hide.
    //      - Tab 1 (Lyrics, focus=Lyrics): hides auxiliary Police, shifts minimally left, KEEPS Lyrics preview visible!
    //      - Tab 2 (Police, focus=Police): hides auxiliary Lyrics, shifts minimally right, KEEPS Police preview visible!
    {
        ViceConfig cfg;
        cfg.police_x = 86.0f;
        cfg.police_font_scale = 2.0f;
        cfg.lyrics_x = 2000.0f;
        cfg.lyrics_y = 824.0f;
        cfg.clamp_all();
        const float pw = std::min(1500.0f, 728.0f * std::max(1.0f, cfg.police_font_scale));
        check(std::fabs(pw - 1456.0f) < 1e-3f, "R2-P2-01 repro: police_strip_w = 1456 at 2.0x");

        for (bool wide : {false, true}) {
            const float expected_w = wide ? kMenuCardWidthWide : kMenuCardWidthNormal;
            // Tab 0 (General): centered, auxiliary previews hide cleanly
            auto mg_gen = compute_menu_card_geometry(wide, cfg.police_x, pw, cfg.lyrics_x, 10, false, false,
                                                     DialogueAnchor::Bottom, {}, true, true, 0, MenuEditFocus::None);
            check(std::fabs(mg_gen.x + mg_gen.w * 0.5f - 1920.0f) < 0.5f &&
                      std::fabs(mg_gen.w - expected_w) < 0.5f &&
                      !mg_gen.show_police_preview && !mg_gen.show_lyrics_preview &&
                      !mg_gen.horizontal_avoidance_active,
                  "R2-P2-01/R5 repro (General): stays centered at X=1920, hides colliding auxiliary previews");

            // Tab 1 (Lyrics): hides auxiliary Police, keeps Lyrics visible with minimal left shift & zero overlap
            auto mg_lyr = compute_menu_card_geometry(wide, cfg.police_x, pw, cfg.lyrics_x, 10, false, false,
                                                     DialogueAnchor::Bottom, {}, true, true, 1, MenuEditFocus::Lyrics);
            check(!mg_lyr.show_police_preview && mg_lyr.show_lyrics_preview &&
                      mg_lyr.horizontal_avoidance_active && std::fabs(mg_lyr.w - expected_w) < 0.5f &&
                      lyrics_clear(mg_lyr, cfg.lyrics_x),
                  "R2-P2-01/R5 repro (Lyrics tab): keeps edited Lyrics preview visible via minimal avoidance");

            // Tab 2 (Police): hides auxiliary Lyrics, keeps Police visible with minimal right shift & zero overlap
            auto mg_pol = compute_menu_card_geometry(wide, cfg.police_x, pw, cfg.lyrics_x, 10, false, false,
                                                     DialogueAnchor::Bottom, {}, true, true, 2, MenuEditFocus::Police);
            check(mg_pol.show_police_preview && !mg_pol.show_lyrics_preview &&
                      mg_pol.horizontal_avoidance_active && std::fabs(mg_pol.w - expected_w) < 0.5f &&
                      police_clear(mg_pol, cfg.police_x, pw),
                  "R2-P2-01/R5 repro (Police tab): keeps edited Police preview visible via minimal avoidance");

            // Asymmetric collisions on Tab 0 (General, focus=None): only colliding auxiliary preview hides
            // Standard (1160/1220 px) clears lyrics_x=2600 while hiding colliding police (2.0x)
            auto mg_pol_hit = compute_menu_card_geometry(wide, 86.0f, pw, 2600.0f, 10, false, false,
                                                         DialogueAnchor::Bottom, {}, true, true, 0, MenuEditFocus::None);
            check(!mg_pol_hit.show_police_preview && mg_pol_hit.show_lyrics_preview &&
                      std::fabs(mg_pol_hit.x + mg_pol_hit.w * 0.5f - 1920.0f) < 0.5f &&
                      lyrics_clear(mg_pol_hit, 2600.0f),
                  "R2-P2-01/R5 asymmetric (General, Standard): colliding auxiliary police hides, clear lyrics stays & menu centered");

            // Compact (1000/1040 px) clears default lyrics_x=2480 while hiding colliding police (2.0x)
            auto mg_pol_hit_com = compute_menu_card_geometry(wide, 86.0f, pw, 2480.0f, 10, false, false,
                                                             DialogueAnchor::Bottom, {}, true, true, 0, MenuEditFocus::None,
                                                             MenuSizePreset::Compact);
            check(!mg_pol_hit_com.show_police_preview && mg_pol_hit_com.show_lyrics_preview &&
                      std::fabs(mg_pol_hit_com.x + mg_pol_hit_com.w * 0.5f - 1920.0f) < 0.5f &&
                      lyrics_clear(mg_pol_hit_com, 2480.0f),
                  "R2-P2-01/R5 asymmetric (General, Compact): colliding auxiliary police hides, default lyrics stays & menu centered");

            auto mg_lyr_hit = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2000.0f, 10, false, false,
                                                         DialogueAnchor::Bottom, {}, true, true, 0, MenuEditFocus::None);
            check(mg_lyr_hit.show_police_preview && !mg_lyr_hit.show_lyrics_preview &&
                      std::fabs(mg_lyr_hit.x + mg_lyr_hit.w * 0.5f - 1920.0f) < 0.5f &&
                      police_clear(mg_lyr_hit, 86.0f, 728.0f),
                  "R2-P2-01/R5 asymmetric (General): colliding auxiliary lyrics hides, clear police stays & menu centered");
        }
        // Real user config MUST remain untouched
        check(std::fabs(cfg.police_x - 86.0f) < 1e-3f && std::fabs(cfg.police_font_scale - 2.0f) < 1e-3f &&
                  std::fabs(cfg.lyrics_x - 2000.0f) < 1e-3f && std::fabs(cfg.lyrics_y - 824.0f) < 1e-3f,
              "R2-P2-01 repro: real user config never mutated");
    }

    // 12B. Centered default layout: Compact clears default lyrics_x=2480; Standard (1160/1220 px) clears lyrics_x=2600
    //      and cleanly degrades colliding auxiliary lyrics at lyrics_x=2480 while staying strictly centered at (1920, 1080)
    {
        for (bool wide : {false, true}) {
            auto mg_com = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2480.0f, 10, false, true,
                                                     DialogueAnchor::Bottom, {}, true, true, 0, MenuEditFocus::None,
                                                     MenuSizePreset::Compact);
            check(std::fabs(mg_com.x + mg_com.w * 0.5f - 1920.0f) < 0.5f &&
                      std::fabs(mg_com.y + mg_com.h * 0.5f - 1080.0f) < 0.5f,
                  "R2-P2-01/R4 default (Compact): exact screen center (1920, 1080)");
            check(mg_com.show_police_preview && mg_com.show_lyrics_preview && mg_com.show_dialogue_preview,
                  "R2-P2-01 default (Compact): left, right & non-colliding bottom previews kept when clear of centered menu");
            check(police_clear(mg_com, 86.0f, 728.0f) && lyrics_clear(mg_com, 2480.0f),
                  "R2-P2-01 default (Compact): full side clearances respected");

            auto mg_std = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2600.0f, 10, false, true,
                                                     DialogueAnchor::Bottom, {}, true, true, 0, MenuEditFocus::None,
                                                     MenuSizePreset::Standard);
            check(std::fabs(mg_std.x + mg_std.w * 0.5f - 1920.0f) < 0.5f &&
                      std::fabs(mg_std.y + mg_std.h * 0.5f - 1080.0f) < 0.5f,
                  "R2-P2-01/R4 default (Standard): exact screen center (1920, 1080)");
            check(mg_std.show_police_preview && mg_std.show_lyrics_preview && mg_std.show_dialogue_preview,
                  "R2-P2-01 default (Standard): left, right & bottom previews kept when clear");
            check(police_clear(mg_std, 86.0f, 728.0f) && lyrics_clear(mg_std, 2600.0f),
                  "R2-P2-01 default (Standard): full side clearances respected");
        }
    }

    // 12C. Full combinatorial sweep: 6 police_x x 5 scales x 5 lyrics_x x 2 menu widths x 4 preview toggle states x 3 tabs = 3,600 cases!
    size_t hcases = 0;
    size_t degraded_cases = 0;
    size_t shifted_cases = 0;
    const float pxs[]     = {20.f, 86.f, 400.f, 900.f, 1400.f, 1800.f};
    const float pscales[] = {0.8f, 1.0f, 1.5f, 2.0f, 2.5f};
    const float lxs[]     = {1400.f, 1800.f, 2000.f, 2480.f, 3000.f};

    for (float px : pxs) {
        for (float sc : pscales) {
            const float pw = std::min(1500.0f, 728.0f * std::max(1.0f, sc));
            for (float lx : lxs) {
                for (bool wide : {false, true}) {
                    const float expected_w = wide ? kMenuCardWidthWide : kMenuCardWidthNormal;
                    const float min_w = wide ? kMenuMinWidthWide : kMenuMinWidthCompact;
                    for (int mask = 0; mask < 4; ++mask) {
                        const bool want_pol = (mask & 1) != 0;
                        const bool want_lyr = (mask & 2) != 0;
                        for (int tab : {0, 1, 2}) {
                            const auto focus = resolve_menu_edit_focus(tab, 0);
                            auto mg = compute_menu_card_geometry(wide, px, pw, lx, 10, false, false,
                                                                 DialogueAnchor::Bottom, {}, want_pol, want_lyr, tab, focus);
                            check(mg.x >= kMenuSafeLeft - 0.5f && mg.x + mg.w <= kMenuSafeRight + 0.5f,
                                  "R2-P2-01 sweep: card strictly inside safe horizontal bounds");
                            check(std::fabs(mg.w - expected_w) < 0.5f && mg.w >= min_w - 0.5f,
                                  "R2-P2-01/R5 sweep: menu always keeps stable readable width");
                            if (!mg.horizontal_avoidance_active) {
                                check(std::fabs(mg.x + mg.w * 0.5f - 1920.0f) < 0.5f,
                                      "R2-P2-01/R5 sweep: centered at X=1920 whenever horizontal avoidance inactive");
                            } else {
                                ++shifted_cases;
                            }
                            if (focus == MenuEditFocus::None) {
                                check(!mg.horizontal_avoidance_active && std::fabs(mg.x + mg.w * 0.5f - 1920.0f) < 0.5f,
                                      "R2-P2-01/R5 sweep: Tab 0 General NEVER shifts off center");
                            }
                            if (focus == MenuEditFocus::Lyrics && want_lyr) {
                                check(mg.show_lyrics_preview,
                                      "R2-P2-01/R5 sweep: edited Lyrics preview stays visible across ALL legal coordinates");
                            }
                            if (focus == MenuEditFocus::Police && want_pol) {
                                check(mg.show_police_preview,
                                      "R2-P2-01/R5 sweep: edited Police preview stays visible across ALL legal coordinates");
                            }
                            if (!want_pol) check(!mg.show_police_preview, "R2-P2-01 sweep: respects disabled police preview");
                            if (!want_lyr) check(!mg.show_lyrics_preview, "R2-P2-01 sweep: respects disabled lyrics preview");
                            check(police_clear(mg, px, pw), "R2-P2-01 sweep: zero overlap with kept police preview");
                            check(lyrics_clear(mg, lx),     "R2-P2-01 sweep: zero overlap with kept lyrics preview");
                            if ((want_pol && !mg.show_police_preview) || (want_lyr && !mg.show_lyrics_preview)) {
                                ++degraded_cases;
                            }
                            ++hcases;
                        }
                    }
                }
            }
        }
    }
    check(hcases == 3600u && degraded_cases > 0u && shifted_cases > 0u,
          "R2-P2-01/R5 sweep: verified 3,600 combinations with active-module preservation & auxiliary degradation");

    // 12D. Single centered-collision check (None vs Police focus) + lane helper sanity check
    {
        auto mg_gen = compute_menu_card_geometry(true, 1100.0f, 1600.0f, 2480.0f, 10, false, false,
                                                 DialogueAnchor::Bottom, {}, true, false, 0, MenuEditFocus::None);
        check(!mg_gen.show_police_preview && std::fabs(mg_gen.x + mg_gen.w * 0.5f - 1920.0f) < 0.5f &&
                  mg_gen.w >= kMenuMinWidthWide - 0.5f,
              "R2-P2-01/R5: auxiliary obstacle overlapping center hides while Tab 0 stays centered");
        auto mg_pol_com = compute_menu_card_geometry(true, 1100.0f, 1500.0f, 2480.0f, 10, false, false,
                                                     DialogueAnchor::Bottom, {}, true, false, 2, MenuEditFocus::Police,
                                                     MenuSizePreset::Compact);
        check(mg_pol_com.show_police_preview && mg_pol_com.horizontal_avoidance_active &&
                  police_clear(mg_pol_com, 1100.0f, 1500.0f) && mg_pol_com.w >= kMenuMinWidthWide - 0.5f,
              "R2-P2-01/R5 (Compact): active Police tab avoids center-overlapping police strip and keeps it visible");
        auto mg_pol_std = compute_menu_card_geometry(true, 950.0f, 1500.0f, 2480.0f, 10, false, false,
                                                     DialogueAnchor::Bottom, {}, true, false, 2, MenuEditFocus::Police,
                                                     MenuSizePreset::Standard);
        check(mg_pol_std.show_police_preview && mg_pol_std.horizontal_avoidance_active &&
                  police_clear(mg_pol_std, 950.0f, 1500.0f) && mg_pol_std.w >= kMenuMinWidthWide - 0.5f,
              "R2-P2-01/R5 (Standard): active Police tab avoids center-overlapping police strip and keeps it visible");
        auto mg_pol_tight = compute_menu_card_geometry(true, 1100.0f, 1500.0f, 2480.0f, 10, false, false,
                                                       DialogueAnchor::Bottom, {}, true, false, 2, MenuEditFocus::Police,
                                                       MenuSizePreset::Standard);
        check(!mg_pol_tight.show_police_preview && std::fabs(mg_pol_tight.x + mg_pol_tight.w * 0.5f - 1920.0f) < 0.5f,
              "R2-P2-01/R5 (Standard): gracefully degrades when a 1604px centered police strip leaves no 1220px lane");
        auto lane = find_widest_horizontal_lane(true, 900.0f, 3000.0f, false, 0.0f, 0.0f);
        check(std::fabs(lane.width() - (900.0f - kMenuSafeLeft)) < 1.0f && lane.width() < kMenuMinWidthWide,
              "R2-P2-01: find_widest_horizontal_lane identifies sub-minimum lanes accurately");
    }
    std::cout << "  [menu_preview horizontal sweep] verified " << hcases
              << " (police_x x scale x lyrics_x x wide x toggles x tab) combinations ("
              << degraded_cases << " degraded cleanly, 0 overlaps)\n";
}

// R3 R2-P2-02: Strict weak ordering, non-finite float safety, transitivity & permutation stability
void test_13_r3_p202_strict_weak_ordering() {
    using namespace vicehud_bar;

    auto mk = [](int prio, int sub_prio, float gain, const char* asset, uint16_t slot,
                 const char* key, uint32_t rem_ms, size_t idx) {
        BottomScheduleCandidate c{};
        c.prio = prio;
        c.sub_prio = sub_prio;
        c.gain = gain;
        c.asset = asset;
        c.slot = slot;
        c.formatted = key;
        c.display_key = key;
        c.rem_ms = rem_ms;
        c.user_index = idx;
        return c;
    };

    // 13A. Exact R2 review reproduction: A=0.100000, B=0.100075, C=0.100150 (must NOT form cycle A < B < C < A!)
    {
        auto A = mk(2, 2, 0.100000f, "a", 1, "keyA", 2000, 0);
        auto B = mk(2, 2, 0.100075f, "b", 2, "keyB", 2000, 1);
        auto C = mk(2, 2, 0.100150f, "c", 3, "keyC", 2000, 2);
        check(compare_gain_desc(C.gain, B.gain) < 0 && compare_gain_desc(B.gain, A.gain) < 0 &&
                  compare_gain_desc(C.gain, A.gain) < 0,
              "R2-P2-02 repro: deterministic gain comparison strictly orders C > B > A");
        check(bottom_candidate_before(C, B) && bottom_candidate_before(B, A) && bottom_candidate_before(C, A),
              "R2-P2-02 repro: transitive strict order C < B < A");
        check(!bottom_candidate_before(A, B) && !bottom_candidate_before(B, C) && !bottom_candidate_before(A, C),
              "R2-P2-02 repro: zero cycle (asymmetric)");
    }

    // 13B. Exhaustive strict-weak-ordering axiom verification over finite, equal, extreme & non-finite floats
    {
        const float qnan = std::numeric_limits<float>::quiet_NaN();
        const float pinf = std::numeric_limits<float>::infinity();
        const float ninf = -std::numeric_limits<float>::infinity();

        std::vector<BottomScheduleCandidate> corpus = {
            mk(2, 2, 0.100000f, "a", 1, "k01", 2000, 0),
            mk(2, 2, 0.100000f, "b", 2, "k02", 2000, 1), // exact equal gain -> deterministic asset tie-break
            mk(2, 2, 0.100075f, "c", 3, "k03", 2000, 2),
            mk(2, 2, 0.100150f, "d", 4, "k04", 2000, 3),
            mk(2, 2, 0.100000f, "a", 1, "k01", 2000, 4), // semantically identical duplicate
            mk(2, 2, 0.100000f, "a", 1, "k01", 3500, 5), // tie broken by rem_ms
            mk(2, 2, 0.0f,      "e", 5, "k05", 2000, 6),
            mk(2, 2, -0.0f,     "e", 5, "k05", 2000, 7), // -0.0f == +0.0f
            mk(2, 2, -1.5f,     "f", 6, "k06", 2000, 8),
            mk(2, 2, 1e9f,      "g", 7, "k07", 2000, 9),
            mk(2, 2, -1e9f,     "h", 8, "k08", 2000, 10),
            mk(2, 2, qnan,      "n1", 9, "k09", 2000, 11),
            mk(2, 2, qnan,      "n2", 10, "k10", 2000, 12),
            mk(2, 2, pinf,      "p1", 11, "k11", 2000, 13),
            mk(2, 2, ninf,      "m1", 12, "k12", 2000, 14),
            mk(1, 1, qnan,      "hi", 13, "k13", 2000, 15), // higher prio beats lower prio even with NaN gain
        };

        auto equiv = [](const BottomScheduleCandidate& x, const BottomScheduleCandidate& y) {
            return !bottom_candidate_before(x, y) && !bottom_candidate_before(y, x);
        };

        const size_t N = corpus.size();
        for (size_t i = 0; i < N; ++i) {
            check(!bottom_candidate_before(corpus[i], corpus[i]), "R2-P2-02 axiom: irreflexivity");
            for (size_t j = 0; j < N; ++j) {
                const bool ij = bottom_candidate_before(corpus[i], corpus[j]);
                const bool ji = bottom_candidate_before(corpus[j], corpus[i]);
                check(!(ij && ji), "R2-P2-02 axiom: asymmetry");
                for (size_t k = 0; k < N; ++k) {
                    if (ij && bottom_candidate_before(corpus[j], corpus[k])) {
                        check(bottom_candidate_before(corpus[i], corpus[k]), "R2-P2-02 axiom: transitivity");
                    }
                    if (equiv(corpus[i], corpus[j]) && equiv(corpus[j], corpus[k])) {
                        check(equiv(corpus[i], corpus[k]), "R2-P2-02 axiom: transitivity of equivalence");
                    }
                }
            }
        }

        // Non-finite floats MUST always sort strictly after every finite gain of the same prio/sub_prio
        check(compare_gain_desc(qnan, pinf) == 0 && compare_gain_desc(pinf, ninf) == 0 &&
                  compare_gain_desc(qnan, ninf) == 0,
              "R2-P2-02: NaN, +Inf, -Inf form a single deterministic invalid-gain equivalence class");
        check(compare_gain_desc(-1e9f, qnan) < 0 && compare_gain_desc(-1e9f, pinf) < 0 &&
                  compare_gain_desc(-1e9f, ninf) < 0,
              "R2-P2-02: all finite gains rank strictly above non-finite floats");
        check(compare_gain_desc(0.0f, -0.0f) == 0, "R2-P2-02: +0.0f and -0.0f are equivalent");
    }

    // 13C. Permutation stability across ALL 6! = 720 input permutations (including A/B/C, equal gain, NaN, +Inf)
    {
        const float qnan = std::numeric_limits<float>::quiet_NaN();
        const float pinf = std::numeric_limits<float>::infinity();
        const std::vector<BottomScheduleCandidate> base = {
            mk(2, 2, 0.100000f, "a", 1, "kA", 2000, 0),
            mk(2, 2, 0.100000f, "a2", 2, "kA2", 2000, 1), // exact equal gain to A, tie-broken by asset "a" < "a2"
            mk(2, 2, 0.100075f, "b", 3, "kB", 2000, 2),
            mk(2, 2, 0.100150f, "c", 4, "kC", 2000, 3),
            mk(2, 2, qnan,      "z_nan", 5, "kNaN", 2000, 4),
            mk(2, 2, pinf,      "z_inf", 6, "kInf", 2000, 5),
        };
        const std::vector<std::string> expected_sorted_assets = {"c", "b", "a", "a2", "z_inf", "z_nan"};
        const std::string expected_sig = join_dialogue_display_keys({"kC", "kB"});

        std::vector<size_t> perm(base.size());
        std::iota(perm.begin(), perm.end(), 0u);
        size_t perm_count = 0;
        BottomPresenterState empty_own{};
        do {
            std::vector<BottomScheduleCandidate> v;
            v.reserve(base.size());
            for (size_t idx : perm) v.push_back(base[idx]);

            auto sorted = v;
            std::sort(sorted.begin(), sorted.end(), bottom_candidate_before);
            for (size_t i = 0; i < sorted.size(); ++i) {
                check(sorted[i].asset == expected_sorted_assets[i],
                      "R2-P2-02 perm: sorted asset sequence identical across all 720 permutations");
            }

            auto sched = evaluate_bottom_schedule(v, empty_own, 2, false, false, 1000ULL);
            check(sched.should_submit && sched.desired_sig == expected_sig,
                  "R2-P2-02 perm: evaluate_bottom_schedule deterministic across all 720 permutations");
            ++perm_count;
        } while (std::next_permutation(perm.begin(), perm.end()));
        check(perm_count == 720u, "R2-P2-02 perm: verified all 6! = 720 permutations");
    }
}

// R4 P1/P2: Screen-centered menu (1920, 1080), invariance across lyrics toggle & police scale,
// temporary Custom Y collision avoidance + return to center, and module-focused preview policy.
void test_14_r4_centered_menu_and_preview_policy() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;

    // 14A. All 4 top-level tabs + Dialogue Submenu default to exact center (1920, 1080) in both normal & wide menu!
    const int page_rows[5] = {4, 10, 5, 7, 10};
    for (bool wide : {false, true}) {
        const float expected_w = wide ? kMenuCardWidthWide : kMenuCardWidthNormal;
        for (int p = 0; p < 5; ++p) {
            const bool is_sub = (p == 4);
            const auto pol = resolve_menu_preview_policy(is_sub ? 0 : p, is_sub ? 1 : 0, true, true, false);
            auto mg = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2480.0f, page_rows[p], false,
                                                 pol.want_dialogue, DialogueAnchor::Bottom, {},
                                                 pol.want_police, pol.want_lyrics, is_sub ? 0 : p);
            check(std::fabs(mg.x + mg.w * 0.5f - 1920.0f) < 0.5f, "R4 14A: exact horizontal center 1920");
            check(std::fabs(mg.y + mg.h * 0.5f - 1080.0f) < 0.5f, "R4 14A: exact vertical center 1080");
            check(std::fabs(mg.w - expected_w) < 0.5f && !mg.vertical_avoidance_active,
                  "R4 14A: stable width & zero avoidance on default pages");
        }
    }

    // 14B. Toggling lyrics OFF vs ON causes ZERO horizontal or vertical movement (eliminates 674px R3 jump!)
    for (bool wide : {false, true}) {
        auto mg_on  = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2480.0f, 4, false, false,
                                                 DialogueAnchor::Bottom, {}, true, true, 0);
        auto mg_off = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2480.0f, 4, false, false,
                                                 DialogueAnchor::Bottom, {}, true, false, 0);
        check(std::fabs(mg_on.x - mg_off.x) < 1e-3f && std::fabs(mg_on.y - mg_off.y) < 1e-3f &&
                  std::fabs(mg_on.w - mg_off.w) < 1e-3f,
              "R4 14B: toggling lyrics produces 0px menu shift");
    }

    // 14C. Changing police font scale on Tab 0 (General) causes ZERO menu movement;
    //      on Tab 2 (Police), non-colliding scales stay centered while large colliding scales keep Police preview visible!
    for (float sc : {0.8f, 1.0f, 1.3f, 1.6f, 2.0f, 2.5f}) {
        const float pw = std::min(1500.0f, 728.0f * std::max(1.0f, sc));
        auto mg0 = compute_menu_card_geometry(false, 86.0f, pw, 2480.0f, 4, false, false,
                                              DialogueAnchor::Bottom, {}, true, true, 0, MenuEditFocus::None);
        check(std::fabs(mg0.x + mg0.w * 0.5f - 1920.0f) < 0.5f &&
                  std::fabs(mg0.y + mg0.h * 0.5f - 1080.0f) < 0.5f,
              "R4/R5 14C: police font scale never moves Tab 0 General centered menu");

        auto mg2 = compute_menu_card_geometry(false, 86.0f, pw, 2480.0f, 5, false, false,
                                              DialogueAnchor::Bottom, {}, true, true, 2, MenuEditFocus::Police);
        check(mg2.show_police_preview && std::fabs(mg2.y + mg2.h * 0.5f - 1080.0f) < 0.5f,
              "R4/R5 14C: Tab 2 Police always keeps edited Police preview visible");
        if (sc <= 1.6f) {
            check(std::fabs(mg2.x + mg2.w * 0.5f - 1920.0f) < 0.5f && !mg2.horizontal_avoidance_active,
                  "R4/R5 14C: non-colliding police scale keeps Tab 2 centered at 1920");
        }
    }

    // 14D. Temporary avoidance on Custom Y=900, then immediate return to exact center (1920, 1080) once cleared
    {
        bool vis[2] = {true, true};
        float hs[2] = {91.0f, 91.0f};
        auto lay900 = solve_dialogue_bar_layout(DialogueAnchor::Top, 900.0f, 1.0f, 12.0f, vis, hs);
        auto pb900  = compute_dialogue_preview_bounds(lay900, vis, hs, false);
        auto mg900  = compute_menu_card_geometry(false, 86.0f, 728.0f, 2480.0f, 10, false, true,
                                                 DialogueAnchor::Top, pb900, false, false, 0);
        check(mg900.vertical_avoidance_active &&
                  std::fabs(mg900.x + mg900.w * 0.5f - 1920.0f) < 0.5f &&
                  (mg900.y >= pb900.bottom + kMenuPreviewClearance - 0.5f ||
                   mg900.y + mg900.h <= pb900.top - kMenuPreviewClearance + 0.5f),
              "R4 14D: Custom Y=900 engages temporary vertical avoidance with 0 overlap while staying X-centered");

        // Switch back to Top preset (Y=150) -> restores exact (1920, 1080) center!
        auto lay150 = solve_dialogue_bar_layout(DialogueAnchor::Top, 150.0f, 1.0f, 12.0f, vis, hs);
        auto pb150  = compute_dialogue_preview_bounds(lay150, vis, hs, false);
        auto mg150  = compute_menu_card_geometry(false, 86.0f, 728.0f, 2480.0f, 10, false, true,
                                                 DialogueAnchor::Top, pb150, false, false, 0);
        check(!mg150.vertical_avoidance_active &&
                  std::fabs(mg150.x + mg150.w * 0.5f - 1920.0f) < 0.5f &&
                  std::fabs(mg150.y + mg150.h * 0.5f - 1080.0f) < 0.5f &&
                  mg150.max_visible_rows == 10,
              "R4 14D: leaving colliding Y restores exact (1920, 1080) center and full 10 rows");

        // Switch to Lyrics tab (dialogue preview hidden) -> also exact (1920, 1080) center!
        auto pol_lyr = resolve_menu_preview_policy(1, 0, true, true, true);
        check(!pol_lyr.want_dialogue && pol_lyr.want_lyrics && pol_lyr.lyrics_priority == 2,
              "R4 14E: Lyrics tab hides dialogue preview and prioritizes lyrics");
        auto pol_pol = resolve_menu_preview_policy(2, 0, true, true, true);
        check(!pol_pol.want_dialogue && pol_pol.want_police && pol_pol.police_priority == 2,
              "R4 14E: Police tab hides dialogue preview and prioritizes police");
        auto pol_npc = resolve_menu_preview_policy(3, 0, true, true, true);
        check(pol_npc.want_dialogue, "R4 14E: NPC tab keeps dialogue preview when standalone active");
        auto pol_sub = resolve_menu_preview_policy(0, 1, true, true, false);
        check(!pol_sub.want_police && !pol_sub.want_lyrics && pol_sub.want_dialogue,
              "R4 14E: Dialogue Submenu hides police & lyrics previews and shows dialogue preview");
    }
}

// R4 P1: Level-1 vs Level-2 header mutual exclusion, long-hold enter anti-misfire,
// cursor return preservation, single-item Triangle reset, and invalid-action protection.
void test_15_r4_submenu_nav_input_safety_and_single_reset() {
    using namespace vicehud_menu;
    using namespace vicehud_lang;
    using namespace vicehud_html;

    // 15A. Level-1 & Level-2 header mutual exclusion + ASCII fallback + long-text budget safety
    for (auto preset : {LangPreset::ZhHans, LangPreset::ZhHant, LangPreset::En}) {
        auto L = ViceLang::make_preset(preset);
        ViceConfig cfg;
        NativeMenuController ctrl;
        cfg.menu_combo = 4;
        uint64_t t = 1000;
        auto send = [&](uint32_t btns, uint64_t dt = 400ULL) {
            PadSample ps{};
            ps.connected = true;
            ps.buttons = btns;
            t += dt;
            return ctrl.update(ps, true, cfg, L, t, true);
        };
        send(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN);
        send(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN);
        send(0);

        auto v1 = ctrl.build_view(cfg, L, true);
        auto hdr1 = build_menu_header_html("v0.14.0", L.menu_title_sub, v1.row + 1, v1.total_rows,
                                           v1.items_above, v1.items_below, v1.tab, v1.tab_names,
                                           VH_HTML_CAP - 1, L.ascii_nav);
        check(hdr1.find("ViceHUD Native v0.14.0") != std::string::npos &&
                  hdr1.find(L.tab_names[1]) != std::string::npos &&
                  hdr1.find(L.tab_names[2]) != std::string::npos &&
                  hdr1.size() <= VH_HTML_CAP - 1u,
              "R4 15A: Level-1 header displays brand and all top-level tabs");

        // Navigate to row 1 (Dialogue Subtitles) and verify submenu entry flag (no < > on row block!)
        send(VH_BTN_DOWN); send(0);
        auto v_entry = ctrl.build_view(cfg, L, true);
        check(v_entry.rows[1].is_submenu, "R4 15A: Dialogue Subtitles row marked as submenu entry");
        MenuRowInput ent_in[1] = {{v_entry.rows[1].label, v_entry.rows[1].value, true, true, false, L.ascii_nav}};
        auto ent_html = build_menu_row_block_html(ent_in, 1, 30, 30, false, "", "", "", VH_HTML_CAP - 1);
        check(ent_html.find("&lt; ") == std::string::npos, "R4 15A: submenu entry does not show < > adjustment brackets");

        // Enter submenu via RIGHT and keep holding RIGHT for 1200ms -> MUST NOT modify row 0!
        auto o_enter = send(VH_BTN_RIGHT, 100ULL);
        check(ctrl.current_submenu() == kSubmenuDialogue && !o_enter.config_changed,
              "R4 15B: RIGHT enters Dialogue Submenu cleanly");
        for (int hold = 0; hold < 12; ++hold) {
            auto o_hold = send(VH_BTN_RIGHT, 100ULL);
            check(!o_hold.config_changed && cfg.dialogue_renderer == "native",
                  "R4 15B: holding RIGHT past repeat delay after entering submenu NEVER modifies first item");
        }
        // Release RIGHT, then press & hold RIGHT -> normal edit and repeat resume!
        send(0, 100ULL);
        auto o_edit = send(VH_BTN_RIGHT, 100ULL);
        check(o_edit.config_changed && cfg.dialogue_renderer == "custom",
              "R4 15B: pressing RIGHT after release adjusts first item normally");
        send(0, 100ULL);

        // Verify Level-2 Header hides ALL top-level tabs and repeated brand/version!
        auto v2 = ctrl.build_view(cfg, L, true);
        check(v2.in_submenu && !v2.show_square_hint,
              "R4 15A: Standalone mode hides dead [Square] footer hint");
        auto hdr2 = build_menu_submenu_header_html(
            v2.submenu_parent, v2.submenu_title, v2.submenu_status,
            v2.row + 1, v2.total_rows, v2.items_above, v2.items_below,
            VH_HTML_CAP - 1, L.ascii_nav);
        check(hdr2.size() <= VH_HTML_CAP - 1u, "R4 15A: Level-2 header fits HTML budget");
        check(hdr2.find("ViceHUD Native") == std::string::npos && hdr2.find("v0.14.0") == std::string::npos,
              "R4 15A: Level-2 header omits repeated brand and version");
        check(hdr2.find(L.tab_names[1]) == std::string::npos &&
                  hdr2.find(L.tab_names[2]) == std::string::npos &&
                  hdr2.find(L.tab_names[3]) == std::string::npos,
              "R4 15A: Level-2 header completely hides unrelated Level-1 tabs");
        check(hdr2.find(L.tab_names[0]) != std::string::npos &&
                  hdr2.find(L.m_t0_label[1]) != std::string::npos,
              "R4 15A: Level-2 header shows parent breadcrumb and submenu title");
        if (L.ascii_nav) {
            check(hdr2.find("&lt; ") != std::string::npos && hdr2.find("‹") == std::string::npos,
                  "R4 15A: ASCII fallback uses glyph-safe '<' chevron");
        }
        // Submenu footer must NOT contain L1/R1
        check(L.menu_sub_footer.find("L1/R1") == std::string::npos &&
                  L.menu_sub_footer_std.find("L1/R1") == std::string::npos &&
                  L.menu_sub_footer_std.find("Square") == std::string::npos &&
                  L.menu_sub_footer_std.find("方块") == std::string::npos &&
                  L.menu_sub_footer_std.find("方塊") == std::string::npos,
              "R4 15A: Level-2 footer contains zero L1/R1 or dead Square prompts");

        // L1/R1 MUST NOT switch tabs inside submenu!
        send(VH_BTN_R1, 100ULL); send(0, 100ULL);
        send(VH_BTN_L1, 100ULL); send(0, 100ULL);
        check(ctrl.current_submenu() == kSubmenuDialogue && ctrl.build_view(cfg, L, true).tab == 0,
              "R4 15B: L1/R1 strictly ignored inside submenu");

        // Move to row 6 (line_gap), modify it, return via CIRCLE (held for 2 frames!) -> stays open, cursor back at row 1!
        for (int k = 0; k < 6; ++k) { send(VH_BTN_DOWN, 100ULL); send(0, 100ULL); }
        send(VH_BTN_RIGHT, 100ULL); send(0, 100ULL);
        check(std::fabs(cfg.bilingual_line_gap - 13.0f) < 1e-3f, "R4 15B: submenu modification recorded");
        send(VH_BTN_CIRCLE, 100ULL);
        send(VH_BTN_CIRCLE, 100ULL); // Still held -> must NOT close entire menu!
        send(0, 100ULL);
        auto v_back = ctrl.build_view(cfg, L, true);
        check(ctrl.is_open() && !v_back.in_submenu && v_back.tab == 0 && v_back.row == 1 &&
                  std::fabs(cfg.bilingual_line_gap - 13.0f) < 1e-3f && cfg.dialogue_renderer == "custom",
              "R4 15B: Circle exits submenu to General row 1 without closing menu or losing edits");
    }

    // 15C. Long-text truncation & HTML balance stress test for submenu header
    {
        auto long_hdr = build_menu_submenu_header_html(
            std::string(80, 'P'), std::string(120, 'T'), std::string(200, 'S'),
            10, 10, 2, 3, VH_HTML_CAP - 1, true);
        check(!long_hdr.empty() && long_hdr.size() <= VH_HTML_CAP - 1u &&
                  long_hdr.substr(long_hdr.size() - 11) == "</font></p>",
              "R4 15C: submenu header truncates extreme strings safely within HTML cap");
    }

    // 15D. Single-item Triangle reset + invalid-action protection
    {
        auto L = ViceLang::make_preset(LangPreset::ZhHans);
        ViceConfig cfg;
        cfg.menu_combo = 4;
        cfg.lyrics_font_scale = 2.0f;
        cfg.police_font_scale = 1.8f;
        cfg.bilingual_line_gap = 22.0f;
        cfg.npc_min_gain = 0.025f;
        cfg.npc_keep_gain = 0.012f;
        cfg.lyrics_banner = true;
        cfg.lyrics_station_keep = true;

        NativeMenuController ctrl;
        uint64_t t = 1000;
        auto tap = [&](uint32_t btns, bool supports_bg = true) {
            PadSample ps{};
            ps.connected = true;
            ps.buttons = btns;
            t += 400;
            auto o = ctrl.update(ps, true, cfg, L, t, supports_bg);
            ps.buttons = 0;
            t += 400;
            ctrl.update(ps, true, cfg, L, t, supports_bg);
            return o;
        };
        // Open menu
        {
            PadSample ps{}; ps.connected = true; ps.buttons = VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN;
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
        }

        // Pressing TRIANGLE on Tab 0 row 1 (Dialogue Subtitles submenu entry) -> no mutation, NO misleading success toast!
        tap(VH_BTN_DOWN);
        auto o_nop = tap(VH_BTN_TRIANGLE);
        auto v_nop = ctrl.build_view(cfg, L, true);
        check(!o_nop.config_changed && v_nop.toast.empty() &&
                  std::fabs(cfg.lyrics_font_scale - 2.0f) < 1e-3f &&
                  std::fabs(cfg.bilingual_line_gap - 22.0f) < 1e-3f,
              "R4 15D: Triangle on submenu entry does nothing and emits zero misleading toast");

        // Enter submenu, move to row 6 (line_gap=22), press TRIANGLE -> ONLY line_gap resets to 12!
        tap(VH_BTN_CROSS);
        for (int k = 0; k < 6; ++k) tap(VH_BTN_DOWN);
        auto o_gap = tap(VH_BTN_TRIANGLE);
        auto v_gap = ctrl.build_view(cfg, L, true);
        check(o_gap.config_changed && std::fabs(cfg.bilingual_line_gap - 12.0f) < 1e-3f &&
                  std::fabs(cfg.lyrics_font_scale - 2.0f) < 1e-3f &&
                  std::fabs(cfg.police_font_scale - 1.8f) < 1e-3f &&
                  std::fabs(cfg.npc_min_gain - 0.025f) < 1e-4f &&
                  v_gap.toast == L.menu_reset_item_toast && v_gap.toast_tone == MenuTone::Success,
              "R4 15D: Triangle restores ONLY line_gap=12 while preserving all other settings");

        // Press TRIANGLE on row 7 (backdrop) under 01.002.001 -> Error toast, NO success toast!
        tap(VH_BTN_DOWN, false);
        auto o_002 = tap(VH_BTN_TRIANGLE, false);
        auto v_002 = ctrl.build_view(cfg, L, false);
        check(!o_002.config_changed && v_002.toast == L.toast_bg_unsupported_002 &&
                  v_002.toast_tone == MenuTone::Error,
              "R4 15D: Triangle on 002-unsupported backdrop shows Error toast, never success");

        // Exit submenu, switch to Tab 1 (Lyrics), reset banner (row 4) -> restores both linked banner flags only
        tap(VH_BTN_CIRCLE);
        tap(VH_BTN_R1); // Tab 1
        for (int k = 0; k < 4; ++k) tap(VH_BTN_DOWN);
        auto o_ban = tap(VH_BTN_TRIANGLE);
        check(o_ban.config_changed && cfg.lyrics_banner && !cfg.lyrics_station_keep &&
                  std::fabs(cfg.lyrics_font_scale - 2.0f) < 1e-3f &&
                  std::fabs(cfg.police_font_scale - 1.8f) < 1e-3f,
              "R4 15D: Triangle on Lyrics banner restores both linked fields without touching scale");

        // Switch to Tab 3 (NPC), reset npc_min_gain (row 4) -> restores both npc_min_gain & npc_keep_gain only
        tap(VH_BTN_R1); // Tab 2
        tap(VH_BTN_R1); // Tab 3
        for (int k = 0; k < 4; ++k) tap(VH_BTN_DOWN);
        auto o_npc = tap(VH_BTN_TRIANGLE);
        check(o_npc.config_changed && std::fabs(cfg.npc_min_gain - 0.045f) < 1e-4f &&
                  std::fabs(cfg.npc_keep_gain - 0.022f) < 1e-4f &&
                  std::fabs(cfg.police_font_scale - 1.8f) < 1e-3f,
              "R4 15D: Triangle on NPC gain restores linked keep_gain without touching other tabs");
    }
}

// R4 P0/P2: Song banner fade-out -> Always On recovery (Savues PR #3 e9bb4925),
// dynamic value-aware descriptions, and external lang/*.ini override compatibility.
void test_16_r4_banner_reload_dynamic_desc_and_lang_ini() {
    using namespace vicehud_bar;
    using namespace vicehud_menu;
    using namespace vicehud_lang;
    using namespace vicehud_html;

    // 16A. Song banner hot-reload state matrix (integrating Savues PR #3 commit e9bb4925)
    check(resolve_banner_reload_action(true, true, true, false, false, 0ULL, true) == BannerReloadAction::ShowPersistent,
          "R4 16A: faded-out banner + switch to Always On brings banner back immediately");
    check(resolve_banner_reload_action(true, true, true, false, false, 0ULL, false) == BannerReloadAction::None,
          "R4 16A: no active song content stays hidden even in Always On");
    check(resolve_banner_reload_action(true, true, true, true, false, 5000ULL, true) == BannerReloadAction::ShowPersistent,
          "R4 16A: visible cut-in banner + switch to Always On upgrades to persistent");
    check(resolve_banner_reload_action(true, true, false, true, false, 0ULL, true) == BannerReloadAction::RefreshCutinTimer,
          "R4 16A: visible persistent banner + switch to Cut-in arms 6.5s hide timer");
    check(resolve_banner_reload_action(true, true, false, true, true, 0ULL, true) == BannerReloadAction::RefreshInPlace,
          "R4 16A: interlude banner preserves interlude state without premature timeout on config reload");
    check(resolve_banner_reload_action(true, false, false, true, false, 0ULL, true) == BannerReloadAction::Hide,
          "R4 16A: disabling banner hides visible banner smoothly");
    check(resolve_banner_reload_action(false, true, true, true, false, 0ULL, true) == BannerReloadAction::Hide,
          "R4 16A: disabling lyrics hides visible banner smoothly");

    // 16B. Dynamic value-aware descriptions & semantic tones across all 3 languages
    for (auto preset : {LangPreset::ZhHans, LangPreset::ZhHant, LangPreset::En}) {
        auto L = ViceLang::make_preset(preset);
        ViceConfig cfg;
        cfg.menu_combo = 4;
        NativeMenuController ctrl;
        uint64_t t = 1000;
        auto tap = [&](uint32_t btns, bool bg = true) {
            PadSample ps{}; ps.connected = true; ps.buttons = btns;
            t += 400; ctrl.update(ps, true, cfg, L, t, bg);
            ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, bg);
        };
        {
            PadSample ps{}; ps.connected = true; ps.buttons = VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN;
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
        }
        tap(VH_BTN_DOWN); tap(VH_BTN_CROSS); // Enter submenu, row 0 = Native
        auto v_nat = ctrl.build_view(cfg, L, true);
        check(std::string(v_nat.selected_desc) == L.desc_ren_native && v_nat.desc_tone == MenuTone::Info,
              "R4 16B: native renderer shows native dynamic description");

        tap(VH_BTN_RIGHT); // Custom standalone
        auto v_cus = ctrl.build_view(cfg, L, true);
        check(std::string(v_cus.selected_desc) == L.desc_ren_custom,
              "R4 16B: custom renderer switches description dynamically");

        tap(VH_BTN_DOWN); // row 1 = translated
        check(std::string(ctrl.build_view(cfg, L, true).selected_desc) == L.desc_lang_trans, "R4 16B: translated desc");
        tap(VH_BTN_RIGHT); // original
        check(std::string(ctrl.build_view(cfg, L, true).selected_desc) == L.desc_lang_orig, "R4 16B: original desc");
        tap(VH_BTN_RIGHT); // bilingual
        check(std::string(ctrl.build_view(cfg, L, true).selected_desc) == L.desc_lang_bil, "R4 16B: bilingual desc");

        tap(VH_BTN_DOWN); // row 2 = bottom
        check(std::string(ctrl.build_view(cfg, L, true).selected_desc) == L.desc_pos_bot, "R4 16B: bottom desc");
        tap(VH_BTN_RIGHT); // top
        check(std::string(ctrl.build_view(cfg, L, true).selected_desc) == L.desc_pos_top, "R4 16B: top desc");

        // Bottom + Independent -> Warning tone!
        tap(VH_BTN_LEFT);  // back to bottom
        tap(VH_BTN_DOWN);  // row 3 = yield
        check(std::string(ctrl.build_view(cfg, L, true).selected_desc) == L.desc_story_yield, "R4 16B: yield desc");
        tap(VH_BTN_RIGHT); // independent at bottom -> overlap risk warning tone!
        auto v_risk = ctrl.build_view(cfg, L, true);
        check(std::string(v_risk.selected_desc) == L.desc_story_overlap && v_risk.desc_tone == MenuTone::Warning,
              "R4 16B: bottom+independent shows Warning tone and overlap description");

        // External lang.ini custom override takes precedence over built-in dynamic description!
        L.apply_kv("sub_3_desc", "Custom community description");
        check(std::string(ctrl.build_view(cfg, L, true).selected_desc) == "Custom community description",
              "R4 16B: explicit external lang.ini desc override takes precedence");
    }

    // 16C. Verify footer HTML emits distinct semantic colors for Success / Warning / Error
    {
        auto f_ok   = build_menu_footer_html("OK", "", "Hint", VH_HTML_CAP - 1, MenuTone::Success);
        auto f_warn = build_menu_footer_html("Warn", "", "Hint", VH_HTML_CAP - 1, MenuTone::Warning);
        auto f_err  = build_menu_footer_html("Err", "", "Hint", VH_HTML_CAP - 1, MenuTone::Error);
        check(f_ok.find("#65DBA2") != std::string::npos &&
                  f_warn.find("#FFD28A") != std::string::npos &&
                  f_err.find("#FF7D89") != std::string::npos,
              "R4 16C: footer renders distinct R4 palette colors for Success/Warning/Error");
    }
}

// R5 R4-P1-01: Active editing module preview preservation (controller + layout combined integration test)
void test_17_r5_p101_active_module_preview_preservation() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;
    using namespace vicehud_menu;
    using namespace vicehud_lang;

    auto police_clear = [](const MenuCardGeometry& mg, float px, float pw) {
        if (!mg.show_police_preview) return true;
        return (mg.x >= px + pw + 18.0f + kMenuSideClearance - 0.5f) ||
               (mg.x + mg.w <= px - 14.0f - kMenuSideClearance + 0.5f);
    };
    auto lyrics_clear = [](const MenuCardGeometry& mg, float lx) {
        if (!mg.show_lyrics_preview) return true;
        return (mg.x >= lx + kMenuLyricsPreviewW + kMenuSideClearance - 0.5f) ||
               (mg.x + mg.w <= lx - kMenuSideClearance + 0.5f);
    };

    auto eval_layout = [&](const NativeMenuController& ctrl, const ViceConfig& cfg, const ViceLang& L) {
        const auto ms = ctrl.build_view(cfg, L, true);
        const auto eff = cfg.effective_dialogue(true, true);
        const auto pol = resolve_menu_preview_policy(ms.tab, ms.submenu, cfg.enabled, cfg.lyrics_enabled, eff.use_standalone_bar());
        const auto focus = resolve_menu_edit_focus(ms.tab, ms.submenu);
        const float pw = std::min(1500.0f, 728.0f * std::max(1.0f, cfg.police_font_scale));
        return compute_menu_card_geometry(L.wide_menu, cfg.police_x, pw, cfg.lyrics_x,
                                          ms.visible_count, ms.has_peek_next, pol.want_dialogue,
                                          eff.effective_anchor, {}, pol.want_police, pol.want_lyrics, ms.tab, focus);
    };

    // 17A. Lyrics tab across X = 2480 / 2460 / 2440 / 2000 for BOTH normal (zh-Hans) & wide (en) menus
    for (auto preset : {LangPreset::ZhHans, LangPreset::En}) {
        const auto L = ViceLang::make_preset(preset);
        ViceConfig cfg;
        cfg.menu_combo = 4;
        NativeMenuController ctrl;
        uint64_t t = 1000;
        auto tap = [&](uint32_t btns) {
            PadSample ps{}; ps.connected = true; ps.buttons = btns;
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
        };
        {
            PadSample ps{}; ps.connected = true; ps.buttons = VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN;
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
        }
        tap(VH_BTN_R1); // Tab 1 (Lyrics)
        check(ctrl.build_view(cfg, L, true).tab == 1, "R5 17A: on Tab 1 Lyrics");

        for (float lx : {2600.0f, 2480.0f, 2460.0f, 2440.0f, 2000.0f}) {
            cfg.lyrics_x = lx;
            auto mg = eval_layout(ctrl, cfg, L);
            check(mg.show_lyrics_preview && lyrics_clear(mg, lx),
                  "R5 17A: Lyrics preview stays visible with zero overlap across 2600/2480/2460/2440/2000");
            check(mg.x >= kMenuSafeLeft - 0.5f && mg.x + mg.w <= kMenuSafeRight + 0.5f,
                  "R5 17A: shifted menu stays inside safe bounds");
            check(std::fabs(cfg.lyrics_x - lx) < 1e-3f, "R5 17A: real user lyrics_x never mutated");
            if (lx == 2600.0f) {
                check(!mg.horizontal_avoidance_active && std::fabs(mg.x + mg.w * 0.5f - 1920.0f) < 0.5f,
                      "R5 17A: non-colliding lyrics_x keeps upscaled Standard menu centered at 1920");
            } else {
                check(mg.horizontal_avoidance_active && !mg.show_police_preview,
                      "R5 17A: colliding lyrics_x hides auxiliary police and applies temporary minimal avoidance");
            }
        }

        // Leave Lyrics tab -> back to Tab 0 (General) with lyrics_x still at 2000 -> MUST restore exact center (1920, 1080)!
        tap(VH_BTN_L1);
        auto mg_back = eval_layout(ctrl, cfg, L);
        check(!mg_back.horizontal_avoidance_active &&
                  std::fabs(mg_back.x + mg_back.w * 0.5f - 1920.0f) < 0.5f &&
                  std::fabs(mg_back.y + mg_back.h * 0.5f - 1080.0f) < 0.5f &&
                  !mg_back.show_lyrics_preview,
              "R5 17A: exiting Lyrics tab restores exact (1920, 1080) center and hides colliding auxiliary lyrics");
    }

    // 17B. Police tab across font_scale = 1.0 / 1.5 / 1.8 / 2.0 / 2.5 (police_x=86) for normal & wide menus
    for (auto preset : {LangPreset::ZhHans, LangPreset::En}) {
        const auto L = ViceLang::make_preset(preset);
        ViceConfig cfg;
        cfg.menu_combo = 4;
        cfg.police_x = 86.0f;
        cfg.lyrics_x = 2480.0f;
        NativeMenuController ctrl;
        uint64_t t = 1000;
        auto tap = [&](uint32_t btns) {
            PadSample ps{}; ps.connected = true; ps.buttons = btns;
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
        };
        {
            PadSample ps{}; ps.connected = true; ps.buttons = VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN;
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            t += 400; ctrl.update(ps, true, cfg, L, t, true);
            ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
        }
        tap(VH_BTN_R1); // Tab 1
        tap(VH_BTN_R1); // Tab 2 (Police)
        check(ctrl.build_view(cfg, L, true).tab == 2, "R5 17B: on Tab 2 Police");

        for (float sc : {1.0f, 1.5f, 1.8f, 2.0f, 2.5f}) {
            cfg.police_font_scale = sc;
            const float pw = std::min(1500.0f, 728.0f * std::max(1.0f, sc));
            auto mg = eval_layout(ctrl, cfg, L);
            check(mg.show_police_preview && police_clear(mg, cfg.police_x, pw),
                  "R5 17B: Police preview stays visible with zero overlap across 1.0/1.5/1.8/2.0/2.5");
            check(std::fabs(cfg.police_font_scale - sc) < 1e-3f, "R5 17B: real police_font_scale never mutated");
            if (sc <= 1.5f) {
                check(!mg.horizontal_avoidance_active && std::fabs(mg.x + mg.w * 0.5f - 1920.0f) < 0.5f,
                      "R5 17B: non-colliding police scale keeps menu centered at 1920");
            } else {
                check(mg.horizontal_avoidance_active && !mg.show_lyrics_preview,
                      "R5 17B: colliding police scale (1.8/2.0/2.5) hides auxiliary lyrics and shifts minimally right");
            }
        }

        // Leave Police tab -> back to Tab 0 (General) with scale=2.5 -> MUST restore exact (1920, 1080) center!
        cfg.lyrics_x = 2600.0f; // clear of upscaled Standard (1160/1220 px)
        tap(VH_BTN_L1); tap(VH_BTN_L1);
        auto mg_gen = eval_layout(ctrl, cfg, L);
        check(!mg_gen.horizontal_avoidance_active &&
                  std::fabs(mg_gen.x + mg_gen.w * 0.5f - 1920.0f) < 0.5f &&
                  std::fabs(mg_gen.y + mg_gen.h * 0.5f - 1080.0f) < 0.5f &&
                  !mg_gen.show_police_preview && mg_gen.show_lyrics_preview,
              "R5 17B: returning to Tab 0 General restores exact (1920, 1080) center & hides colliding auxiliary police");
    }
}

// R5 R4-P1-02: Real controller cross-page transitions with Custom Y=900
// Ensures saved Custom Y NEVER keeps Level-1 General/NPC menus off-center!
void test_18_r5_p102_custom_y_cross_page_centering() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;
    using namespace vicehud_menu;
    using namespace vicehud_lang;

    const auto L = ViceLang::make_preset(LangPreset::ZhHans);
    ViceConfig cfg;
    cfg.menu_combo = 4;
    cfg.dialogue_renderer = "custom";
    cfg.dialogue_pos_preset = "custom";
    cfg.dialogue_bar_y = 900.0f;
    cfg.clamp_all();

    NativeMenuController ctrl;
    uint64_t t = 1000;
    auto tap = [&](uint32_t btns) {
        PadSample ps{}; ps.connected = true; ps.buttons = btns;
        t += 400; ctrl.update(ps, true, cfg, L, t, true);
        ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
    };
    auto eval_page = [&]() {
        const auto ms = ctrl.build_view(cfg, L, true);
        const auto eff = cfg.effective_dialogue(true, true);
        const auto pol = resolve_menu_preview_policy(ms.tab, ms.submenu, cfg.enabled, cfg.lyrics_enabled, eff.use_standalone_bar());
        const auto focus = resolve_menu_edit_focus(ms.tab, ms.submenu);
        DialoguePreviewBounds pb{};
        if (pol.want_dialogue) {
            bool vis[2] = {true, true};
            float hs[2] = {91.0f, 91.0f};
            auto lay = solve_dialogue_bar_layout(eff.effective_anchor, eff.effective_y,
                                                 cfg.bilingual_font_scale, cfg.bilingual_line_gap, vis, hs);
            pb = compute_dialogue_preview_bounds(lay, vis, hs, eff.backdrop_effective);
        }
        const float pw = std::min(1500.0f, 728.0f * std::max(1.0f, cfg.police_font_scale));
        return compute_menu_card_geometry(L.wide_menu, cfg.police_x, pw, cfg.lyrics_x,
                                          ms.visible_count, ms.has_peek_next, pol.want_dialogue,
                                          eff.effective_anchor, pb, pol.want_police, pol.want_lyrics, ms.tab, focus);
    };

    // 1. Open menu directly with saved dialogue_bar_y=900 -> Tab 0 General MUST start at exact (1920, 1080)!
    {
        PadSample ps{}; ps.connected = true; ps.buttons = VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN;
        t += 400; ctrl.update(ps, true, cfg, L, t, true);
        t += 400; ctrl.update(ps, true, cfg, L, t, true);
        ps.buttons = 0; t += 400; ctrl.update(ps, true, cfg, L, t, true);
    }
    auto mg_open = eval_page();
    check(std::fabs(mg_open.x + mg_open.w * 0.5f - 1920.0f) < 0.5f &&
              std::fabs(mg_open.y + mg_open.h * 0.5f - 1080.0f) < 0.5f &&
              !mg_open.vertical_avoidance_active && !mg_open.show_dialogue_preview,
          "R5 18: opening menu on Tab 0 General with saved Custom Y=900 stays exact (1920, 1080) & hides colliding auxiliary preview");

    // 2. Enter Dialogue Submenu -> move to row 5 (Custom Pos Y) -> temporary vertical avoidance keeps Y=900 preview visible!
    tap(VH_BTN_DOWN);  // row 1: Dialogue Subtitles
    tap(VH_BTN_CROSS); // enter submenu
    for (int k = 0; k < 5; ++k) tap(VH_BTN_DOWN); // row 5: Custom Pos Y
    check(ctrl.current_submenu() == kSubmenuDialogue && ctrl.build_view(cfg, L, true).row == 5, "R5 18: on sub row 5");
    auto mg_sub_y = eval_page();
    check(mg_sub_y.vertical_avoidance_active && mg_sub_y.show_dialogue_preview &&
              std::fabs(mg_sub_y.x + mg_sub_y.w * 0.5f - 1920.0f) < 0.5f,
          "R5 18: Dialogue Submenu row 5 engages temporary vertical avoidance with Y=900 preview visible");

    // 3. Move to row 6 (Line Gap) inside Dialogue Submenu -> dialogue preview stays visible with 0 overlap!
    tap(VH_BTN_DOWN);
    auto mg_sub_gap = eval_page();
    check(mg_sub_gap.vertical_avoidance_active && mg_sub_gap.show_dialogue_preview,
          "R5 18: Dialogue Submenu row 6 keeps dialogue preview visible while editing dialogue bar");

    // 4. Press CIRCLE to return to Tab 0 General -> MUST restore exact center (1920, 1080) immediately!
    tap(VH_BTN_CIRCLE);
    auto v_back = ctrl.build_view(cfg, L, true);
    check(ctrl.is_open() && !v_back.in_submenu && v_back.tab == 0 && v_back.row == 1,
          "R5 18: Circle returned to Tab 0 General row 1");
    auto mg_back = eval_page();
    check(std::fabs(mg_back.x + mg_back.w * 0.5f - 1920.0f) < 0.5f &&
              std::fabs(mg_back.y + mg_back.h * 0.5f - 1080.0f) < 0.5f &&
              !mg_back.vertical_avoidance_active && !mg_back.show_dialogue_preview &&
              std::fabs(cfg.dialogue_bar_y - 900.0f) < 1e-3f,
          "R5 18: returning to Tab 0 General restores exact (1920, 1080) without mutating real dialogue_bar_y=900");

    // 5. Cycle through Tab 1 (Lyrics), Tab 2 (Police), Tab 3 (NPC) -> ALL stay vertically centered at Y=1080
    //    (and horizontally centered at X=1920 when not actively avoiding a colliding side preview)!
    for (int expect_tab : {1, 2, 3}) {
        tap(VH_BTN_R1);
        check(ctrl.build_view(cfg, L, true).tab == expect_tab, "R5 18: cycled tab");
        auto mg_t = eval_page();
        check(std::fabs(mg_t.y + mg_t.h * 0.5f - 1080.0f) < 0.5f &&
                  !mg_t.vertical_avoidance_active && !mg_t.show_dialogue_preview,
              "R5 18: all Level-1 tabs stay vertically centered at Y=1080 with saved Custom Y=900");
        if (!mg_t.horizontal_avoidance_active) {
            check(std::fabs(mg_t.x + mg_t.w * 0.5f - 1920.0f) < 0.5f,
                  "R5 18: Level-1 tabs without active side-preview avoidance stay horizontally centered at X=1920");
        }
    }

    // 6. When saved position does NOT collide (e.g. Top Y=150), Tab 0 General & Tab 3 NPC stay centered AND show auxiliary dialogue!
    cfg.dialogue_pos_preset = "top";
    cfg.clamp_all();
    auto mg_npc_top = eval_page();
    check(std::fabs(mg_npc_top.y + mg_npc_top.h * 0.5f - 1080.0f) < 0.5f &&
              !mg_npc_top.vertical_avoidance_active && mg_npc_top.show_dialogue_preview,
          "R5 18: non-colliding Top preset keeps auxiliary dialogue visible on centered Tab 3");
}

// R5 R4-P2-01: Exclusive Triangle reset — eliminates conflict with held direction key-repeat & simultaneous CROSS
void test_19_r5_p201_triangle_repeat_conflict() {
    using namespace vicehud_menu;
    using namespace vicehud_lang;
    using namespace vicehud_html;

    const auto L = ViceLang::make_preset(LangPreset::ZhHans);
    ViceConfig cfg;
    cfg.menu_combo = 4;
    cfg.lyrics_y = 600.0f;         // sentinel other option (must remain untouched)
    cfg.police_font_scale = 1.4f;  // sentinel other tab option (must remain untouched)
    cfg.bilingual_line_gap = 18.0f;// sentinel submenu option (must remain untouched)
    cfg.clamp_all();

    NativeMenuController ctrl;
    uint64_t t = 1000;
    auto send = [&](uint32_t btns, uint64_t dt = 100ULL, bool supports_bg = true) {
        PadSample ps{};
        ps.connected = true;
        ps.buttons = btns;
        t += dt;
        return ctrl.update(ps, true, cfg, L, t, supports_bg);
    };
    auto tap = [&](uint32_t btns, bool supports_bg = true) {
        auto o = send(btns, 400ULL, supports_bg);
        send(0u, 100ULL, supports_bg);
        return o;
    };

    // Open menu -> Tab 1 (Lyrics) -> row 8 (Lyrics Pos X, default 2480)
    send(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400ULL);
    send(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400ULL);
    send(0u, 100ULL);
    tap(VH_BTN_R1);
    for (int k = 0; k < 8; ++k) tap(VH_BTN_DOWN);
    check(ctrl.build_view(cfg, L, true).tab == 1 && ctrl.build_view(cfg, L, true).row == 8, "R5 19: on Lyrics Pos X");

    // 1. Exact repro: Hold LEFT into active key-repeat, then press TRIANGLE on a repeat-due frame!
    send(VH_BTN_LEFT, 100ULL); // 2480 -> 2460 (repeat armed at t+320)
    send(VH_BTN_LEFT, 350ULL); // repeat #1 -> 2440
    send(VH_BTN_LEFT, 100ULL); // repeat #2 -> 2420
    check(std::fabs(cfg.lyrics_x - 2420.0f) < 1e-3f, "R5 19 (1): LEFT entered repeat at 2420");

    // Repeat is due again (dt=100 >= 80) AND user presses TRIANGLE while still holding LEFT!
    auto o_tri_l = send(VH_BTN_LEFT | VH_BTN_TRIANGLE, 100ULL);
    auto v_tri_l = ctrl.build_view(cfg, L, true);
    check(o_tri_l.config_changed && std::fabs(cfg.lyrics_x - 2480.0f) < 1e-3f &&
              v_tri_l.toast == L.menu_reset_item_toast && v_tri_l.toast_tone == MenuTone::Success,
          "R5 19 (1): LEFT hold + TRIANGLE restores exact default 2480 (NOT 2460) and matches toast");

    // 2. Continue holding LEFT for 600ms after reset -> MUST stay at 2480 without repeating!
    for (int f = 0; f < 6; ++f) {
        auto o_hold = send(VH_BTN_LEFT, 100ULL);
        check(!o_hold.config_changed && std::fabs(cfg.lyrics_x - 2480.0f) < 1e-3f,
              "R5 19 (2): continuing to hold LEFT after reset never mutates restored 2480");
    }

    // 3. Release LEFT, then press & hold LEFT again -> normal adjustment & key-repeat resume cleanly!
    send(0u, 100ULL);
    auto o_after_rel = send(VH_BTN_LEFT, 100ULL);
    check(o_after_rel.config_changed && std::fabs(cfg.lyrics_x - 2460.0f) < 1e-3f,
          "R5 19 (3): pressing LEFT after release adjusts normally to 2460");
    send(VH_BTN_LEFT, 350ULL);
    check(std::fabs(cfg.lyrics_x - 2440.0f) < 1e-3f, "R5 19 (3): key-repeat resumes cleanly after release");
    send(0u, 100ULL);

    // 4. RIGHT long-hold repeating + TRIANGLE -> restores exact 2480 and gates held RIGHT
    send(VH_BTN_RIGHT, 100ULL); // 2460
    send(VH_BTN_RIGHT, 350ULL); // 2480
    send(VH_BTN_RIGHT, 100ULL); // 2500
    send(VH_BTN_RIGHT, 100ULL); // 2520
    check(std::fabs(cfg.lyrics_x - 2520.0f) < 1e-3f, "R5 19 (4): RIGHT repeating at 2520");
    auto o_tri_r = send(VH_BTN_RIGHT | VH_BTN_TRIANGLE, 100ULL);
    check(o_tri_r.config_changed && std::fabs(cfg.lyrics_x - 2480.0f) < 1e-3f,
          "R5 19 (4): RIGHT hold + TRIANGLE restores exact 2480");
    auto o_hold_r = send(VH_BTN_RIGHT, 400ULL);
    check(!o_hold_r.config_changed && std::fabs(cfg.lyrics_x - 2480.0f) < 1e-3f,
          "R5 19 (4): held RIGHT after reset stays gated at 2480");
    send(0u, 100ULL);

    // 5. TRIANGLE + CROSS on exact same frame -> restores 2480 (CROSS does NOT add +20!)
    cfg.lyrics_x = 2200.0f;
    auto o_tc = send(VH_BTN_TRIANGLE | VH_BTN_CROSS, 100ULL);
    check(o_tc.config_changed && std::fabs(cfg.lyrics_x - 2480.0f) < 1e-3f,
          "R5 19 (5): simultaneous TRIANGLE + CROSS restores exact 2480 without +20 corruption");
    send(0u, 100ULL);

    // 6. Sentinel unrelated options untouched + unsupported/non-resettable items keep exact prompts
    check(std::fabs(cfg.lyrics_y - 600.0f) < 1e-3f &&
              std::fabs(cfg.police_font_scale - 1.4f) < 1e-3f &&
              std::fabs(cfg.bilingual_line_gap - 18.0f) < 1e-3f,
          "R5 19 (6): resetting lyrics_x never touches unrelated options");

    // Back to Tab 0 row 1 (submenu entry): RIGHT + TRIANGLE same frame -> does NOT enter submenu, zero misleading toast
    tap(VH_BTN_L1);
    tap(VH_BTN_DOWN);
    auto o_sub_nop = send(VH_BTN_RIGHT | VH_BTN_TRIANGLE, 100ULL);
    check(!o_sub_nop.config_changed && ctrl.current_submenu() == 0 && ctrl.build_view(cfg, L, true).toast.empty(),
          "R5 19 (6): TRIANGLE + RIGHT on submenu entry neither enters submenu nor emits misleading toast");
    send(0u, 100ULL);

    // Enter submenu -> row 7 (backdrop) on 01.002.001: RIGHT + TRIANGLE -> Error toast, never success toast
    tap(VH_BTN_CROSS, false);
    for (int k = 0; k < 7; ++k) tap(VH_BTN_DOWN, false);
    auto o_002 = send(VH_BTN_RIGHT | VH_BTN_TRIANGLE, 100ULL, false);
    auto v_002 = ctrl.build_view(cfg, L, false);
    check(!o_002.config_changed && !cfg.bilingual_bg &&
              v_002.toast == L.toast_bg_unsupported_002 && v_002.toast_tone == MenuTone::Error,
          "R5 19 (6): TRIANGLE + RIGHT on 002-unsupported backdrop keeps Error toast");
}

void test_20_v014_p2_locale_aware_safe_text_and_kana_filter() {
    using vicehud_html::ScriptLocale;
    using vicehud_html::is_scaleform_safe_text;
    using vicehud_html::resolve_game_script_locale;

    // 1. Exact GitHub Issue #6 repro cases under Chinese game locale ($font0 lacks kana glyphs)
    const std::string jp_repro = "私に見せてあげる";
    const std::string jp_v150_1 = "灼熱が照らしてるbooty";
    const std::string jp_v150_2 = "なんかこの感じ久しぶり";
    const std::string jp_kata   = "踊らす 俺いつでもガチ";
    const std::string jp_hw     = "ｶﾀｶﾅ";
    const std::string jp_prol   = "ラーメン";
    const std::string zh_ok     = "就让我为你展示吧";
    const std::string zh_punct  = "「测试」——你好，世界！";
    const std::string en_ok     = "Blinding Lights - Café & El Niño";
    const std::string ko_ok     = "안녕하세요 반갑습니다";
    const std::string ru_ok     = "Привет, мир!";
    const std::string pt_ok     = "Olá, São Paulo — ação!";

    check(!is_scaleform_safe_text(jp_repro, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects hiragana (Issue #6 repro)");
    check(!is_scaleform_safe_text(jp_v150_1, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects mixed kanji+kana+ASCII");
    check(!is_scaleform_safe_text(jp_v150_2, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects pure hiragana");
    check(!is_scaleform_safe_text(jp_kata, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects katakana");
    check(!is_scaleform_safe_text(jp_hw, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects halfwidth katakana");
    check(!is_scaleform_safe_text(jp_prol, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects katakana prolonged sound mark");
    check(!is_scaleform_safe_text(ko_ok, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects Korean Hangul");
    check(!is_scaleform_safe_text(ru_ok, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale rejects Russian Cyrillic");
    check(is_scaleform_safe_text(zh_ok, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale accepts Hanzi");
    check(is_scaleform_safe_text(zh_punct, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale accepts CJK & fullwidth punctuation");
    check(is_scaleform_safe_text(en_ok, ScriptLocale::Chinese),
          "v0.14 P2: Chinese locale accepts ASCII and Latin-Extended");

    // 2. Non-Chinese game locales allow their own script and reject foreign tofu
    check(is_scaleform_safe_text(jp_repro, ScriptLocale::Japanese) &&
              is_scaleform_safe_text(jp_kata, ScriptLocale::Japanese) &&
              is_scaleform_safe_text(jp_hw, ScriptLocale::Japanese),
          "v0.14 P2: Japanese locale allows kanji + hiragana + katakana");
    check(is_scaleform_safe_text(ko_ok, ScriptLocale::Korean) &&
              !is_scaleform_safe_text(jp_repro, ScriptLocale::Korean) &&
              !is_scaleform_safe_text(zh_ok, ScriptLocale::Korean),
          "v0.14 P2: Korean locale allows Hangul and rejects kana/hanzi");
    check(is_scaleform_safe_text(ru_ok, ScriptLocale::Cyrillic) &&
              !is_scaleform_safe_text(jp_repro, ScriptLocale::Cyrillic),
          "v0.14 P2: Cyrillic locale allows Russian and rejects kana");
    check(is_scaleform_safe_text(pt_ok, ScriptLocale::Latin) &&
              !is_scaleform_safe_text(zh_ok, ScriptLocale::Latin) &&
              !is_scaleform_safe_text(jp_repro, ScriptLocale::Latin),
          "v0.14 P2: Latin locale allows accented Portuguese/English and rejects CJK/kana");

    // 3. Rendered HTML & height estimation stay completely tofu-free and gap-free
    std::string lyr_zh = vicehud_html::build_lyric_html(
        zh_ok, jp_repro, 35, 26, true, "#FFFFFF", "#CBD5E1", 639, ScriptLocale::Chinese);
    check(lyr_zh.find(zh_ok) != std::string::npos && lyr_zh.find(jp_repro) == std::string::npos,
          "v0.14 P2: lyric HTML omits kana secondary line in Chinese locale");
    std::string lyr_ja = vicehud_html::build_lyric_html(
        zh_ok, jp_repro, 35, 26, true, "#FFFFFF", "#CBD5E1", 639, ScriptLocale::Japanese);
    check(lyr_ja.find(jp_repro) != std::string::npos,
          "v0.14 P2: lyric HTML preserves kana secondary line in Japanese locale");

    auto dlg_zh = vicehud_html::build_tagged_bilingual_html(
        "center", "路人", "#86EFAC", 40, "#FFFFFF", zh_ok, 30, "#CBD5E1",
        jp_repro, true, 639, ScriptLocale::Chinese);
    check(dlg_zh.kept_en.empty() && dlg_zh.html.find(jp_repro) == std::string::npos,
          "v0.14 P2: standalone dialogue HTML omits kana secondary line in Chinese locale");

    const float h_single = vicehud_bar::estimate_dialogue_line_height(
        "路人", zh_ok, "", 40, 30, 2160.0f, ScriptLocale::Chinese);
    const float h_kana_filtered = vicehud_bar::estimate_dialogue_line_height(
        "路人", zh_ok, jp_repro, 40, 30, 2160.0f, ScriptLocale::Chinese);
    check(std::fabs(h_single - h_kana_filtered) < 0.5f,
          "v0.14 P2: filtered kana secondary line adds zero phantom height");

    // 4. Original-Only mode falls back cleanly to translation when original would render as tofu
    const auto orig_fb = vicehud_dialogue::resolve_dialogue_text(
        vicehud_dialogue::DialogueLangMode::Original, zh_ok, jp_repro, false);
    check(!orig_fb.skip && orig_fb.primary == zh_ok && orig_fb.secondary.empty(),
          "v0.14 P2: Original-Only mode falls back to translation when original is unrenderable");
    const auto bil_fb = vicehud_dialogue::resolve_dialogue_text(
        vicehud_dialogue::DialogueLangMode::Bilingual, zh_ok, jp_repro, false);
    check(!bil_fb.skip && bil_fb.primary == zh_ok && !bil_fb.want_bilingual && bil_fb.secondary.empty(),
          "v0.14 P2: Bilingual mode cleanly drops unrenderable kana secondary");

    // 5. Game script locale resolution respects .vhi tag even if ui_lang=en
    check(resolve_game_script_locale("Veyra-2026.12.7-v1.5.0:zh-Hans", "en", false) == ScriptLocale::Chinese,
          "v0.14 P2: zh-Hans .vhi stays Chinese font locale even with ui_lang=en");
    check(resolve_game_script_locale("Veyra-2026.12.7-v1.5.0:zh-Hant", "en", false) == ScriptLocale::Chinese,
          "v0.14 P2: zh-Hant .vhi stays Chinese font locale");
    check(resolve_game_script_locale("Veyra-2026.12.7:ko", "en", false) == ScriptLocale::Korean,
          "v0.14 P2: :ko .vhi resolves to Korean script locale");
    check(resolve_game_script_locale("Veyra-2026.12.7:ru", "en", false) == ScriptLocale::Cyrillic,
          "v0.14 P2: :ru .vhi resolves to Cyrillic script locale");
    check(resolve_game_script_locale("Veyra-2026.12.7:pt-BR", "en", false) == ScriptLocale::Latin,
          "v0.14 P2: :pt-BR .vhi resolves to Latin script locale");
    check(resolve_game_script_locale("Veyra-2026.12.7", "ja", true) == ScriptLocale::Japanese,
          "v0.14 P2: custom lang.ini code=ja resolves to Japanese script locale");
}

void test_21_v014_p3_npc_multi_speaker_colors() {
    using namespace vicehud_npc_style;
    check(std::string(palette_for_slot(0).native_hc_hash) == "30a77f66" &&
              std::string(palette_for_slot(0).hex_color) == "#86EFAC",
          "v0.14 P3: Slot 0 uses COLOR_GREEN / #86EFAC");
    check(std::string(palette_for_slot(1).native_hc_hash) == "561646e4" &&
              std::string(palette_for_slot(1).hex_color) == "#F9A8D4",
          "v0.14 P3: Slot 1 uses binary-verified COLOR_PINK / #F9A8D4");

    const uint64_t kA = make_npc_speaker_key(0, 101, 2, false);
    const uint64_t kA_next_clip = make_npc_speaker_key(0, 101, 5, false);
    check(kA == kA_next_clip, "v0.14 P3: same bank across clips yields identical speaker key");
    const uint64_t kSameBank1 = make_npc_speaker_key(0, 101, 2, true);
    const uint64_t kSameBank2 = make_npc_speaker_key(0, 101, 5, true);
    check(kSameBank1 != kSameBank2, "v0.14 P3: concurrent same-bank speakers disambiguate by slot");
    const uint64_t kPed1 = make_npc_speaker_key(0x70001000ULL, 101, 2, false);
    const uint64_t kPed2 = make_npc_speaker_key(0x70002000ULL, 101, 5, false);
    check(kPed1 != kPed2, "v0.14 P3: verified CPed pointers distinguish same-bank speakers");

    NpcSpeakerColorAssigner asgn;
    const uint64_t kB = make_npc_speaker_key(0, 202, 4, false);
    const uint64_t kC = make_npc_speaker_key(0, 303, 6, false);

    check(asgn.assign(kA, 1000ULL, true) == 0, "v0.14 P3: solo speaker A gets Slot 0");
    check(asgn.assign(kA, 3500ULL, true) == 0, "v0.14 P3: speaker A keeps Slot 0 after short pause");
    check(asgn.assign(kB, 4000ULL, true, kA) == 1, "v0.14 P3: second speaker B gets Slot 1");
    check(asgn.assign(kA, 5000ULL, true, kB) == 0, "v0.14 P3: alternating back to A stays Slot 0");
    check(asgn.assign(kB, 6000ULL, true, kA) == 1, "v0.14 P3: alternating back to B stays Slot 1");
    check(asgn.assign(kC, 6500ULL, true, kB) == 0, "v0.14 P3: 3rd speaker C protects active B and takes Slot 0");
    check(asgn.assign(kB, 6600ULL, true, kC) == 1, "v0.14 P3: active B keeps Slot 1 intact");
    check(asgn.assign(kB, 20000ULL, true) == 0, "v0.14 P3: after >8s expiry solo speaker resets cleanly to Slot 0");
    check(asgn.assign(kA, 20100ULL, false, kB) == 0 && asgn.assign(kB, 20100ULL, false, kA) == 0,
          "v0.14 P3: disabled toggle forces Slot 0 for every speaker");

    ViceConfig cfg{};
    check(cfg.npc_speaker_colors, "v0.14 P3: npc_speaker_colors defaults to true");
    check(cfg.apply_json("{\"npc_speaker_colors\":false}") && !cfg.npc_speaker_colors,
          "v0.14 P3: JSON sets npc_speaker_colors=false");
    check(!cfg.apply_json("{\"npc_speaker_colors\":\"yes\"}") && !cfg.npc_speaker_colors,
          "v0.14 P3: JSON rejects non-boolean npc_speaker_colors");
    check(cfg.to_json().find("\"npc_speaker_colors\":false") != std::string::npos,
          "v0.14 P3: to_json serializes npc_speaker_colors");

    auto head_html = vicehud_html::build_npc_head_html("你好", "Hello", 36, 26, true, 639,
                                                       vicehud_html::ScriptLocale::Chinese, "#F9A8D4", false);
    check(head_html.html.find("#F9A8D4") != std::string::npos &&
              head_html.html.find("| ") != std::string::npos &&
              head_html.html.find("●") == std::string::npos &&
              head_html.html.size() <= 639u,
          "v0.14 P3: dual overhead bubble uses GTA-VI-safe ASCII accent bar without U+25CF (VI glyph)");
}

// v0.14.0 Phase 4: 4K Menu UI/UX Redesign (Compact/Standard/Large presets, full-row focus rect + self-calibration,
// refined switch/action states, and safe 2-step Reset All Defaults while keeping TRIANGLE single-item reset).
void test_22_v014_p4_menu_redesign_sizes_focus_and_reset_all() {
    using namespace vicehud_bar;
    using namespace vicehud_menu;
    using namespace vicehud_lang;
    using namespace vicehud_html;

    // 1. Config persistence & strict JSON validation for menu_size
    {
        ViceConfig c{};
        check(c.menu_size == "standard", "v0.14 P4: default menu_size is standard");
        check(c.apply_json("{\"menu_size\":\"large\"}") && c.menu_size == "large", "v0.14 P4: JSON accepts large");
        check(c.apply_json("{\"menu_size\":\"compact\"}") && c.menu_size == "compact", "v0.14 P4: JSON accepts compact");
        check(!c.apply_json("{\"menu_size\":\"giant\"}") && c.menu_size == "compact", "v0.14 P4: JSON rejects invalid enum without mutation");
        check(!c.apply_json("{\"menu_size\":2}") && c.menu_size == "compact", "v0.14 P4: JSON rejects numeric menu_size");
        c.apply_kv("menu_size", "LARGE");
        check(c.menu_size == "large", "v0.14 P4: INI apply_kv normalizes case");
        c.apply_kv("menu_size", "bogus");
        check(c.menu_size == "standard", "v0.14 P4: INI apply_kv falls back to standard");
        check(c.to_json().find("\"menu_size\":\"standard\"") != std::string::npos, "v0.14 P4: to_json emits menu_size");
    }

    // 2. All 3 MenuSizePresets stay strictly centered at (1920, 1080) with monotonic sizing & safe bounds
    for (bool wide : {false, true}) {
        const auto gc = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2480.0f, 10, false, false,
                                                   vicehud_dialogue::DialogueAnchor::Bottom, {}, true, true, 0,
                                                   MenuEditFocus::None, MenuSizePreset::Compact);
        const auto gs = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2480.0f, 10, false, false,
                                                   vicehud_dialogue::DialogueAnchor::Bottom, {}, true, true, 0,
                                                   MenuEditFocus::None, MenuSizePreset::Standard);
        const auto gl = compute_menu_card_geometry(wide, 86.0f, 728.0f, 2480.0f, 10, false, false,
                                                   vicehud_dialogue::DialogueAnchor::Bottom, {}, true, true, 0,
                                                   MenuEditFocus::None, MenuSizePreset::Large);
        check(gc.w < gs.w && gs.w < gl.w, "v0.14 P4: menu width strictly grows Compact < Standard < Large");
        check(gc.h < gs.h && gs.h < gl.h, "v0.14 P4: menu height strictly grows Compact < Standard < Large");
        for (const auto& g : {gc, gs, gl}) {
            const float cx = g.x + g.w * 0.5f;
            const float cy = g.y + g.h * 0.5f;
            check(std::fabs(cx - 1920.0f) <= 1.0f, "v0.14 P4: preset centered horizontally at 1920");
            check(std::fabs(cy - 1080.0f) <= 1.0f, "v0.14 P4: preset centered vertically at 1080");
            check(g.x >= kMenuSafeLeft && g.x + g.w <= kMenuSafeRight &&
                  g.y >= kMenuSafeTop && g.y + g.h <= kMenuSafeBot,
                  "v0.14 P4: preset card strictly within safe 4K margins");
        }
    }

    // 2B. Verify upscaled TV display preset metrics (Compact = former Standard, Standard = former Large, Large = XL 4K TV)
    {
        const auto mc = get_menu_size_metrics(MenuSizePreset::Compact);
        const auto ms = get_menu_size_metrics(MenuSizePreset::Standard);
        const auto ml = get_menu_size_metrics(MenuSizePreset::Large);
        check(mc.card_w_normal == 1000.0f && mc.row_sz_normal == 30 && mc.est_line_h == 37.0f,
              "v0.14 P4 TV upscale: Compact matches previous Standard (1000px, 30pt)");
        check(ms.card_w_normal == 1160.0f && ms.row_sz_normal == 36 && ms.est_line_h == 44.0f,
              "v0.14 P4 TV upscale: Standard matches previous Large (1160px, 36pt)");
        check(ml.card_w_normal == 1480.0f && ml.card_w_wide == 1580.0f &&
                  ml.row_sz_normal == 48 && ml.row_sz_wide == 44 && ml.est_line_h == 59.0f,
              "v0.14 P4 TV upscale: Large delivers XL 4K living-room TV scale (1480/1580px, 48/44pt)");
    }

    // 3. Focus highlight rect & Scaleform line-height self-calibration across all 3 presets and rows 0..9
    check(std::fabs(calibrate_menu_line_height(114.0f, MenuSizePreset::Compact, 37.0f) - 38.0f) < 0.01f,
          "v0.14 P4: Compact calibrates line height as measured_2row_h / 3.0 (38px)");
    check(std::fabs(calibrate_menu_line_height(135.0f, MenuSizePreset::Standard, 44.0f) - 45.0f) < 0.01f,
          "v0.14 P4: Standard calibrates line height as measured_2row_h / 3.0 (45px)");
    check(std::fabs(calibrate_menu_line_height(180.0f, MenuSizePreset::Large, 59.0f) - 60.0f) < 0.01f,
          "v0.14 P4: Large calibrates line height as measured_2row_h / 3.0 (60px)");
    check(std::fabs(calibrate_menu_line_height(500.0f, MenuSizePreset::Standard, 44.0f) - 44.0f) < 0.01f,
          "v0.14 P4: rejects out-of-band measured_h");
    check(std::fabs(calibrate_menu_line_height(std::numeric_limits<float>::quiet_NaN(), MenuSizePreset::Standard, 44.0f) - 44.0f) < 0.01f,
          "v0.14 P4: rejects NaN measured_h");

    for (MenuSizePreset preset : {MenuSizePreset::Compact, MenuSizePreset::Standard, MenuSizePreset::Large}) {
        const auto sm = get_menu_size_metrics(preset);
        const auto mg = compute_menu_card_geometry(false, 86.0f, 728.0f, 2480.0f, 10, false, false,
                                                   vicehud_dialogue::DialogueAnchor::Bottom, {}, false, false, 1,
                                                   MenuEditFocus::None, preset);
        float prev_y = -1.0f;
        for (int r = 0; r < 10; ++r) {
            const auto fr_no_sb = compute_menu_focus_rect(mg, r, 10, sm.est_line_h, preset, false);
            const auto fr_sb    = compute_menu_focus_rect(mg, r, 10, sm.est_line_h, preset, true);
            check(fr_no_sb.valid && fr_sb.valid, "v0.14 P4: focus rect valid for all rows");
            check(fr_no_sb.bar_x == fr_no_sb.bg_x && fr_no_sb.bar_w == 6.0f && fr_no_sb.bar_h == fr_no_sb.bg_h,
                  "v0.14 P4: left cyan bar aligns with focus plate");
            check(fr_sb.bg_w < fr_no_sb.bg_w, "v0.14 P4: scrollbar reserves right padding cleanly");
            check(fr_no_sb.bg_y >= mg.y + mg.header_h + 3.5f &&
                  fr_no_sb.bg_y + fr_no_sb.bg_h <= mg.y + mg.h - mg.footer_h - 3.5f,
                  "v0.14 P4: focus rect stays strictly inside menu body band");
            check(fr_no_sb.bg_y > prev_y, "v0.14 P4: focus rect advances monotonically down rows 0..9");
            prev_y = fr_no_sb.bg_y;
        }
    }

    // 4. Controller: Row 4 Menu Display Size & Row 5 2-Step Confirmed Reset All Defaults
    ViceConfig cfg{};
    cfg.menu_combo = 4; // L1+R1+Down
    cfg.lyrics_x = 2220.0f;
    cfg.police_font_scale = 1.60f;
    const ViceLang L = ViceLang::make_preset(LangPreset::ZhHans);
    NativeMenuController ctrl;
    uint64_t t = 1000;
    auto send_pad = [&](uint32_t btns, uint64_t dt = 40) {
        t += dt;
        PadSample ps{};
        ps.connected = true;
        ps.buttons = btns;
        return ctrl.update(ps, true, cfg, L, t, true);
    };
    auto tap = [&](uint32_t btn) {
        auto r = send_pad(btn, 40);
        send_pad(0, 40);
        return r;
    };

    // Open menu
    send_pad(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400);
    send_pad(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400);
    send_pad(0, 40);
    check(ctrl.is_open(), "v0.14 P4: controller opens");

    // Navigate to Row 4 (Menu Display Size): standard -> large -> compact, then TRIANGLE resets ONLY menu_size
    for (int i = 0; i < 4; ++i) tap(VH_BTN_DOWN);
    check(ctrl.build_view(cfg, L, true).row == 4, "v0.14 P4: cursor on Row 4 (menu_size)");
    tap(VH_BTN_RIGHT);
    check(cfg.menu_size == "large", "v0.14 P4: RIGHT cycles standard -> large");
    tap(VH_BTN_RIGHT);
    check(cfg.menu_size == "compact", "v0.14 P4: RIGHT cycles large -> compact");
    tap(VH_BTN_TRIANGLE);
    check(cfg.menu_size == "standard" && cfg.lyrics_x == 2220.0f,
          "v0.14 P4: TRIANGLE on Row 4 restores only menu_size without touching lyrics_x");

    // Navigate to Row 5 (Reset All Defaults)
    tap(VH_BTN_DOWN);
    auto v5 = ctrl.build_view(cfg, L, true);
    check(v5.row == 5 && v5.rows[5].is_action && !v5.rows[5].action_armed,
          "v0.14 P4: Row 5 renders as unarmed action row");

    // TRIANGLE, LEFT, RIGHT must be strict no-ops on Row 5
    auto o_tri = tap(VH_BTN_TRIANGLE);
    auto o_l   = tap(VH_BTN_LEFT);
    auto o_r   = tap(VH_BTN_RIGHT);
    check(!o_tri.config_changed && !o_l.config_changed && !o_r.config_changed &&
          !ctrl.is_reset_all_armed() && cfg.lyrics_x == 2220.0f,
          "v0.14 P4: TRIANGLE/LEFT/RIGHT cannot arm or trigger Reset All");

    // First CROSS arms confirmation; holding CROSS across multiple frames does NOT double-fire
    auto o_arm = send_pad(VH_BTN_CROSS, 40);
    check(!o_arm.config_changed && ctrl.is_reset_all_armed() && cfg.lyrics_x == 2220.0f,
          "v0.14 P4: first CROSS arms confirmation without mutating config");
    auto v5_armed = ctrl.build_view(cfg, L, true);
    check(v5_armed.rows[5].action_armed && v5_armed.toast == L.toast_reset_all_confirm &&
          v5_armed.toast_tone == MenuTone::Warning,
          "v0.14 P4: armed state shows warning toast and armed badge");
    send_pad(VH_BTN_CROSS, 400); // still held -> gated, must NOT reset!
    check(ctrl.is_reset_all_armed() && cfg.lyrics_x == 2220.0f,
          "v0.14 P4: holding CROSS cannot trigger 2nd confirmation");
    send_pad(0, 40);

    // Pressing CIRCLE while armed cancels confirmation WITHOUT closing menu
    auto o_cancel = tap(VH_BTN_CIRCLE);
    check(ctrl.is_open() && !o_cancel.closed_now && !ctrl.is_reset_all_armed() && cfg.lyrics_x == 2220.0f,
          "v0.14 P4: CIRCLE cancels armed Reset All cleanly without closing menu");

    // Timeout auto-disarms after 4000ms
    tap(VH_BTN_CROSS);
    check(ctrl.is_reset_all_armed(), "v0.14 P4: re-armed");
    send_pad(0, 4100);
    check(!ctrl.is_reset_all_armed(), "v0.14 P4: 4s timeout auto-disarms");

    // Moving UP cancels arming
    tap(VH_BTN_CROSS);
    check(ctrl.is_reset_all_armed(), "v0.14 P4: armed before UP");
    tap(VH_BTN_UP);
    check(!ctrl.is_reset_all_armed() && ctrl.build_view(cfg, L, true).row == 4,
          "v0.14 P4: navigating away cancels armed state");

    // Second CROSS within 4s executes full reset cleanly
    tap(VH_BTN_DOWN);
    tap(VH_BTN_CROSS);
    auto o_exec = tap(VH_BTN_CROSS);
    check(o_exec.config_changed && !ctrl.is_reset_all_armed() &&
          cfg.lyrics_x == 2480.0f && cfg.police_font_scale == 1.0f && cfg.menu_combo == 0 && cfg.menu_size == "standard",
          "v0.14 P4: 2nd CROSS restores all factory defaults cleanly");
    check(ctrl.build_view(cfg, L, true).toast == L.toast_reset_all_done &&
          ctrl.build_view(cfg, L, true).toast_tone == MenuTone::Success,
          "v0.14 P4: emits success toast after Reset All");

    // 5. Multi-language HTML cap & refined switch/action badge checks across all 3 presets
    for (LangPreset lp : {LangPreset::ZhHans, LangPreset::ZhHant, LangPreset::En}) {
        const ViceLang lang = ViceLang::make_preset(lp);
        for (MenuSizePreset preset : {MenuSizePreset::Compact, MenuSizePreset::Standard, MenuSizePreset::Large}) {
            const auto sm = get_menu_size_metrics(preset);
            const int rsz = lang.wide_menu ? sm.row_sz_wide : sm.row_sz_normal;
            MenuRowInput rows[2]{
                {lang.m_t0_label[0], lang.val_on, true, false, false, lang.ascii_nav, true, false, false, false},
                {lang.m_t0_label[2], lang.val_off, false, false, false, lang.ascii_nav, false, true, false, false},
            };
            std::string blk = build_menu_row_block_html(rows, 2, rsz, rsz, false, "", "", "", VH_HTML_CAP - 1);
            check(!blk.empty() && blk.size() <= VH_HTML_CAP - 1, "v0.14 P4: row block fits HTML cap across presets & langs");
            check(blk.find("●") == std::string::npos && blk.find("○") == std::string::npos &&
                      blk.find("* ") == std::string::npos && blk.find("o ") == std::string::npos,
                  "v0.14 P4 PS5 live-fix: bool rows omit U+25CF (VI glyph) / U+25CB (tofu box) / ASCII dot prefixes");
            check(blk.find("#65DBA2") != std::string::npos && blk.find("#8FA3B8") != std::string::npos,
                  "v0.14 P4 PS5 live-fix: bool rows still distinguish ON (#65DBA2) vs OFF (#8FA3B8) cleanly via color");
            const std::string expect_outer = "<font face=\"$font0\" size=\"" + std::to_string(rsz) + "\">";
            check(blk.find(expect_outer) != std::string::npos && blk.find("<br/> <br/>") != std::string::npos,
                  "v0.14 P4 PS5 live-fix: outer font sets row size & blank separator preserves full line height in Scaleform");

            MenuRowInput armed_sel[1]{
                {lang.menu_reset_all_label, lang.val_reset_all_confirm, true, false, false, lang.ascii_nav, false, false, true, true},
            };
            std::string ablk = build_menu_row_block_html(armed_sel, 1, rsz, rsz, false, "", "", "", VH_HTML_CAP - 1);
            check(ablk.find("#FFD28A") != std::string::npos && ablk.size() <= VH_HTML_CAP - 1,
                  "v0.14 P4: armed Reset All row uses warning #FFD28A highlight");
        }
    }
}

// v0.14.0 Phase 5: Menu horizontal avoidance directional hysteresis (fixes R5 P2 police_x 1166 -> 1186 jump)
// and pure EaseOutCubic focus glide + page/submenu transition planner (including reduced_motion gating).
void test_23_v014_p5_avoidance_hysteresis_and_animations() {
    using namespace vicehud_bar;
    using namespace vicehud_dialogue;

    // 1. Exact R5 P2 repro (1000px Compact preset): police_font_scale = 2.5x (pw = 1500 px), dragging police_x across 1166 -> 1186 -> 1226
    // MUST stay smoothly on the Right side with ZERO jump to X=136 (center 636)!
    {
        MenuAvoidanceState av{};
        const float pw = 1500.0f;
        // Start from default police_x = 86 (forces Right side) and sweep up past midpoint 1166..1226
        auto g_start = compute_menu_card_geometry(false, 86.0f, pw, 2480.0f, 5, false, false,
                                                  DialogueAnchor::Bottom, {}, true, true, 2,
                                                  MenuEditFocus::Police, MenuSizePreset::Compact, &av);
        check(g_start.horizontal_avoidance_active && g_start.show_police_preview &&
              av.last_side == MenuAvoidSide::Right,
              "v0.14 P5: police_x=86 at 2.5x establishes Right avoidance side");

        auto g1166 = compute_menu_card_geometry(false, 1166.0f, pw, 2480.0f, 5, false, false,
                                                DialogueAnchor::Bottom, {}, true, true, 2,
                                                MenuEditFocus::Police, MenuSizePreset::Compact, &av);
        auto g1186 = compute_menu_card_geometry(false, 1186.0f, pw, 2480.0f, 5, false, false,
                                                DialogueAnchor::Bottom, {}, true, true, 2,
                                                MenuEditFocus::Police, MenuSizePreset::Compact, &av);
        auto g1206 = compute_menu_card_geometry(false, 1206.0f, pw, 2480.0f, 5, false, false,
                                                DialogueAnchor::Bottom, {}, true, true, 2,
                                                MenuEditFocus::Police, MenuSizePreset::Compact, &av);
        auto g1226 = compute_menu_card_geometry(false, 1226.0f, pw, 2480.0f, 5, false, false,
                                                DialogueAnchor::Bottom, {}, true, true, 2,
                                                MenuEditFocus::Police, MenuSizePreset::Compact, &av);

        check(av.last_side == MenuAvoidSide::Right, "v0.14 P5: hysteresis stays on Right across 1166..1226");
        check(std::fabs((g1186.x - g1166.x) - 20.0f) <= 1.0f,
              "v0.14 P5: police_x 1166 -> 1186 shifts smoothly by +20px (no 3220 -> 636 jump!)");
        check(std::fabs((g1206.x - g1186.x) - 20.0f) <= 1.0f &&
              std::fabs((g1226.x - g1206.x) - 20.0f) <= 1.0f,
              "v0.14 P5: continuous smooth tracking up to 1226");

        // At 1246, Right side genuinely cannot fit 1000px ([2800..3792] = 992px < 1000px) -> clean single switch to Left
        auto g1246 = compute_menu_card_geometry(false, 1246.0f, pw, 2480.0f, 5, false, false,
                                                DialogueAnchor::Bottom, {}, true, true, 2,
                                                MenuEditFocus::Police, MenuSizePreset::Compact, &av);
        check(av.last_side == MenuAvoidSide::Left && g1246.x + g1246.w <= 1246.0f - 14.0f - kMenuSideClearance + 0.5f,
              "v0.14 P5: switches cleanly to Left when Right side runs out of room");

        // Dragging BACK 1226 -> 1186 -> 1166 -> 1146 stays stably on Left (symmetric hysteresis -> zero flicker!)
        for (float px : {1226.0f, 1186.0f, 1166.0f, 1146.0f}) {
            auto gb = compute_menu_card_geometry(false, px, pw, 2480.0f, 5, false, false,
                                                 DialogueAnchor::Bottom, {}, true, true, 2,
                                                 MenuEditFocus::Police, MenuSizePreset::Compact, &av);
            check(av.last_side == MenuAvoidSide::Left && gb.show_police_preview &&
                  gb.x + gb.w <= px - 14.0f - kMenuSideClearance + 0.5f,
                  "v0.14 P5: reverse drag across midpoint stays stably on Left without flip-flop");
        }

        // Returning to centered page (Tab 0 General) resets hysteresis state cleanly
        auto g_center = compute_menu_card_geometry(false, 1166.0f, pw, 2480.0f, 6, false, false,
                                                   DialogueAnchor::Bottom, {}, true, true, 0,
                                                   MenuEditFocus::None, MenuSizePreset::Compact, &av);
        check(!g_center.horizontal_avoidance_active && av.last_side == MenuAvoidSide::None &&
              std::fabs(g_center.x + g_center.w * 0.5f - 1920.0f) <= 0.5f,
              "v0.14 P5: returning to centered page clears hysteresis state");
    }
    // 1B. Upscaled Standard (1160px) directional hysteresis across midpoint at 1.8x police scale (pw=1310px)
    {
        MenuAvoidanceState av_std{};
        const float pw = 1310.0f;
        auto g0 = compute_menu_card_geometry(false, 86.0f, pw, 2600.0f, 5, false, false,
                                             DialogueAnchor::Bottom, {}, true, true, 2,
                                             MenuEditFocus::Police, MenuSizePreset::Standard, &av_std);
        check(g0.horizontal_avoidance_active && av_std.last_side == MenuAvoidSide::Right,
              "v0.14 P5 Standard: establishes Right avoidance side cleanly");
        auto g1 = compute_menu_card_geometry(false, 1246.0f, pw, 2600.0f, 5, false, false,
                                             DialogueAnchor::Bottom, {}, true, true, 2,
                                             MenuEditFocus::Police, MenuSizePreset::Standard, &av_std);
        auto g2 = compute_menu_card_geometry(false, 1266.0f, pw, 2600.0f, 5, false, false,
                                             DialogueAnchor::Bottom, {}, true, true, 2,
                                             MenuEditFocus::Police, MenuSizePreset::Standard, &av_std);
        check(av_std.last_side == MenuAvoidSide::Right && std::fabs((g2.x - g1.x) - 20.0f) <= 1.0f,
              "v0.14 P5 Standard: smooth +20px tracking across midpoint without side flip");
    }

    // 2. Smooth EaseOutCubic Focus Glide & Page/Submenu Transitions + reduced_motion gating
    {
        MenuAnimTracker tr{};
        // Frame 0 (initial open): no glide, no page slide
        auto p0 = plan_menu_frame_animation(tr, 0, 0, 0, 0, 1420.0f, 478.0f, true, 620.0f, false);
        check(!p0.glide_focus && !p0.animate_page_rows && !p0.page_changed,
              "v0.14 P5: first open frame appears cleanly without unwanted slide");

        // Same-page cursor move row 0 -> row 1: triggers 95ms focus glide from 620.0f
        auto p1 = plan_menu_frame_animation(tr, 0, 0, 1, 0, 1420.0f, 478.0f, true, 694.0f, false);
        check(p1.glide_focus && p1.focus_dur_ms == 95u && std::fabs(p1.focus_from_y - 620.0f) < 0.01f &&
              !p1.animate_page_rows,
              "v0.14 P5: same-page row move triggers 95ms EaseOutCubic focus glide");

        // Value change on same row (same focus_y): zero animation re-trigger
        auto p_same = plan_menu_frame_animation(tr, 0, 0, 1, 0, 1420.0f, 478.0f, true, 694.0f, false);
        check(!p_same.glide_focus && !p_same.animate_page_rows,
              "v0.14 P5: value edit on same row never re-triggers focus glide or page fade");

        // Enter Dialogue Submenu: snaps focus bar (no cross-page glide) + subtle 110ms +18px slide/fade on rows
        auto p_sub = plan_menu_frame_animation(tr, 0, 1, 0, 0, 1420.0f, 200.0f, true, 340.0f, false);
        check(p_sub.page_changed && !p_sub.glide_focus && p_sub.animate_page_rows &&
              p_sub.row_dur_ms == 110u && p_sub.row_from_dx > 0.0f && p_sub.row_from_alpha < 0.8f,
              "v0.14 P5: entering submenu slides rows gently from right without cross-page focus glide");

        // Back out of submenu: slides gently from left (-18px)
        auto p_back = plan_menu_frame_animation(tr, 0, 0, 1, 0, 1420.0f, 478.0f, true, 694.0f, false);
        check(p_back.page_changed && !p_back.glide_focus && p_back.animate_page_rows &&
              p_back.row_from_dx < 0.0f,
              "v0.14 P5: returning from submenu slides rows gently from left");

        // Tab switch forward (0 -> 1) vs backward (1 -> 0)
        auto p_fwd = plan_menu_frame_animation(tr, 1, 0, 0, 0, 1420.0f, 200.0f, true, 340.0f, false);
        check(p_fwd.animate_page_rows && p_fwd.row_from_dx > 0.0f, "v0.14 P5: R1 forward tab slides from right");
        auto p_rev = plan_menu_frame_animation(tr, 0, 0, 0, 0, 1420.0f, 478.0f, true, 620.0f, false);
        check(p_rev.animate_page_rows && p_rev.row_from_dx < 0.0f, "v0.14 P5: L1 backward tab slides from left");

        // Card relocation on same page (e.g. avoidance shift or size preset change): snaps focus bar immediately
        auto p_shift = plan_menu_frame_animation(tr, 0, 0, 0, 0, 1340.0f, 400.0f, true, 540.0f, false);
        check(!p_shift.glide_focus && !p_shift.animate_page_rows,
              "v0.14 P5: card move/resize snaps focus bar so it never lags behind panel");

        // reduced_motion = true strictly disables ALL menu glides and row slides (0 ms)
        auto p_rm_row = plan_menu_frame_animation(tr, 0, 0, 1, 0, 1340.0f, 400.0f, true, 620.0f, true);
        auto p_rm_tab = plan_menu_frame_animation(tr, 1, 0, 0, 0, 1420.0f, 200.0f, true, 340.0f, true);
        check(!p_rm_row.glide_focus && p_rm_row.focus_dur_ms == 0u &&
              !p_rm_tab.animate_page_rows && p_rm_tab.row_dur_ms == 0u && p_rm_tab.row_from_dx == 0.0f,
              "v0.14 P5: reduced_motion strictly disables focus glide & page transitions");
    }
}

// v0.14.0 R2 Independent Cross-Review Fixes (P1-01..03 & P2-01..05)
void test_24_v014_r2_review_fixes() {
    using namespace vicehud_menu;
    using namespace vicehud_lang;
    using namespace vicehud_bar;
    using namespace vicehud_npc_style;
    using namespace vicehud_dialogue;
    using namespace vicehud_html;
    using namespace vicehud_recovery;

    // 1. P1-01 & P2-02: Reset All Defaults combo-key / held-key protection + reset_all_triggered lang refresh contract
    {
        ViceConfig cfg{};
        cfg.menu_combo = 4;
        cfg.lyrics_x = 2220.0f;
        cfg.ui_lang = "en";
        const ViceLang L_en = ViceLang::load_resolved(cfg.ui_lang, "Veyra-2026.12.7-v1.5.0:zh-Hans", "");
        check(L_en.active_code == "en", "R2 P2-02: forced ui_lang=en active before reset");
        NativeMenuController ctrl;
        uint64_t t = 1000;
        auto send_pad = [&](uint32_t btns, uint64_t dt = 40) {
            t += dt;
            PadSample ps{};
            ps.connected = true;
            ps.buttons = btns;
            return ctrl.update(ps, true, cfg, L_en, t, true);
        };
        auto tap = [&](uint32_t btn) {
            auto r = send_pad(btn, 40);
            send_pad(0, 40);
            return r;
        };

        // Open menu and navigate to General Row 5 (Reset All Defaults)
        send_pad(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400);
        send_pad(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400);
        send_pad(0, 40);
        for (int i = 0; i < 5; ++i) tap(VH_BTN_DOWN);
        check(ctrl.build_view(cfg, L_en, true).row == 5, "R2 P1-01: cursor on Row 5");

        // Exact R1 repro: Arm -> press UP + CROSS simultaneously -> MUST cancel, NEVER reset!
        tap(VH_BTN_CROSS);
        check(ctrl.is_reset_all_armed(), "R2 P1-01: armed before UP+CROSS");
        auto o_up_cross = send_pad(VH_BTN_UP | VH_BTN_CROSS, 40);
        send_pad(0, 40);
        check(!o_up_cross.config_changed && !o_up_cross.reset_all_triggered && !ctrl.is_reset_all_armed() &&
              cfg.lyrics_x == 2220.0f && cfg.ui_lang == "en",
              "R2 P1-01: UP + CROSS cancels confirmation without executing Reset All");

        // Return to Row 5 and test every cancel combo (DOWN+CROSS, LEFT+CROSS, RIGHT+CROSS, SQUARE+CROSS, TRIANGLE+CROSS)
        tap(VH_BTN_DOWN);
        for (uint32_t combo : {VH_BTN_DOWN | VH_BTN_CROSS, VH_BTN_LEFT | VH_BTN_CROSS,
                               VH_BTN_RIGHT | VH_BTN_CROSS, VH_BTN_SQUARE | VH_BTN_CROSS,
                               VH_BTN_TRIANGLE | VH_BTN_CROSS}) {
            // Re-position cleanly to Row 5
            while (ctrl.build_view(cfg, L_en, true).row != 5) tap(VH_BTN_DOWN);
            tap(VH_BTN_CROSS);
            check(ctrl.is_reset_all_armed(), "R2 P1-01: armed before cancel combo");
            auto oc = send_pad(combo, 40);
            send_pad(0, 40);
            check(!oc.config_changed && !oc.reset_all_triggered && !ctrl.is_reset_all_armed() &&
                  cfg.lyrics_x == 2220.0f && cfg.ui_lang == "en",
                  "R2 P1-01: combo button with CROSS cancels confirmation cleanly");
        }

        // Held directional key + CROSS on Row 5 must neither confirm nor re-arm!
        while (ctrl.build_view(cfg, L_en, true).row != 5) tap(VH_BTN_DOWN);
        tap(VH_BTN_CROSS);
        check(ctrl.is_reset_all_armed(), "R2 P1-01: armed before held LEFT");
        send_pad(VH_BTN_LEFT, 40); // cancels arming
        check(!ctrl.is_reset_all_armed(), "R2 P1-01: LEFT cancels arming");
        auto o_held = send_pad(VH_BTN_LEFT | VH_BTN_CROSS, 40); // LEFT still held + CROSS pressed
        send_pad(0, 40);
        check(!o_held.config_changed && !o_held.reset_all_triggered && !ctrl.is_reset_all_armed() &&
              cfg.lyrics_x == 2220.0f && cfg.ui_lang == "en",
              "R2 P1-01: CROSS pressed while direction key held neither arms nor resets");

        // Clean standalone 1st CROSS -> release -> standalone 2nd CROSS executes Reset All + signals language refresh!
        tap(VH_BTN_CROSS);
        check(ctrl.is_reset_all_armed(), "R2 P1-01: clean standalone 1st CROSS arms");
        auto o_ok = tap(VH_BTN_CROSS);
        check(o_ok.config_changed && o_ok.reset_all_triggered && !ctrl.is_reset_all_armed() &&
              cfg.lyrics_x == 2480.0f && cfg.ui_lang == "auto",
              "R2 P1-01/P2-02: clean 2nd standalone CROSS resets all defaults & sets reset_all_triggered");

        // Verify caller language & script locale resync after reset_all_triggered
        const ViceLang L_after = ViceLang::load_resolved(cfg.ui_lang, "Veyra-2026.12.7-v1.5.0:zh-Hans", "");
        const ScriptLocale loc_after = resolve_game_script_locale("Veyra-2026.12.7-v1.5.0:zh-Hans", L_after.active_code, L_after.custom_loaded);
        check(L_after.active_code == "zh-Hans" && loc_after == ScriptLocale::Chinese,
              "R2 P2-02: refreshing active lang after Reset All restores zh-Hans + Chinese script locale");
    }

    // 2. P1-02: 3+ NPC speakers post-routing pairwise color assignment (visible Heads & Bars NEVER collide)
    {
        NpcSpeakerColorAssigner assigner;
        const uint64_t kA = make_npc_speaker_key(0x1001ULL, 10, 0, false);
        const uint64_t kB = make_npc_speaker_key(0x1002ULL, 11, 1, false);
        const uint64_t kC = make_npc_speaker_key(0x1003ULL, 12, 2, false);
        const uint64_t kD = make_npc_speaker_key(0x1004ULL, 13, 3, false);

        // Exact R1 repro: A -> Bar, B -> Head 0, C -> Head 1 across 3 consecutive frames
        int first_b = -1, first_c = -1;
        for (int f = 0; f < 3; ++f) {
            std::vector<NpcRoutedSpeaker> routed = {
                {kA, NpcRoutedKind::Bar, -1},
                {kB, NpcRoutedKind::Head, 0},
                {kC, NpcRoutedKind::Head, 1},
            };
            auto cols = assign_routed_npc_colors(assigner, routed, 10000ULL + static_cast<uint64_t>(f) * 50ULL, true);
            check(cols.size() == 3 && cols[1] != cols[2],
                  "R2 P1-02: two visible Head speakers (B, C) strictly get distinct colors across all frames");
            if (f == 0) { first_b = cols[1]; first_c = cols[2]; }
            check(cols[1] == first_b && cols[2] == first_c,
                  "R2 P1-02: visible Head pair (B, C) preserves sticky bindings without color swap");
        }

        // Hidden / culled 4th speaker D MUST NOT steal or alter visible Head pair (B, C) colors
        {
            std::vector<NpcRoutedSpeaker> routed = {
                {kD, NpcRoutedKind::Hidden, -1},
                {kA, NpcRoutedKind::Bar, -1},
                {kB, NpcRoutedKind::Head, 0},
                {kC, NpcRoutedKind::Head, 1},
            };
            auto cols = assign_routed_npc_colors(assigner, routed, 10500ULL, true);
            check(cols[2] == first_b && cols[3] == first_c && cols[2] != cols[3],
                  "R2 P1-02: hidden candidate D never steals colors from visible Head pair (B, C)");
        }

        // When one Head speaker leaves (C leaves) and D enters Head 1, B keeps its existing color & D gets the opposite!
        {
            std::vector<NpcRoutedSpeaker> routed = {
                {kB, NpcRoutedKind::Head, 0},
                {kD, NpcRoutedKind::Head, 1},
            };
            auto cols = assign_routed_npc_colors(assigner, routed, 11000ULL, true);
            check(cols[0] == first_b && cols[1] == (1 - first_b),
                  "R2 P1-02: surviving Head speaker keeps sticky color; new partner gets strictly opposite color");
        }

        // Pure Bar mode (0 Heads) with 3 Bar speakers: top 2 distinct Bar speakers get distinct colors!
        {
            NpcSpeakerColorAssigner bar_assigner;
            std::vector<NpcRoutedSpeaker> routed = {
                {kA, NpcRoutedKind::Bar, -1},
                {kB, NpcRoutedKind::Bar, -1},
                {kC, NpcRoutedKind::Bar, -1},
            };
            auto cols = assign_routed_npc_colors(bar_assigner, routed, 20000ULL, true);
            check(cols[0] != cols[1], "R2 P1-02: top 2 visible Bar speakers strictly get distinct colors");
            auto cols2 = assign_routed_npc_colors(bar_assigner, routed, 20500ULL, true);
            check(cols2[0] == cols[0] && cols2[1] == cols[1],
                  "R2 P1-02: 3rd Bar speaker C never evicts top-2 Bar pair (A, B)");
        }

        // 1 Head + 1 Bar distinct speakers also get distinct colors
        {
            NpcSpeakerColorAssigner mix_assigner;
            std::vector<NpcRoutedSpeaker> routed = {
                {kA, NpcRoutedKind::Head, 0},
                {kB, NpcRoutedKind::Bar, -1},
            };
            auto cols = assign_routed_npc_colors(mix_assigner, routed, 30000ULL, true);
            check(cols[0] != cols[1], "R2 P1-02: 1 Head + 1 Bar speaker receive distinct colors");
        }
    }

    // 3. P1-03 & P2-01: 4-line wrapped measurement rejection, multi-block median, probe invalidation & rapid page switch
    {
        // Exact R1 P1-03 repro (Compact est=37px): wrapped 4-line measured_h = 148px -> 49.33px MUST be rejected!
        const float rejected = calibrate_menu_line_height(148.0f, MenuSizePreset::Compact, 37.0f, false);
        check(std::fabs(rejected - 37.0f) < 0.01f,
              "R2 P1-03: 4-line wrapped 148px (49.33px) strictly rejected instead of poisoning 37px calibration");
        // Upscaled Standard (est=44px) & Large (est=59px): wrapped 4-line heights (176px / 236px) also strictly rejected!
        check(std::fabs(calibrate_menu_line_height(176.0f, MenuSizePreset::Standard, 44.0f, false) - 44.0f) < 0.01f,
              "R2 P1-03: Standard 4-line wrap 176px (58.67px) strictly rejected");
        check(std::fabs(calibrate_menu_line_height(236.0f, MenuSizePreset::Large, 59.0f, false) - 59.0f) < 0.01f,
              "R2 P1-03: Large 4-line wrap 236px (78.67px) strictly rejected");
        // Wide menu (Compact en, est=34.5px): 4-line wrap 138px (46px) rejected; clean 105px (35px) accepted!
        check(std::fabs(calibrate_menu_line_height(138.0f, MenuSizePreset::Compact, 34.5f, true) - 34.5f) < 0.01f,
              "R2 P1-03: wide-menu 4-line wrap 138px strictly rejected");
        check(std::fabs(calibrate_menu_line_height(105.0f, MenuSizePreset::Compact, 34.5f, true) - 35.0f) < 0.01f,
              "R2 P1-03: wide-menu clean 105px calibrates to 35.0px");

        // Multi-block calibrator: wrapped block 0 rejected without finalizing; consistent blocks 1, 2 & 3 establish 3-block median
        MenuLineHeightCalibrator cal;
        cal.reset(MenuSizePreset::Compact, false);
        cal.register_block(0, 1, 10u, true, 120u);
        cal.register_block(1, 2, 10u, true, 64u);
        cal.register_block(2, 11, 10u, true, 60u);
        cal.register_block(3, 15, 10u, true, 60u);
        check(!cal.on_measurement(0, 10u, 148.0f) && !cal.finalized && std::fabs(cal.line_h - 37.0f) < 0.01f,
              "R2 P1-03: wrapped block 0 (148px) does not poison calibrator or finalize prematurely");
        cal.on_measurement(1, 10u, 114.0f); // 38.0px (1st sample waits for corroboration)
        check(!cal.finalized && std::fabs(cal.line_h - 37.0f) < 0.01f,
              "R2 P1-03/R2-P2-02: single uncorroborated block does not jump line_h prematurely");
        cal.on_measurement(2, 10u, 111.0f); // 37.0px (consistent with 38.0px -> adopts 37.5px, stays open for 3rd block)
        check(!cal.finalized && std::fabs(cal.line_h - 37.5f) < 0.01f,
              "R2 P1-03/R2-P2-02: 2 consistent blocks adopt median (37.5px) while waiting for 3rd block");
        cal.on_measurement(3, 10u, 111.0f); // 37.0px -> 3-block median 37.0px & finalized
        check(cal.finalized && std::fabs(cal.line_h - 37.0f) < 0.01f,
              "R2 P1-03/R2-P2-02: 3rd consistent block finalizes 3-block median (37.0px)");

        // R2 P2-01: Probe invalidation on cursor move & rapid tab switch never permanently wedges calibration
        MenuLineHeightCalibrator cal2;
        cal2.reset(MenuSizePreset::Compact, false);
        cal2.register_block(0, 1, 1u, true, 60u);
        // Cursor moves before Scaleform returns seq=1 -> slot changes to seq=2; poll sees mismatch & invalidates
        cal2.invalidate_probe(0);
        check(!cal2.on_measurement(0, 1u, 114.0f), "R2 P2-01: stale measurement ignored after invalidation");
        // Next render (e.g. after cursor move or rapid tab switch) re-registers fresh seq=2 on 3 blocks
        cal2.register_block(0, 1, 2u, true, 60u);
        cal2.register_block(1, 2, 2u, true, 60u);
        cal2.register_block(2, 11, 2u, true, 60u);
        cal2.on_measurement(0, 2u, 117.0f); // 39.0px (awaits corroboration)
        check(cal2.on_measurement(1, 2u, 117.0f) && std::fabs(cal2.line_h - 39.0f) < 0.01f,
              "R2 P2-01: re-armed probes recover cleanly and calibrate once corroborated (39.0px)");
        cal2.on_measurement(2, 2u, 117.0f);
        check(cal2.finalized && std::fabs(cal2.line_h - 39.0f) < 0.01f,
              "R2 P2-01: recovered calibrator finalizes cleanly across rapid page switches");
    }

    // 4. P2-03: Issue #6 fallback loophole (empty translation + unrenderable original MUST skip in ALL 3 modes)
    {
        for (DialogueLangMode mode : {DialogueLangMode::Original, DialogueLangMode::Bilingual, DialogueLangMode::Translated}) {
            auto r_skip = resolve_dialogue_text(mode, "", "あいうえお", false);
            check(r_skip.skip && r_skip.primary.empty() && r_skip.secondary.empty(),
                  "R2 P2-03: empty translation + unrenderable original skips cleanly in all 3 modes");
            auto key = make_dialogue_display_key(mode, mode == DialogueLangMode::Bilingual, "TAG", "", "あいうえお", false);
            check(key.empty(), "R2 P2-03: display key empty when cue skipped");

            auto r_ok = resolve_dialogue_text(mode, "你好", "あいうえお", false);
            check(!r_ok.skip && r_ok.primary == "你好" && !r_ok.want_bilingual && r_ok.secondary.empty(),
                  "R2 P2-03: valid translation safely shown while unrenderable original is suppressed");
        }
    }

    // 5. P2-04: Toggling reduced_motion ON immediately signals force_snap_focus even on identical focus_y
    {
        MenuAnimTracker tr{};
        plan_menu_frame_animation(tr, 0, 0, 1, 0, 1420.0f, 478.0f, true, 694.0f, false);
        auto p_glide = plan_menu_frame_animation(tr, 0, 0, 2, 0, 1420.0f, 478.0f, true, 772.0f, false);
        check(p_glide.glide_focus && p_glide.focus_dur_ms == 95u && !p_glide.force_snap_focus,
              "R2 P2-04: moving to Reduced Motion row initiates 95ms focus glide");
        // User toggles reduced_motion ON while cursor stays on Row 2 (identical focus_y = 772.0f)
        auto p_stop = plan_menu_frame_animation(tr, 0, 0, 2, 0, 1420.0f, 478.0f, true, 772.0f, true);
        check(p_stop.force_snap_focus && !p_stop.glide_focus && p_stop.focus_dur_ms == 0u,
              "R2 P2-04: enabling reduced_motion emits force_snap_focus to immediately abort in-flight glide");
        // Subsequent frame with reduced_motion still ON does not redundantly force-snap
        auto p_steady = plan_menu_frame_animation(tr, 0, 0, 2, 0, 1420.0f, 478.0f, true, 772.0f, true);
        check(!p_steady.force_snap_focus && !p_steady.glide_focus,
              "R2 P2-04: steady reduced_motion frame does not redundantly bump anim_seq");
    }

    // 6. P2-05: Cross-version hot-upgrade bounded applied_rev handshake + ABI offset check
    {
        check(offsetof(VhMailbox, applied_rev) == 0x1cu, "R2 P2-05: applied_rev offset 0x1C invariant across V6/V7/V8");
        int ticks = 0;
        int sleeps = 0;
        auto ok = wait_legacy_hide_confirmed(
            42u, 25,
            [&](uint32_t& out_app) {
                ++ticks;
                out_app = (ticks >= 3) ? 42u : 41u;
                return true;
            },
            [&]() { ++sleeps; });
        check(ok.confirmed && ok.last_applied_rev == 42u && ok.polls == 3 && sleeps == 2,
              "R2 P2-05: bounded handshake exits immediately once legacy stub confirms applied_rev");

        int sleeps_to = 0;
        auto to = wait_legacy_hide_confirmed(
            42u, 10,
            [&](uint32_t& out_app) { out_app = 41u; return true; },
            [&]() { ++sleeps_to; });
        check(!to.confirmed && to.last_applied_rev == 41u && to.polls == 10 && sleeps_to == 10,
              "R2 P2-05: bounded handshake times out cleanly without hanging when game is paused");
    }
}

// v0.14.0 R3 Independent Cross-Review Fixes (R2-P1-01, R2-P2-01, R2-P2-02)
void test_25_v014_r3_review_fixes() {
    using namespace vicehud_dialogue;
    using namespace vicehud_bar;
    using namespace vicehud_menu;
    using namespace vicehud_lang;
    using namespace vicehud_html;

    // 1. R2-P1-01: Legal original text with empty translation MUST NOT be dropped by display_key or bottom scheduler!
    {
        for (DialogueLangMode mode : {DialogueLangMode::Translated, DialogueLangMode::Original, DialogueLangMode::Bilingual}) {
            const std::string translated; // empty translation
            const std::string original = "Watch out, crazy driver!";
            const bool orig_safe = !original.empty() && is_scaleform_safe_text(original, ScriptLocale::Chinese);
            const auto txt = resolve_dialogue_text(mode, translated, original, orig_safe);
            check(!txt.skip && txt.primary == original && txt.secondary.empty(),
                  "R3 R2-P1-01: empty translation + legal original resolves to original in all 3 modes");

            // Mirrors make_bottom_cue(): sec_safe is FALSE because txt.secondary is empty!
            const bool sec_safe = !txt.secondary.empty() && is_scaleform_safe_text(txt.secondary, ScriptLocale::Chinese);
            check(!sec_safe, "R3 R2-P1-01: sec_safe is false when secondary is empty");
            const std::string formatted = "~HC_0x30a77f66~NPC:~s~ " + txt.primary;
            const bool eff_bil = (mode == DialogueLangMode::Bilingual);
            const std::string key = make_dialogue_display_key(txt, eff_bil, formatted, sec_safe);
            check(key == formatted && !key.empty(),
                  "R3 R2-P1-01: ResolvedDialogueText overload produces non-empty display_key even when sec_safe is false");

            // Full bottom scheduler integration: MUST pick and submit the cue!
            BottomScheduleCandidate c{};
            c.prio = 2; c.sub_prio = 0; c.gain = 0.25f; c.slot = 1; c.rem_ms = 2500u;
            c.asset = "npc_orig_only"; c.formatted = formatted; c.display_key = key; c.user_index = 0;
            BottomPresenterState own{};
            auto res = evaluate_bottom_schedule({c}, own, 1u, false, false, 10000ULL);
            check(res.should_submit && res.picked_indices.size() == 1 && res.desired_sig == key,
                  "R3 R2-P1-01: bottom subtitle scheduler submits legal original-only cue in all 3 language modes");
        }

        // Bilingual mode with BOTH translation & legal original preserves \x1f secondary identity cleanly
        {
            const auto txt = resolve_dialogue_text(DialogueLangMode::Bilingual, "小心！", "Watch out!", true);
            const std::string fmt = "~HC_0x30a77f66~NPC:~s~ 小心！";
            const std::string key = make_dialogue_display_key(txt, true, fmt, true);
            check(key == fmt + "\x1f" + "Watch out!",
                  "R3 R2-P1-01: bilingual display_key still appends secondary identity cleanly");
        }

        // Empty translation + UNRENDERABLE original (kana under Chinese locale) still skips cleanly!
        {
            const bool orig_safe = is_scaleform_safe_text("あいうえお", ScriptLocale::Chinese);
            check(!orig_safe, "R3 R2-P1-01: kana rejected under Chinese locale");
            const auto txt = resolve_dialogue_text(DialogueLangMode::Original, "", "あいうえお", orig_safe);
            check(txt.skip && make_dialogue_display_key(txt, false, "TAG", false).empty(),
                  "R3 R2-P1-01: empty translation + unrenderable original still skips cleanly");
        }
    }

    // 2. R2-P2-01: L1/R1 tab-switch combo keys (R1+CROSS, L1+CROSS, R1+RIGHT, R1+DOWN) NEVER leak onto new tab!
    {
        ViceConfig cfg{};
        cfg.menu_combo = 4;
        cfg.lyrics_enabled = true;
        cfg.enabled = true;
        cfg.police_tactical = true;
        const ViceLang L = ViceLang::make_preset(LangPreset::ZhHans);
        NativeMenuController ctrl;
        uint64_t t = 1000;
        auto send_pad = [&](uint32_t btns, uint64_t dt = 40) {
            t += dt;
            PadSample ps{};
            ps.connected = true;
            ps.buttons = btns;
            return ctrl.update(ps, true, cfg, L, t, true);
        };
        auto tap = [&](uint32_t btn) {
            auto r = send_pad(btn, 40);
            send_pad(0, 40);
            return r;
        };

        // Open menu, navigate to General Row 5 (Reset All), arm confirmation
        send_pad(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400);
        send_pad(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN, 400);
        send_pad(0, 40);
        for (int i = 0; i < 5; ++i) tap(VH_BTN_DOWN);
        tap(VH_BTN_CROSS);
        check(ctrl.is_reset_all_armed(), "R3 R2-P2-01: armed on Row 5 before R1+CROSS");

        // Exact R2-P2-01 repro: press R1 + CROSS simultaneously while armed!
        auto o_r1x = send_pad(VH_BTN_R1 | VH_BTN_CROSS, 40);
        auto v_after = ctrl.build_view(cfg, L, true);
        check(!o_r1x.config_changed && !o_r1x.reset_all_triggered && !ctrl.is_reset_all_armed() &&
              v_after.tab == 1 && v_after.row == 0 && cfg.lyrics_enabled,
              "R3 R2-P2-01: R1 + CROSS cancels Reset All & switches to Lyrics WITHOUT toggling lyrics_enabled");

        // Keep holding CROSS on next frame -> still release-gated, MUST NOT toggle lyrics_enabled!
        auto o_hold = send_pad(VH_BTN_CROSS, 400);
        check(!o_hold.config_changed && cfg.lyrics_enabled,
              "R3 R2-P2-01: holding CROSS after R1+CROSS stays release-gated");
        send_pad(0, 40);

        // R1 + RIGHT switches to Tab 2 (Police) without toggling police_tactical!
        auto o_r1r = send_pad(VH_BTN_R1 | VH_BTN_RIGHT, 40);
        check(!o_r1r.config_changed && ctrl.build_view(cfg, L, true).tab == 2 &&
              ctrl.build_view(cfg, L, true).row == 0 && cfg.police_tactical,
              "R3 R2-P2-01: R1 + RIGHT switches to Police tab without mutating row 0");
        send_pad(VH_BTN_RIGHT, 400); // held RIGHT stays release-gated (no key-repeat leak!)
        check(cfg.police_tactical, "R3 R2-P2-01: held RIGHT after R1+RIGHT does not repeat-toggle row 0");
        send_pad(0, 40);

        // L1 + DOWN switches back to Tab 1 (Lyrics) at row 0 without moving cursor to row 1!
        auto o_l1d = send_pad(VH_BTN_L1 | VH_BTN_DOWN, 40);
        check(!o_l1d.config_changed && ctrl.build_view(cfg, L, true).tab == 1 &&
              ctrl.build_view(cfg, L, true).row == 0,
              "R3 R2-P2-01: L1 + DOWN switches tab cleanly to row 0 without moving down");
        send_pad(0, 40);

        // L1 + CROSS switches back to Tab 0 (General) without toggling Master Enable (cfg.enabled)!
        auto o_l1x = send_pad(VH_BTN_L1 | VH_BTN_CROSS, 40);
        check(!o_l1x.config_changed && ctrl.build_view(cfg, L, true).tab == 0 &&
              ctrl.build_view(cfg, L, true).row == 0 && cfg.enabled,
              "R3 R2-P2-01: L1 + CROSS switches to General without disabling Master Enable");
        send_pad(0, 40);

        // After releasing all keys, standalone CROSS toggles normally
        auto o_norm = tap(VH_BTN_CROSS);
        check(o_norm.config_changed && !cfg.enabled,
              "R3 R2-P2-01: standalone CROSS works normally once released");
    }

    // 3. R2-P2-02: Sample consistency check defeats in-band wrapped outlier (32px real -> 128px wrap vs 96px clean)
    {
        // Exact R2-P2-02 repro (Compact est=37px): actual L=32px -> wrapped 4-line 128px (42.67px) + clean 96px (32.0px)
        MenuLineHeightCalibrator cal;
        cal.reset(MenuSizePreset::Compact, false);
        cal.register_block(0, 1, 10u, true, 120u);
        cal.register_block(1, 2, 10u, true, 64u);
        cal.register_block(2, 11, 10u, true, 64u);

        // Block 0 (wrapped 128px -> 42.67px, inside [30.34, 43.66]): uncorroborated -> MUST NOT adopt or finalize!
        check(!cal.on_measurement(0, 10u, 128.0f) && !cal.finalized && std::fabs(cal.line_h - 37.0f) < 0.01f,
              "R3 R2-P2-02: single in-band wrapped block (128px -> 42.67px) does not jump line_h");

        // Block 1 (clean 96px -> 32.0px): spread |42.67 - 32.0| = 10.67px (> 8%) -> INCONSISTENT!
        // MUST NOT average to 37.33px and MUST NOT finalize!
        check(!cal.on_measurement(1, 10u, 96.0f) && !cal.finalized && std::fabs(cal.line_h - 37.0f) < 0.01f,
              "R3 R2-P2-02: inconsistent pair (32.0px vs 42.67px) refuses averaging to 37.33px and stays unfinalized");

        // Block 2 (clean 96px -> 32.0px): consistent cluster {32.0, 32.0} wins over outlier {42.67}!
        check(cal.on_measurement(2, 10u, 96.0f) && cal.finalized && std::fabs(cal.line_h - 32.0f) < 0.01f,
              "R3 R2-P2-02: 3rd block resolves consistent cluster {32.0, 32.0} and finalizes exact 32.0px");

        // Tie-breaker test: 2 wrapped (128px) + 2 clean (96px) -> MUST prefer lower cluster (32.0px, never 42.67px)!
        MenuLineHeightCalibrator cal_tie;
        cal_tie.reset(MenuSizePreset::Compact, false);
        cal_tie.register_block(0, 1, 20u, true, 120u);
        cal_tie.register_block(1, 2, 20u, true, 120u);
        cal_tie.register_block(2, 11, 20u, true, 64u);
        cal_tie.register_block(3, 15, 20u, true, 64u);
        cal_tie.on_measurement(0, 20u, 128.0f);
        cal_tie.on_measurement(2, 20u, 96.0f);
        check(!cal_tie.finalized, "R3 R2-P2-02: inconsistent 1+1 pair waits");
        cal_tie.on_measurement(3, 20u, 96.0f);
        // R3-P2-01: Block 1 is still pending, so calibrator waits instead of finalizing early!
        check(!cal_tie.finalized, "R3-P2-01: 3rd sample with pending block 1 waits before finalizing");
        cal_tie.on_measurement(1, 20u, 128.0f);
        check(cal_tie.finalized && std::fabs(cal_tie.line_h - 32.0f) < 0.01f,
              "R3 R2-P2-02 + R3-P2-01: clean cluster {32, 32} wins once all pending blocks return");
        // Even if all 4 arrive with 2 wrapped first then 2 clean (simulate fresh calibrator with 4 samples):
        MenuLineHeightCalibrator cal_tie2;
        cal_tie2.reset(MenuSizePreset::Compact, false);
        cal_tie2.register_block(0, 1, 30u, true, 120u);
        cal_tie2.register_block(1, 2, 30u, true, 120u);
        cal_tie2.register_block(2, 11, 30u, true, 64u);
        cal_tie2.register_block(3, 15, 30u, true, 64u);
        cal_tie2.on_measurement(0, 30u, 96.0f);
        cal_tie2.on_measurement(1, 30u, 128.0f);
        cal_tie2.on_measurement(2, 30u, 128.0f);
        cal_tie2.on_measurement(3, 30u, 96.0f); // now 2x 32.0 vs 2x 42.67 -> tie prefers lower 32.0!
        check(cal_tie2.finalized && std::fabs(cal_tie2.line_h - 32.0f) < 0.01f,
              "R3 R2-P2-02: 2-vs-2 cluster tie prefers lower non-wrapped height (32.0px)");
    }
}

void test_26_v014_r5_review_fixes() {
    using namespace vicehud_bar;
    using namespace vicehud_dialogue;
    // 1. R4-P2-01: Long-text dual-line protection separates visual display length from markup/tag length and buffer cap
    {
        auto make_npc_cand = [](size_t idx, int prio, float gain, uint16_t slot,
                                const std::string& tag, const std::string& body) {
            BottomScheduleCandidate c{};
            c.prio = prio;
            c.sub_prio = 0;
            c.gain = gain;
            c.slot = slot;
            c.rem_ms = 3000u;
            c.asset = "audio_test_" + std::to_string(idx);
            c.formatted = std::string("~HC_0x30a77f66~") + tag + ":~s~ " + body;
            c.display_key = make_dialogue_display_key(DialogueLangMode::Translated, false, c.formatted, body, "", false);
            c.user_index = idx;
            return c;
        };

        // Exact R4-P2-01 repro: 35 CJK chars (105 UTF-8 bytes) — previously 131B ("路人") passed while 137B ("帮派成员") dropped line 2!
        std::string body_35_cjk;
        for (int i = 0; i < 35; ++i) body_35_cjk += "汉";
        check(body_35_cjk.size() == 105u, "R4-P2-01 setup: 35 CJK chars == 105 UTF-8 bytes");
        check(measure_subtitle_visual_cells(body_35_cjk) == 70u, "R4-P2-01: 35 CJK chars == 70 visual cells");

        const char* tags[] = {"路人", "帮派成员", "军事守卫", "NPC", "Gang Member", "Military Guard"};
        for (const char* tag : tags) {
            auto c0 = make_npc_cand(0, 2, 0.80f, 1, tag, body_35_cjk);
            auto c1 = make_npc_cand(1, 2, 0.70f, 2, "警员", "别动！");
            auto res = evaluate_bottom_schedule({c0, c1}, {}, 2u, false, false, 1000ULL, false);
            check(res.picked_indices.size() == 2u,
                  "R4-P2-01: 35-CJK-char line preserves 2nd subtitle regardless of CN/EN role tag length");
        }

        // English normal sentence (78 ASCII chars) with short vs long English tag must both keep 2nd line
        const std::string body_78_en(78, 'a');
        for (const char* tag : {"NPC", "Gang Member", "Military Guard"}) {
            auto c0 = make_npc_cand(0, 2, 0.80f, 1, tag, body_78_en);
            auto c1 = make_npc_cand(1, 2, 0.70f, 2, "Officer", "Hold it right there!");
            auto res = evaluate_bottom_schedule({c0, c1}, {}, 2u, false, false, 1000ULL, false);
            check(res.picked_indices.size() == 2u,
                  "R4-P2-01: 78-char English line preserves 2nd subtitle even with Military Guard tag");
        }

        // Truly long CJK body (45 CJK chars = 90 cells >= 84) & long English body (90 ASCII chars = 90 cells >= 84) still drop 2nd line
        std::string body_45_cjk;
        for (int i = 0; i < 45; ++i) body_45_cjk += "汉";
        {
            auto c0 = make_npc_cand(0, 2, 0.80f, 1, "路人", body_45_cjk);
            auto c1 = make_npc_cand(1, 2, 0.70f, 2, "路人", "短句");
            auto res = evaluate_bottom_schedule({c0, c1}, {}, 2u, false, false, 1000ULL, false);
            check(res.picked_indices.size() == 1u,
                  "R4-P2-01: genuinely long 45-CJK-char line still suppresses 2nd line");
        }
        {
            const std::string body_90_en(90, 'x');
            auto c0 = make_npc_cand(0, 2, 0.80f, 1, "NPC", body_90_en);
            auto c1 = make_npc_cand(1, 2, 0.70f, 2, "NPC", "Short");
            auto res = evaluate_bottom_schedule({c0, c1}, {}, 2u, false, false, 1000ULL, false);
            check(res.picked_indices.size() == 1u,
                  "R4-P2-01: genuinely long 90-char English line still suppresses 2nd line");
        }

        // Lower-priority suppression (prio 1 Officer + prio 2 NPC): 25 CJK chars allows NPC even with Military Guard tag; 32 CJK chars suppresses
        std::string body_25_cjk, body_32_cjk;
        for (int i = 0; i < 25; ++i) body_25_cjk += "警";
        for (int i = 0; i < 32; ++i) body_32_cjk += "警";
        {
            auto p0 = make_npc_cand(0, 1, 0.80f, 1, "Military Guard", body_25_cjk);
            auto n1 = make_npc_cand(1, 2, 0.70f, 2, "帮派成员", "快跑！");
            auto res = evaluate_bottom_schedule({p0, n1}, {}, 2u, false, false, 1000ULL, false);
            check(res.picked_indices.size() == 2u,
                  "R4-P2-01: 25-CJK-char prio-1 line with long tag still allows prio-2 line");
        }
        {
            auto p0 = make_npc_cand(0, 1, 0.80f, 1, "警员", body_32_cjk);
            auto n1 = make_npc_cand(1, 2, 0.70f, 2, "路人", "快跑！");
            auto res = evaluate_bottom_schedule({p0, n1}, {}, 2u, false, false, 1000ULL, false);
            check(res.picked_indices.size() == 1u,
                  "R4-P2-01: 32-CJK-char prio-1 line suppresses lower-priority prio-2 line");
        }

        // Absurdly huge custom lang.ini tag still triggers total visual ceiling safety guard
        std::string huge_tag;
        for (int i = 0; i < 50; ++i) huge_tag += "标";
        {
            auto c0 = make_npc_cand(0, 2, 0.80f, 1, huge_tag, "普通短句");
            auto c1 = make_npc_cand(1, 2, 0.70f, 2, "路人", "第二句");
            auto res = evaluate_bottom_schedule({c0, c1}, {}, 2u, false, false, 1000ULL, false);
            check(res.picked_indices.size() == 1u,
                  "R4-P2-01: absurdly huge custom tag triggers total visual safety guard");
        }

        // Native wire buffer capacity guard (<= 480 B) vs Standalone 4K bar (independent 640 B GFx slots)
        {
            auto c0 = make_npc_cand(0, 2, 0.90f, 1, "帮派成员", "短句第一行");
            const std::string giant_second(440, 'z'); // c0 (~48B) + "~n~" (3B) + c1 (~468B) > 480B!
            auto c1_big = make_npc_cand(1, 2, 0.80f, 2, "NPC", giant_second);
            auto c2_fit = make_npc_cand(2, 2, 0.70f, 3, "警员", "这条能放进原生缓冲区");

            auto res_native = evaluate_bottom_schedule({c0, c1_big, c2_fit}, {}, 2u, false, false, 1000ULL, false);
            check(res_native.picked_indices.size() == 2u && res_native.picked_indices[1] == 2u &&
                  res_native.desired_native.size() <= kNativeCombinedMaxBytes,
                  "R4-P2-01: native bar skips oversized 2nd line that would overflow 480B wire cap and picks fitting fallback");

            auto res_standalone = evaluate_bottom_schedule({c0, c1_big, c2_fit}, {}, 2u, false, false, 1000ULL, true);
            check(res_standalone.picked_indices.size() == 2u && res_standalone.picked_indices[1] == 1u,
                  "R4-P2-01: standalone 4K bar uses independent per-line slots and is not constrained by native combined wire cap");
        }

        // Markup stripping preserves literal '~' in dialogue text while stripping ~HC_0x...~ and ~s~
        // "NPC: ~50 bucks" = 14 visible ASCII chars; body "~50 bucks" = 9 visible ASCII chars
        check(measure_subtitle_visual_cells("~HC_0x30a77f66~NPC:~s~ ~50 bucks") == 14u &&
              measure_subtitle_visual_cells(extract_subtitle_body_view("~HC_0x30a77f66~NPC:~s~ ~50 bucks")) == 9u,
              "R4-P2-01: strips ~HC_0x...~ and ~s~ control tokens while preserving literal '~50 bucks'");
    }

    // 2. R3-P2-01: Cross-frame out-of-order calibration & bounded pending probe wait
    {
        // Exact R3-P2-01 repro (Compact est=37px): real L=32px, blocks = {128, 128, 96, 96}; Frame 1 returns 128, 128, 96; Frame 2 returns 96
        MenuLineHeightCalibrator cal;
        cal.reset(MenuSizePreset::Compact, false);
        cal.register_block(0, 1, 10u, true, 120u, 1000ULL);
        cal.register_block(1, 2, 10u, true, 120u, 1000ULL);
        cal.register_block(2, 11, 10u, true, 64u, 1000ULL);
        cal.register_block(3, 15, 10u, true, 64u, 1000ULL);

        // Frame 1 (t=1020): blocks 0, 1, 2 return (128, 128, 96); block 3 still pending!
        cal.on_measurement(0, 10u, 128.0f, 1020ULL);
        cal.on_measurement(1, 10u, 128.0f, 1020ULL);
        cal.on_measurement(2, 10u, 96.0f, 1020ULL);
        cal.tick_pending_wait(1020ULL);
        check(!cal.finalized,
              "R3-P2-01: MUST NOT finalize after Frame 1 (128,128,96) while block 3 probe is still pending");

        // Frame 2 (t=1040): block 3 returns 96 -> 2-vs-2 tie prefers lower 32.0px and finalizes cleanly!
        const bool changed = cal.on_measurement(3, 10u, 96.0f, 1040ULL);
        check(changed && cal.finalized && std::fabs(cal.line_h - 32.0f) < 0.01f,
              "R3-P2-01: Frame 2 4th sample (96px) resolves exact 32.0px and finalizes");

        // Exhaustive all 24 (4!) cross-frame out-of-order arrival permutations for {128, 128, 96, 96}
        const float heights[4] = {128.0f, 128.0f, 96.0f, 96.0f};
        int perm[4] = {0, 1, 2, 3};
        int perm_cnt = 0;
        do {
            MenuLineHeightCalibrator pcal;
            pcal.reset(MenuSizePreset::Compact, false);
            for (int b = 0; b < 4; ++b) pcal.register_block(b, 1 + b, 50u, true, 80u, 2000ULL);
            // Frame 1 delivers first 3 in permutation order
            for (int k = 0; k < 3; ++k) pcal.on_measurement(perm[k], 50u, heights[perm[k]], 2020ULL);
            pcal.tick_pending_wait(2020ULL);
            check(!pcal.finalized, "R3-P2-01 perm: never finalizes early while 4th probe is pending");
            // Frame 2 delivers 4th
            pcal.on_measurement(perm[3], 50u, heights[perm[3]], 2040ULL);
            check(pcal.finalized && std::fabs(pcal.line_h - 32.0f) < 0.01f,
                  "R3-P2-01 perm: every cross-frame permutation of {128,128,96,96} finalizes at exact 32.0px");
            ++perm_cnt;
        } while (std::next_permutation(perm, perm + 4));
        check(perm_cnt == 24, "R3-P2-01: verified all 24 cross-frame permutations");

        // Bounded time wait: abnormal stalled 4th probe MUST NOT wait forever (even across repeated redraw re-registrations!)
        {
            MenuLineHeightCalibrator stall;
            stall.reset(MenuSizePreset::Compact, false);
            for (int b = 0; b < 4; ++b) stall.register_block(b, 1 + b, 70u, true, 80u, 5000ULL);
            stall.on_measurement(0, 70u, 96.0f, 5020ULL);
            stall.on_measurement(1, 70u, 96.0f, 5020ULL);
            stall.on_measurement(2, 70u, 96.0f, 5020ULL);
            check(!stall.finalized, "R3-P2-01 stall: initially waits for block 3");
            // Periodic redraw re-registers identical pending block 3 -> MUST preserve original armed_ms!
            stall.register_block(3, 4, 70u, true, 80u, 5120ULL);
            stall.tick_pending_wait(5120ULL);
            check(!stall.finalized, "R3-P2-01 stall: still waiting at 120ms (< 250ms)");
            stall.register_block(3, 4, 70u, true, 80u, 5200ULL);
            stall.tick_pending_wait(5200ULL);
            check(!stall.finalized, "R3-P2-01 stall: still waiting at 200ms (< 250ms)");
            // At 5260ms (>= 250ms since armed_ms=5000), stalled probe expires and calibration finalizes cleanly!
            stall.tick_pending_wait(5260ULL);
            check(stall.finalized && std::fabs(stall.line_h - 32.0f) < 0.01f && stall.active_probe_count() == 0,
                  "R3-P2-01 stall: abnormal stalled probe expires after 250ms and finalizes cleanly at 32.0px");
        }

        // Bounded poll-count wait fallback when now_ms == 0
        {
            MenuLineHeightCalibrator poll_stall;
            poll_stall.reset(MenuSizePreset::Compact, false);
            for (int b = 0; b < 4; ++b) poll_stall.register_block(b, 1 + b, 80u, true, 80u, 0ULL);
            poll_stall.on_measurement(0, 80u, 96.0f, 0ULL);
            poll_stall.on_measurement(1, 80u, 96.0f, 0ULL);
            poll_stall.on_measurement(2, 80u, 96.0f, 0ULL);
            for (uint32_t p = 1; p < MenuLineHeightCalibrator::kPendingProbeMaxPolls; ++p) {
                poll_stall.tick_pending_wait(0ULL);
                check(!poll_stall.finalized, "R3-P2-01 poll-bound: waits before kPendingProbeMaxPolls");
            }
            poll_stall.tick_pending_wait(0ULL);
            check(poll_stall.finalized && std::fabs(poll_stall.line_h - 32.0f) < 0.01f,
                  "R3-P2-01 poll-bound: finalizes cleanly once kPendingProbeMaxPolls reached");
        }

        // Out-of-band wrap rejection on the final pending probe immediately finalizes the 3 clean samples
        {
            MenuLineHeightCalibrator rej;
            rej.reset(MenuSizePreset::Compact, false);
            for (int b = 0; b < 4; ++b) rej.register_block(b, 1 + b, 90u, true, 80u, 6000ULL);
            rej.on_measurement(0, 90u, 96.0f, 6020ULL);
            rej.on_measurement(1, 90u, 96.0f, 6020ULL);
            rej.on_measurement(2, 90u, 96.0f, 6020ULL);
            check(!rej.finalized, "R3-P2-01 reject-last: waits for block 3");
            rej.on_measurement(3, 90u, 180.0f, 6040ULL); // out-of-band 60px rejected, pending drops to 0!
            check(rej.finalized && std::fabs(rej.line_h - 32.0f) < 0.01f,
                  "R3-P2-01 reject-last: rejecting last out-of-band probe finalizes 3 clean samples immediately");
        }

        // Invalidation of the last pending probe (e.g. slot changed/hidden) allows immediate finalization on tick
        {
            MenuLineHeightCalibrator inv;
            inv.reset(MenuSizePreset::Compact, false);
            for (int b = 0; b < 4; ++b) inv.register_block(b, 1 + b, 95u, true, 80u, 7000ULL);
            inv.on_measurement(0, 95u, 96.0f, 7020ULL);
            inv.on_measurement(1, 95u, 96.0f, 7020ULL);
            inv.on_measurement(2, 95u, 96.0f, 7020ULL);
            inv.invalidate_probe(3);
            inv.tick_pending_wait(7030ULL);
            check(inv.finalized && std::fabs(inv.line_h - 32.0f) < 0.01f,
                  "R3-P2-01 invalidate-last: invalidating last pending probe allows immediate finalization");
        }
    }
}

} // namespace

int main() try {
    test_01_legacy_migration_order_independence_and_json();
    test_02_text_resolution();
    test_03_effective_policy_and_story_matrix();
    test_04_dialogue_bar_layout_and_state_machine();
    test_05_menu_slots_submenu_prompts_and_i18n();
    test_06_liveness_recovery_and_abi();
    test_07_r2_p101_liveness_probe_order();
    test_08_r2_p102_display_identity_scheduler();
    test_09_r2_p103_menu_preview_collision_avoidance();
    test_10_r2_p201_semantic_preview_pairing();
    test_11_r3_p101_height_cache_invalidation();
    test_12_r3_p201_horizontal_menu_degradation();
    test_13_r3_p202_strict_weak_ordering();
    test_14_r4_centered_menu_and_preview_policy();
    test_15_r4_submenu_nav_input_safety_and_single_reset();
    test_16_r4_banner_reload_dynamic_desc_and_lang_ini();
    test_17_r5_p101_active_module_preview_preservation();
    test_18_r5_p102_custom_y_cross_page_centering();
    test_19_r5_p201_triangle_repeat_conflict();
    test_20_v014_p2_locale_aware_safe_text_and_kana_filter();
    test_21_v014_p3_npc_multi_speaker_colors();
    test_22_v014_p4_menu_redesign_sizes_focus_and_reset_all();
    test_23_v014_p5_avoidance_hysteresis_and_animations();
    test_24_v014_r2_review_fixes();
    test_25_v014_r3_review_fixes();
    test_26_v014_r5_review_fixes();
    std::cout << "PASS all v0.14.0-dev R5 dialogue, Issue #6 locale filter, NPC multi-speaker colors, Phase 4 menu redesign, Phase 5 hysteresis & animations, R2+R3+R5 review fixes, story matrix, standalone bar, menu, strict weak ordering & liveness tests\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
