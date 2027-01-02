#pragma once
// In-Game Native 4K GFx Gamepad Settings Menu for ViceHUD Native v0.13.0
// Supports DualSense Touchpad Swipes (Left[default]/Right/Up/Down) + L1+R1+Down combo.
// Features 10-row adaptive card, explicit Dialogue Subtitles submenu (10 rows),
// interactive Native/Standalone/Bilingual hints + [Square] quick switch, and 002 backdrop gating.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "dialogue_policy.h"
#include "gfx_html.h"
#include "gfx_protocol.h"
#include "vice_config.h"
#include "vice_lang.h"

namespace vicehud_menu {

// Digital buttons suppressed from GTA VI while the native settings menu is open
static constexpr uint32_t kMenuSuppressMask =
    VH_BTN_DPAD | VH_BTN_L1 | VH_BTN_R1 |
    VH_BTN_TRIANGLE | VH_BTN_CIRCLE | VH_BTN_CROSS | VH_BTN_SQUARE;

static constexpr int kTabCount = 4;
static constexpr int kVisibleRows = 10;
static constexpr int kSubmenuDialogue = 1;

struct MenuItemView {
    const char* label = "";
    const char* desc = "";
    std::string value;
    bool is_submenu = false;
    bool disabled = false;
    vicehud_html::MenuTone desc_tone = vicehud_html::MenuTone::Info;
    bool is_bool_on = false;
    bool is_bool_off = false;
    bool is_action = false;
    bool action_armed = false;
};

struct MenuRenderState {
    int tab = 0;
    int submenu = 0; // 0 = top tabs, 1 = Dialogue Subtitles submenu (explicit preview driver!)
    bool in_submenu = false;
    int row = 0;
    int scroll = 0;
    int total_rows = 0;
    const char* tab_names[kTabCount] = {"通用", "滚动歌词", "警务面板", "NPC与灵敏度"};
    const char* submenu_parent = "";
    const char* submenu_title = "";
    std::string submenu_status;
    bool show_square_hint = false; // True only in Dialogue Submenu while Native bar is active
    MenuItemView rows[kVisibleRows]{};
    int visible_count = 0;
    int items_above = 0;
    int items_below = 0;
    bool has_peek_next = false;
    MenuItemView peek_next{};
    const char* selected_desc = "";
    vicehud_html::MenuTone desc_tone = vicehud_html::MenuTone::Info;
    std::string toast;
    vicehud_html::MenuTone toast_tone = vicehud_html::MenuTone::Info;
};

struct PadSample {
    uint32_t buttons = 0;
    uint32_t pad_ticks = 0;
    bool connected = false;
    uint8_t touch_num = 0;
    uint8_t touch_id = 0;
    uint16_t touch_x = 0; // 0..1919
    uint16_t touch_y = 0; // 0..1079
};

class NativeMenuController {
    bool open_ = false;
    int tab_ = 0;
    int submenu_ = 0; // 0 = top tabs, 1 = Dialogue Subtitles submenu
    int row_ = 0;
    int scroll_ = 0;

    uint32_t prev_btns_ = 0;
    uint64_t combo_hold_start_ms_ = 0;
    bool wait_combo_release_ = false;
    uint64_t close_grace_until_ms_ = 0;

    // DualSense Touchpad swipe tracker
    bool touch_active_ = false;
    bool swipe_consumed_ = false;
    uint8_t touch_start_id_ = 0;
    int touch_start_x_ = 0;
    int touch_start_y_ = 0;
    uint64_t touch_start_ms_ = 0;

    uint32_t repeat_btn_ = 0;
    uint64_t repeat_next_ms_ = 0;
    uint32_t wait_release_mask_ = 0; // Held buttons that must release before firing again (submenu enter/exit guard)

    std::string toast_;
    vicehud_html::MenuTone toast_tone_ = vicehud_html::MenuTone::Info;
    uint64_t toast_until_ms_ = 0;
    uint64_t reset_all_confirm_until_ms_ = 0; // 4s 2-step confirmation window for General Row 5 (Reset All Defaults)
    bool dirty_ = true;

    static int active_page_id(int tab, int submenu) noexcept {
        return (submenu == kSubmenuDialogue) ? 100 : tab;
    }

    static int tab_row_count(int page) noexcept {
        if (page == 100) return 10; // Dialogue Subtitles submenu (4 core + 6 appearance)
        switch (page) {
            case 0: return 6;  // General (Master, Dialogue Subtitles >, Reduced Motion, Menu Trigger, Menu Size, Reset All)
            case 1: return 10; // Scrolling Lyrics
            case 2: return 5;  // Police Panel
            case 3: return 8;  // NPC & Sensitivity (incl. Multi-Speaker Colors)
            default: return 6;
        }
    }

    static std::string fmt_f(const char* fmt, float v) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), fmt, v);
        return buf;
    }

    static std::string fmt_u(const char* fmt, uint32_t v) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), fmt, static_cast<unsigned>(v));
        return buf;
    }

    static std::string summarize_dialogue_entry(const ViceConfig& cfg,
                                                const vicehud_lang::ViceLang& L,
                                                bool supports_backdrop) {
        const auto eff = cfg.effective_dialogue(true, supports_backdrop);
        const char* dot = L.ascii_nav ? " - " : " · ";
        const char* arrow = L.ascii_nav ? "  >" : "  ›";
        std::string s;
        if (!eff.use_standalone_bar()) {
            s = L.val_renderer_native;
        } else {
            s = L.val_renderer_custom;
            if (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Bilingual) {
                s += std::string(dot) + L.val_lang_bilingual;
            } else if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Top) {
                s += std::string(dot) + L.val_pos_top;
            } else if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Custom) {
                s += std::string(dot) + "Y=" + fmt_f("%.0f", eff.effective_y);
            }
        }
        s += arrow;
        return s;
    }

    static std::string summarize_dialogue_status(const ViceConfig& cfg,
                                                 const vicehud_lang::ViceLang& L,
                                                 bool supports_backdrop) {
        const auto eff = cfg.effective_dialogue(true, supports_backdrop);
        const char* dot = L.ascii_nav ? " - " : " · ";
        std::string s = L.sub_hdr_active_prefix;
        if (!s.empty() && s.back() != ' ' && static_cast<unsigned char>(s.back()) < 0x80u) {
            s.push_back(' ');
        }
        s += eff.use_standalone_bar() ? L.val_renderer_custom : L.val_renderer_native;
        s += dot;
        if (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Bilingual) s += L.val_lang_bilingual;
        else if (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Original) s += L.val_lang_original;
        else s += L.val_lang_translated;
        if (eff.use_standalone_bar()) {
            s += dot;
            if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Top) s += L.val_pos_top;
            else if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Custom) s += "Y=" + fmt_f("%.0f", eff.effective_y);
            else s += L.val_pos_bottom;
        }
        return s;
    }

    static MenuItemView describe_item(const ViceConfig& cfg,
                                      const vicehud_lang::ViceLang& L,
                                      int page,
                                      int r,
                                      bool supports_backdrop,
                                      bool reset_all_armed = false) {
        using Tone = vicehud_html::MenuTone;
        const auto eff = cfg.effective_dialogue(true, supports_backdrop);
        if (page == 100) {
            auto sub_d = [&](int idx, const std::string& dyn) -> const char* {
                return L.custom_sub_desc[idx] ? L.m_sub_desc[idx].c_str() : dyn.c_str();
            };
            switch (r) {
                case 0: {
                    std::string val = eff.renderer_forced_custom_by_bilingual
                        ? L.val_renderer_auto
                        : (eff.raw_renderer == vicehud_dialogue::DialogueRenderer::Custom
                               ? L.val_renderer_custom
                               : L.val_renderer_native);
                    const std::string& dyn = eff.use_standalone_bar() ? L.desc_ren_custom : L.desc_ren_native;
                    return {L.m_sub_label[0].c_str(), sub_d(0, dyn), val, false, false, Tone::Info};
                }
                case 1: {
                    const std::string& val =
                        (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Original)
                            ? L.val_lang_original
                            : (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Bilingual
                                   ? L.val_lang_bilingual
                                   : L.val_lang_translated);
                    const std::string& dyn =
                        (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Original)
                            ? L.desc_lang_orig
                            : (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Bilingual
                                   ? L.desc_lang_bil
                                   : L.desc_lang_trans);
                    return {L.m_sub_label[1].c_str(), sub_d(1, dyn), val, false, false, Tone::Info};
                }
                case 2: {
                    std::string val =
                        (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Top)
                            ? L.val_pos_top
                            : (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Custom
                                   ? L.val_pos_custom
                                   : L.val_pos_bottom);
                    Tone tone = Tone::Info;
                    const std::string* dyn = &L.desc_pos_bot;
                    if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Top) dyn = &L.desc_pos_top;
                    else if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Custom) dyn = &L.desc_pos_cus;
                    if (eff.pos_inactive_in_native) {
                        val += L.val_inactive_tag;
                        dyn = &L.desc_pos_inactive;
                        tone = Tone::Warning;
                    } else if (eff.bottom_overlap_risk) {
                        dyn = &L.desc_story_overlap;
                        tone = Tone::Warning;
                    }
                    return {L.m_sub_label[2].c_str(), sub_d(2, *dyn), val, false, false, tone};
                }
                case 3: {
                    std::string val =
                        (eff.raw_story_policy == vicehud_dialogue::DialogueStoryPolicy::Independent)
                            ? L.val_story_indep
                            : L.val_story_yield;
                    Tone tone = Tone::Info;
                    const std::string* dyn =
                        (eff.raw_story_policy == vicehud_dialogue::DialogueStoryPolicy::Independent)
                            ? &L.desc_story_indep
                            : &L.desc_story_yield;
                    if (eff.story_policy_inactive_in_native) {
                        val += L.val_inactive_tag;
                        dyn = &L.desc_story_inactive;
                        tone = Tone::Warning;
                    } else if (eff.bottom_overlap_risk) {
                        val += L.val_overlap_tag;
                        dyn = &L.desc_story_overlap;
                        tone = Tone::Warning;
                    }
                    return {L.m_sub_label[3].c_str(), sub_d(3, *dyn), val, false, false, tone};
                }
                case 4:
                    return {L.m_sub_label[4].c_str(), L.m_sub_desc[4].c_str(), fmt_f("%.2fx", cfg.bilingual_font_scale),
                            false, false, Tone::Info};
                case 5: {
                    std::string val = fmt_f("%.0f", cfg.dialogue_bar_y);
                    if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Top) {
                        val = fmt_f("%.0f", vicehud_dialogue::kTopDefaultY) + " (" + L.val_pos_top + ")";
                    } else if (eff.raw_pos_preset == vicehud_dialogue::DialoguePosPreset::Bottom) {
                        val = fmt_f("%.0f", vicehud_dialogue::kBottomDefaultY) + " (" + L.val_pos_bottom + ")";
                    }
                    Tone tone = Tone::Info;
                    const char* d = L.m_sub_desc[5].c_str();
                    if (eff.pos_inactive_in_native) {
                        d = sub_d(5, L.desc_pos_inactive);
                        tone = Tone::Warning;
                    } else if (eff.bottom_overlap_risk) {
                        d = sub_d(5, L.desc_story_overlap);
                        tone = Tone::Warning;
                    }
                    return {L.m_sub_label[5].c_str(), d, val, false, false, tone};
                }
                case 6:
                    return {L.m_sub_label[6].c_str(), L.m_sub_desc[6].c_str(), fmt_f("%.0f", cfg.bilingual_line_gap),
                            false, false, Tone::Info};
                case 7:
                    if (!supports_backdrop) {
                        return {L.m_sub_label[7].c_str(), L.toast_bg_unsupported_002.c_str(), L.val_unsupported_002,
                                false, true, Tone::Error};
                    }
                    return {L.m_sub_label[7].c_str(), sub_d(7, cfg.bilingual_bg ? L.desc_bg_on : L.desc_bg_off),
                            cfg.bilingual_bg ? L.val_on : L.val_off, false, false, Tone::Info,
                            cfg.bilingual_bg, !cfg.bilingual_bg};
                case 8:
                    if (!supports_backdrop) {
                        return {L.m_sub_label[8].c_str(), L.toast_bg_unsupported_002.c_str(), L.val_unsupported_002,
                                false, true, Tone::Error};
                    }
                    return {L.m_sub_label[8].c_str(), L.m_sub_desc[8].c_str(),
                            fmt_u("%u%%", static_cast<uint32_t>(std::lround(cfg.bilingual_bg_alpha * 100.0f))),
                            false, false, Tone::Info};
                case 9:
                    return {L.m_sub_label[9].c_str(), sub_d(9, cfg.bilingual_anim ? L.desc_anim_on : L.desc_anim_off),
                            cfg.bilingual_anim ? L.val_on : L.val_off, false, false, Tone::Info,
                            cfg.bilingual_anim, !cfg.bilingual_anim};
                default: break;
            }
            return {"", "", "", false, false, Tone::Info};
        }
        if (page == 0) {
            auto t0_d = [&](int idx, const std::string& dyn) -> const char* {
                return L.custom_t0_desc[idx] ? L.m_t0_desc[idx].c_str() : dyn.c_str();
            };
            switch (r) {
                case 0: return {L.m_t0_label[0].c_str(), t0_d(0, cfg.enabled ? L.desc_master_on : L.desc_master_off),
                                cfg.enabled ? L.val_on : L.val_off, false, false, Tone::Info,
                                cfg.enabled, !cfg.enabled};
                case 1: return {L.m_t0_label[1].c_str(), L.m_t0_desc[1].c_str(),
                                summarize_dialogue_entry(cfg, L, supports_backdrop), true, false, Tone::Info};
                case 2: return {L.m_t0_label[4].c_str(), L.m_t0_desc[4].c_str(),
                                cfg.reduced_motion ? L.val_on : L.val_off, false, false, Tone::Info,
                                cfg.reduced_motion, !cfg.reduced_motion};
                case 3: return {L.m_t0_label[5].c_str(), L.m_t0_desc[5].c_str(),
                                L.combo_label(cfg.menu_combo), false, false, Tone::Info};
                case 4: {
                    const bool is_com = (cfg.menu_size == "compact");
                    const bool is_lrg = (cfg.menu_size == "large");
                    const std::string& val = is_com ? L.val_menu_compact : (is_lrg ? L.val_menu_large : L.val_menu_standard);
                    const std::string& dyn = is_com ? L.desc_menu_compact : (is_lrg ? L.desc_menu_large : L.desc_menu_standard);
                    return {L.menu_size_label.c_str(), dyn.c_str(), val, false, false, Tone::Info};
                }
                case 5: {
                    const std::string& val = reset_all_armed ? L.val_reset_all_confirm : L.val_reset_all_btn;
                    const char* desc = reset_all_armed ? L.toast_reset_all_confirm.c_str() : L.menu_reset_all_desc.c_str();
                    return {L.menu_reset_all_label.c_str(), desc, val, false, false,
                            reset_all_armed ? Tone::Warning : Tone::Info, false, false, true, reset_all_armed};
                }
                default: break;
            }
        }
        if (page == 1) {
            auto t1_d = [&](int idx, const std::string& dyn) -> const char* {
                return L.custom_t1_desc[idx] ? L.m_t1_desc[idx].c_str() : dyn.c_str();
            };
            switch (r) {
                case 0: return {L.m_t1_label[0].c_str(), L.m_t1_desc[0].c_str(), cfg.lyrics_enabled ? L.val_on : L.val_off, false, false, Tone::Info, cfg.lyrics_enabled, !cfg.lyrics_enabled};
                case 1: return {L.m_t1_label[1].c_str(), L.m_t1_desc[1].c_str(), cfg.lyrics_bilingual ? L.val_on : L.val_off, false, false, Tone::Info, cfg.lyrics_bilingual, !cfg.lyrics_bilingual};
                case 2: return {L.m_t1_label[2].c_str(), L.m_t1_desc[2].c_str(), cfg.lyrics_scroll ? L.val_on : L.val_off, false, false, Tone::Info, cfg.lyrics_scroll, !cfg.lyrics_scroll};
                case 3: return {L.m_t1_label[3].c_str(), L.m_t1_desc[3].c_str(), cfg.lyrics_show_prev ? L.val_3row : L.val_2row, false, false, Tone::Info};
                case 4: {
                    const auto bm = vicehud_dialogue::resolve_banner_mode(cfg.lyrics_banner, cfg.lyrics_station_keep);
                    const std::string& val = (bm == vicehud_dialogue::LyricsBannerMode::Off)
                        ? L.val_off
                        : (bm == vicehud_dialogue::LyricsBannerMode::Always ? L.val_station_keep : L.val_banner_cutin);
                    const std::string& dyn = (bm == vicehud_dialogue::LyricsBannerMode::Off)
                        ? L.desc_banner_off
                        : (bm == vicehud_dialogue::LyricsBannerMode::Always ? L.desc_banner_keep : L.desc_banner_cutin);
                    return {L.m_t1_label[4].c_str(), t1_d(4, dyn), val, false, false, Tone::Info};
                }
                case 5: return {L.m_t1_label[5].c_str(),
                                t1_d(5, cfg.lyrics_hide_on_story ? L.desc_lyr_story_hide : L.desc_lyr_story_keep),
                                cfg.lyrics_hide_on_story ? L.val_story_hide : L.val_story_keep, false, false, Tone::Info};
                case 6: return {L.m_t1_label[6].c_str(), L.m_t1_desc[6].c_str(), fmt_f("%.2fx", cfg.lyrics_font_scale), false, false, Tone::Info};
                case 7: return {L.m_t1_label[7].c_str(), L.m_t1_desc[7].c_str(), fmt_u("%u ms", cfg.lyrics_anim_ms), false, false, Tone::Info};
                case 8: return {L.m_t1_label[8].c_str(), L.m_t1_desc[8].c_str(), fmt_f("%.0f", cfg.lyrics_x), false, false, Tone::Info};
                case 9: return {L.m_t1_label[9].c_str(), L.m_t1_desc[9].c_str(), fmt_f("%.0f", cfg.lyrics_y), false, false, Tone::Info};
                default: break;
            }
        }
        if (page == 2) {
            auto t2_d = [&](int idx, const std::string& dyn) -> const char* {
                return L.custom_t2_desc[idx] ? L.m_t2_desc[idx].c_str() : dyn.c_str();
            };
            switch (r) {
                case 0: return {L.m_t2_label[0].c_str(),
                                t2_d(0, cfg.police_tactical ? L.desc_pol_tactical : L.desc_pol_basic),
                                cfg.police_tactical ? L.val_tactical : L.val_basic, false, false, Tone::Info};
                case 1: return {L.m_t2_label[1].c_str(), L.m_t2_desc[1].c_str(), fmt_f("%.2fx", cfg.police_font_scale), false, false, Tone::Info};
                case 2: return {L.m_t2_label[2].c_str(), L.m_t2_desc[2].c_str(), fmt_u("%u%%", static_cast<uint32_t>(std::lround(cfg.police_bg_alpha * 100.0f))), false, false, Tone::Info};
                case 3: return {L.m_t2_label[3].c_str(), L.m_t2_desc[3].c_str(), fmt_f("%.0f", cfg.police_x), false, false, Tone::Info};
                case 4: return {L.m_t2_label[4].c_str(), L.m_t2_desc[4].c_str(), fmt_f("%.0f", cfg.police_y), false, false, Tone::Info};
                default: break;
            }
        }
        if (page == 3) {
            auto t3_d = [&](int idx, const std::string& dyn) -> const char* {
                return L.custom_t3_desc[idx] ? L.m_t3_desc[idx].c_str() : dyn.c_str();
            };
            switch (r) {
                case 0: return {L.m_t3_label[0].c_str(),
                                t3_d(0, cfg.npc_placement == 1 ? L.desc_npc_hybrid : L.desc_npc_bar),
                                cfg.npc_placement == 1 ? L.val_npc_hybrid : L.val_npc_bar, false, false, Tone::Info};
                case 1: return {L.m_t3_label[1].c_str(), L.m_t3_desc[1].c_str(), cfg.npc_max_lines == 0 ? L.val_off : (cfg.npc_max_lines == 2 ? L.val_lines_2 : L.val_lines_1), false, false, Tone::Info};
                case 2: return {L.m_t3_label[2].c_str(), L.m_t3_desc[2].c_str(), fmt_u("%u ", static_cast<uint32_t>(cfg.npc_head_distance_m)) + L.val_unit_m, false, false, Tone::Info};
                case 3: return {L.m_t3_label[3].c_str(), L.m_t3_desc[3].c_str(), fmt_u("%u%%", static_cast<uint32_t>(cfg.npc_head_scale_pct)), false, false, Tone::Info};
                case 4: return {L.m_t3_label[4].c_str(), L.m_t3_desc[4].c_str(), fmt_f("%.3f", cfg.npc_min_gain), false, false, Tone::Info};
                case 5: return {L.m_t3_label[5].c_str(), L.m_t3_desc[5].c_str(), fmt_f("%.3f", cfg.pol_min_gain), false, false, Tone::Info};
                case 6: return {L.m_t3_label[6].c_str(), L.m_t3_desc[6].c_str(), fmt_u("%u ms", cfg.hysteresis_ms), false, false, Tone::Info};
                case 7: return {L.m_t3_label[7].c_str(),
                                t3_d(7, cfg.npc_speaker_colors ? L.desc_npc_color_on : L.desc_npc_color_off),
                                cfg.npc_speaker_colors ? L.val_on : L.val_off, false, false, Tone::Info,
                                cfg.npc_speaker_colors, !cfg.npc_speaker_colors};
                default: break;
            }
        }
        return {"", "", "", false, false, Tone::Info};
    }

    void set_toast(const std::string& msg, vicehud_html::MenuTone tone, uint64_t now, uint64_t dur_ms = 3000ULL) {
        toast_ = msg;
        toast_tone_ = tone;
        toast_until_ms_ = now + dur_ms;
        dirty_ = true;
    }

    void clear_toast() {
        toast_.clear();
        toast_tone_ = vicehud_html::MenuTone::Info;
        toast_until_ms_ = 0;
    }

    // Single-item default restore on TRIANGLE (R4 Section 5.2): resets ONLY the active row with legal linked invariants.
    // Non-adjustable entries (e.g. submenu link) or unsupported rows never mutate config and never emit misleading success toasts.
    bool reset_current_item(ViceConfig& cfg,
                            const vicehud_lang::ViceLang& lang,
                            int page,
                            int r,
                            bool supports_backdrop,
                            uint64_t now) {
        using Tone = vicehud_html::MenuTone;
        const ViceConfig def{};
        bool changed = false;

        if (page == 100) {
            const auto eff = cfg.effective_dialogue(true, supports_backdrop);
            switch (r) {
                case 0:
                    if (eff.lang_mode == vicehud_dialogue::DialogueLangMode::Bilingual) {
                        set_toast(lang.toast_need_single_lang, Tone::Warning, now, 3200ULL);
                        return false;
                    }
                    cfg.dialogue_renderer = def.dialogue_renderer;
                    changed = true;
                    break;
                case 1: cfg.dialogue_lang_mode    = def.dialogue_lang_mode;    changed = true; break;
                case 2: cfg.dialogue_pos_preset   = def.dialogue_pos_preset;   changed = true; break;
                case 3: cfg.dialogue_story_policy = def.dialogue_story_policy; changed = true; break;
                case 4: cfg.bilingual_font_scale  = def.bilingual_font_scale;  changed = true; break;
                case 5: cfg.dialogue_bar_y        = def.dialogue_bar_y;        changed = true; break;
                case 6: cfg.bilingual_line_gap    = def.bilingual_line_gap;    changed = true; break;
                case 7:
                    if (!supports_backdrop) {
                        set_toast(lang.toast_bg_unsupported_002, Tone::Error, now, 3200ULL);
                        return false;
                    }
                    cfg.bilingual_bg = def.bilingual_bg;
                    changed = true;
                    break;
                case 8:
                    if (!supports_backdrop) {
                        set_toast(lang.toast_bg_unsupported_002, Tone::Error, now, 3200ULL);
                        return false;
                    }
                    cfg.bilingual_bg_alpha = def.bilingual_bg_alpha;
                    changed = true;
                    break;
                case 9: cfg.bilingual_anim = def.bilingual_anim; changed = true; break;
                default: break;
            }
        } else if (page == 0) {
            switch (r) {
                case 0: cfg.enabled        = def.enabled;        changed = true; break;
                case 1: return false; // Submenu entry cannot be reset directly; no misleading toast
                case 2: cfg.reduced_motion = def.reduced_motion; changed = true; break;
                case 3: cfg.menu_combo     = def.menu_combo;     changed = true; break;
                case 4: cfg.menu_size      = def.menu_size;      changed = true; break;
                case 5: return false; // Reset All Defaults requires explicit 2-step CROSS confirmation, NEVER TRIANGLE!
                default: break;
            }
        } else if (page == 1) {
            switch (r) {
                case 0: cfg.lyrics_enabled       = def.lyrics_enabled;       changed = true; break;
                case 1: cfg.lyrics_bilingual     = def.lyrics_bilingual;     changed = true; break;
                case 2: cfg.lyrics_scroll        = def.lyrics_scroll;        changed = true; break;
                case 3: cfg.lyrics_show_prev     = def.lyrics_show_prev;     changed = true; break;
                case 4:
                    cfg.lyrics_banner       = def.lyrics_banner;
                    cfg.lyrics_station_keep = def.lyrics_station_keep;
                    changed = true;
                    break;
                case 5: cfg.lyrics_hide_on_story = def.lyrics_hide_on_story; changed = true; break;
                case 6: cfg.lyrics_font_scale    = def.lyrics_font_scale;    changed = true; break;
                case 7: cfg.lyrics_anim_ms       = def.lyrics_anim_ms;       changed = true; break;
                case 8: cfg.lyrics_x             = def.lyrics_x;             changed = true; break;
                case 9: cfg.lyrics_y             = def.lyrics_y;             changed = true; break;
                default: break;
            }
        } else if (page == 2) {
            switch (r) {
                case 0: cfg.police_tactical   = def.police_tactical;   changed = true; break;
                case 1: cfg.police_font_scale = def.police_font_scale; changed = true; break;
                case 2: cfg.police_bg_alpha   = def.police_bg_alpha;   changed = true; break;
                case 3: cfg.police_x          = def.police_x;          changed = true; break;
                case 4: cfg.police_y          = def.police_y;          changed = true; break;
                default: break;
            }
        } else if (page == 3) {
            switch (r) {
                case 0: cfg.npc_placement       = def.npc_placement;       changed = true; break;
                case 1: cfg.npc_max_lines       = def.npc_max_lines;       changed = true; break;
                case 2: cfg.npc_head_distance_m = def.npc_head_distance_m; changed = true; break;
                case 3: cfg.npc_head_scale_pct  = def.npc_head_scale_pct;  changed = true; break;
                case 4:
                    cfg.npc_min_gain  = def.npc_min_gain;
                    cfg.npc_keep_gain = def.npc_keep_gain;
                    changed = true;
                    break;
                case 5:
                    cfg.pol_min_gain  = def.pol_min_gain;
                    cfg.pol_keep_gain = def.pol_keep_gain;
                    changed = true;
                    break;
                case 6: cfg.hysteresis_ms = def.hysteresis_ms; changed = true; break;
                case 7: cfg.npc_speaker_colors = def.npc_speaker_colors; changed = true; break;
                default: break;
            }
        }
        if (!changed) return false;
        cfg.clamp_all();
        set_toast(lang.menu_reset_item_toast, Tone::Success, now, 2200ULL);
        return true;
    }

    bool adjust_item(ViceConfig& cfg,
                     const vicehud_lang::ViceLang& lang,
                     int page,
                     int r,
                     int dir,
                     bool supports_backdrop,
                     uint64_t now) {
        using Tone = vicehud_html::MenuTone;
        if (dir == 0) return false;

        if (page == 100) {
            const auto eff_before = cfg.effective_dialogue(true, supports_backdrop);
            switch (r) {
                case 0: { // Display Mode (native / custom)
                    if (eff_before.lang_mode == vicehud_dialogue::DialogueLangMode::Bilingual) {
                        set_toast(lang.toast_need_single_lang, Tone::Warning, now, 3200ULL);
                        return false;
                    }
                    cfg.dialogue_renderer = (eff_before.raw_renderer == vicehud_dialogue::DialogueRenderer::Custom)
                        ? "native" : "custom";
                    cfg.clamp_all();
                    const auto eff_after = cfg.effective_dialogue(true, supports_backdrop);
                    if (eff_after.bottom_overlap_risk) {
                        set_toast(lang.toast_bottom_overlap, Tone::Warning, now, 3200ULL);
                    }
                    return true;
                }
                case 1: { // Dialogue Language (translated / original / bilingual)
                    int cur = static_cast<int>(eff_before.lang_mode);
                    int nxt = (cur + (dir > 0 ? 1 : 2)) % 3;
                    cfg.dialogue_lang_mode = vicehud_dialogue::lang_mode_to_str(
                        static_cast<vicehud_dialogue::DialogueLangMode>(nxt));
                    cfg.clamp_all();
                    const auto eff_after = cfg.effective_dialogue(true, supports_backdrop);
                    if (eff_after.bottom_overlap_risk) {
                        set_toast(lang.toast_bottom_overlap, Tone::Warning, now, 3200ULL);
                    }
                    return true;
                }
                case 2: { // Standalone Bar Position (bottom / top / custom)
                    int cur = static_cast<int>(eff_before.raw_pos_preset);
                    int nxt = (cur + (dir > 0 ? 1 : 2)) % 3;
                    cfg.dialogue_pos_preset = vicehud_dialogue::pos_preset_to_str(
                        static_cast<vicehud_dialogue::DialoguePosPreset>(nxt));
                    cfg.clamp_all();
                    const auto eff_after = cfg.effective_dialogue(true, supports_backdrop);
                    if (eff_after.pos_inactive_in_native) {
                        set_toast(lang.toast_need_standalone, Tone::Warning, now, 3200ULL);
                    } else if (eff_after.bottom_overlap_risk) {
                        set_toast(lang.toast_bottom_overlap, Tone::Warning, now, 3200ULL);
                    }
                    return true;
                }
                case 3: { // During Story (yield / independent)
                    cfg.dialogue_story_policy =
                        (eff_before.raw_story_policy == vicehud_dialogue::DialogueStoryPolicy::Independent)
                            ? "yield" : "independent";
                    cfg.clamp_all();
                    const auto eff_after = cfg.effective_dialogue(true, supports_backdrop);
                    if (eff_after.story_policy_inactive_in_native) {
                        set_toast(lang.toast_need_standalone, Tone::Warning, now, 3200ULL);
                    } else if (eff_after.bottom_overlap_risk) {
                        set_toast(lang.toast_bottom_overlap, Tone::Warning, now, 3200ULL);
                    }
                    return true;
                }
                case 4:
                    cfg.bilingual_font_scale = std::round((cfg.bilingual_font_scale + dir * 0.05f) * 20.0f) / 20.0f;
                    cfg.clamp_all();
                    return true;
                case 5: {
                    float base_y = cfg.dialogue_bar_y;
                    if (cfg.dialogue_pos_preset == "top") base_y = vicehud_dialogue::kTopDefaultY;
                    else if (cfg.dialogue_pos_preset == "bottom") base_y = vicehud_dialogue::kBottomDefaultY;
                    cfg.dialogue_pos_preset = "custom";
                    cfg.dialogue_bar_y = std::clamp(base_y + dir * 15.0f,
                                                    vicehud_dialogue::kCustomMinY,
                                                    vicehud_dialogue::kCustomMaxY);
                    cfg.clamp_all();
                    const auto eff_after = cfg.effective_dialogue(true, supports_backdrop);
                    if (eff_after.pos_inactive_in_native) {
                        set_toast(lang.toast_need_standalone, Tone::Warning, now, 3200ULL);
                    } else if (eff_after.bottom_overlap_risk) {
                        set_toast(lang.toast_bottom_overlap, Tone::Warning, now, 3200ULL);
                    }
                    return true;
                }
                case 6:
                    cfg.bilingual_line_gap = std::clamp(cfg.bilingual_line_gap + dir * 1.0f,
                                                        vicehud_dialogue::kLineGapMin,
                                                        vicehud_dialogue::kLineGapMax);
                    cfg.clamp_all();
                    return true;
                case 7:
                    if (!supports_backdrop) {
                        set_toast(lang.toast_bg_unsupported_002, Tone::Error, now, 3200ULL);
                        return false;
                    }
                    cfg.bilingual_bg = !cfg.bilingual_bg;
                    return true;
                case 8:
                    if (!supports_backdrop) {
                        set_toast(lang.toast_bg_unsupported_002, Tone::Error, now, 3200ULL);
                        return false;
                    }
                    cfg.bilingual_bg_alpha = std::round(
                        std::clamp(cfg.bilingual_bg_alpha + dir * 0.05f,
                                   vicehud_dialogue::kBgAlphaMin,
                                   vicehud_dialogue::kBgAlphaMax) * 20.0f) / 20.0f;
                    cfg.clamp_all();
                    return true;
                case 9:
                    cfg.bilingual_anim = !cfg.bilingual_anim;
                    return true;
                default: break;
            }
            return false;
        }

        if (page == 0) {
            switch (r) {
                case 0: cfg.enabled = !cfg.enabled; return true;
                case 1: return false; // Opens Dialogue Subtitles submenu on CROSS / RIGHT
                case 2: cfg.reduced_motion = !cfg.reduced_motion; return true;
                case 3: cfg.menu_combo = (cfg.menu_combo + (dir > 0 ? 1 : 5)) % 6; return true;
                case 4: {
                    static constexpr const char* kSizes[3] = {"compact", "standard", "large"};
                    int cur = (cfg.menu_size == "compact") ? 0 : ((cfg.menu_size == "large") ? 2 : 1);
                    int nxt = (cur + (dir > 0 ? 1 : 2)) % 3;
                    cfg.menu_size = kSizes[nxt];
                    return true;
                }
                case 5: return false; // Reset All Defaults handled exclusively via 2-step CROSS edge trigger
                default: break;
            }
        } else if (page == 1) {
            switch (r) {
                case 0: cfg.lyrics_enabled = !cfg.lyrics_enabled; return true;
                case 1: cfg.lyrics_bilingual = !cfg.lyrics_bilingual; return true;
                case 2: cfg.lyrics_scroll = !cfg.lyrics_scroll; return true;
                case 3: cfg.lyrics_show_prev = !cfg.lyrics_show_prev; return true;
                case 4: { // 3-state banner: Off <-> On Song Change <-> Always On
                    int cur = static_cast<int>(vicehud_dialogue::resolve_banner_mode(
                        cfg.lyrics_banner, cfg.lyrics_station_keep));
                    int nxt = (cur + (dir > 0 ? 1 : 2)) % 3;
                    cfg.lyrics_banner = (nxt != 0);
                    cfg.lyrics_station_keep = (nxt == 2);
                    cfg.clamp_all();
                    return true;
                }
                case 5: cfg.lyrics_hide_on_story = !cfg.lyrics_hide_on_story; return true;
                case 6: cfg.lyrics_font_scale = std::round((cfg.lyrics_font_scale + dir * 0.05f) * 20.0f) / 20.0f; cfg.clamp_all(); return true;
                case 7: {
                    int v = static_cast<int>(cfg.lyrics_anim_ms) + dir * 20;
                    cfg.lyrics_anim_ms = static_cast<uint32_t>(std::clamp(v, 0, 600));
                    return true;
                }
                case 8: cfg.lyrics_x = std::clamp(cfg.lyrics_x + dir * 20.0f, 1400.0f, 2900.0f); return true;
                case 9: cfg.lyrics_y = std::clamp(cfg.lyrics_y + dir * 20.0f, 200.0f, 1500.0f); return true;
                default: break;
            }
        } else if (page == 2) {
            switch (r) {
                case 0: cfg.police_tactical = !cfg.police_tactical; return true;
                case 1: cfg.police_font_scale = std::round((cfg.police_font_scale + dir * 0.05f) * 20.0f) / 20.0f; cfg.clamp_all(); return true;
                case 2: cfg.police_bg_alpha = std::round((cfg.police_bg_alpha + dir * 0.02f) * 50.0f) / 50.0f; cfg.clamp_all(); return true;
                case 3: cfg.police_x = std::clamp(cfg.police_x + dir * 20.0f, 20.0f, 1600.0f); return true;
                case 4: cfg.police_y = std::clamp(cfg.police_y + dir * 20.0f, 120.0f, 1500.0f); return true;
                default: break;
            }
        } else if (page == 3) {
            switch (r) {
                case 0: cfg.npc_placement = (cfg.npc_placement == 1) ? 0 : 1; return true;
                case 1: cfg.npc_max_lines = (cfg.npc_max_lines + (dir > 0 ? 1 : 2)) % 3; return true;
                case 2: cfg.npc_head_distance_m = std::clamp(cfg.npc_head_distance_m + dir, 5, 15); return true;
                case 3: cfg.npc_head_scale_pct = std::clamp(cfg.npc_head_scale_pct + dir * 5, 80, 140); return true;
                case 4:
                    cfg.npc_min_gain = std::round((cfg.npc_min_gain + dir * 0.005f) * 200.0f) / 200.0f;
                    cfg.npc_min_gain = std::clamp(cfg.npc_min_gain, 0.010f, 0.200f);
                    cfg.npc_keep_gain = std::round(cfg.npc_min_gain * 0.5f * 1000.0f) / 1000.0f;
                    cfg.clamp_all();
                    return true;
                case 5:
                    cfg.pol_min_gain = std::round((cfg.pol_min_gain + dir * 0.005f) * 200.0f) / 200.0f;
                    cfg.pol_min_gain = std::clamp(cfg.pol_min_gain, 0.005f, 0.150f);
                    cfg.pol_keep_gain = std::round(cfg.pol_min_gain * 0.45f * 1000.0f) / 1000.0f;
                    cfg.clamp_all();
                    return true;
                case 6: {
                    int v = static_cast<int>(cfg.hysteresis_ms) + dir * 50;
                    cfg.hysteresis_ms = static_cast<uint32_t>(std::clamp(v, 100, 1500));
                    return true;
                }
                case 7: cfg.npc_speaker_colors = !cfg.npc_speaker_colors; return true;
                default: break;
            }
        }
        return false;
    }

    // Detects 4-way DualSense Touchpad swipe (0=Left[default], 1=Right, 2=Up, 3=Down; -1=none)
    // Ignores clicks (VH_BTN_TOUCHPAD) and multi-finger rests so camera toggle never misfires.
    int detect_swipe(const PadSample& ps, uint64_t now) {
        if (!ps.connected || ps.touch_num != 1u || (ps.buttons & VH_BTN_TOUCHPAD) != 0u) {
            touch_active_ = false;
            swipe_consumed_ = false;
            return -1;
        }
        int x = static_cast<int>(ps.touch_x);
        int y = static_cast<int>(ps.touch_y);
        if (!touch_active_ || ps.touch_id != touch_start_id_) {
            touch_active_ = true;
            swipe_consumed_ = false;
            touch_start_id_ = ps.touch_id;
            touch_start_x_ = x;
            touch_start_y_ = y;
            touch_start_ms_ = now;
            return -1;
        }
        if (swipe_consumed_) return -1;
        if (now - touch_start_ms_ > 600ULL) return -1; // resting finger, not a swipe

        int dx = x - touch_start_x_;
        int dy = y - touch_start_y_;
        int adx = std::abs(dx);
        int ady = std::abs(dy);

        // Horizontal swipe (touchpad width 1920): >= 380px (~20% width) and clearly horizontal
        if (adx >= 380 && adx >= ady * 2) {
            swipe_consumed_ = true;
            return (dx < 0) ? 0 : 1; // 0=Left (default), 1=Right
        }
        // Vertical swipe (touchpad height 1080): >= 240px (~22% height) and clearly vertical
        if (ady >= 240 && ady * 10 >= adx * 16) {
            swipe_consumed_ = true;
            return (dy < 0) ? 2 : 3; // 2=Up, 3=Down
        }
        return -1;
    }

    void clamp_scroll() {
        int cnt = tab_row_count(active_page_id(tab_, submenu_));
        if (row_ < 0) row_ = cnt - 1;
        if (row_ >= cnt) row_ = 0;
        if (cnt <= kVisibleRows) {
            scroll_ = 0;
        } else {
            if (row_ < scroll_) scroll_ = row_;
            if (row_ >= scroll_ + kVisibleRows) scroll_ = row_ - kVisibleRows + 1;
            scroll_ = std::clamp(scroll_, 0, cnt - kVisibleRows);
        }
    }

public:
    struct StepOutcome {
        bool opened_now = false;
        bool closed_now = false;
        bool config_changed = false;
        bool reset_all_triggered = false; // True when 2-step Reset All Defaults executed (caller must refresh lang/locale!)
        bool need_render = false;
        uint32_t suppress_mask = 0;
    };

    bool is_open() const { return open_; }
    int current_submenu() const { return submenu_; }
    bool is_reset_all_armed() const { return reset_all_confirm_until_ms_ != 0; }

    void set_external_toast(const std::string& msg,
                            vicehud_html::MenuTone tone,
                            uint64_t now,
                            uint64_t dur_ms = 3000ULL) {
        set_toast(msg, tone, now, dur_ms);
    }

    void force_close(uint64_t now) {
        open_ = false;
        submenu_ = 0;
        wait_combo_release_ = false;
        combo_hold_start_ms_ = 0;
        repeat_btn_ = 0;
        repeat_next_ms_ = 0;
        wait_release_mask_ = 0;
        reset_all_confirm_until_ms_ = 0;
        clear_toast();
        close_grace_until_ms_ = now + 150ULL;
    }

    StepOutcome update(const PadSample& ps, bool can_open, ViceConfig& cfg,
                       const vicehud_lang::ViceLang& lang, uint64_t now,
                       bool supports_backdrop = true) {
        StepOutcome out{};
        uint32_t btns = ps.connected ? ps.buttons : 0u;
        uint32_t pressed = btns & ~prev_btns_;
        prev_btns_ = btns;

        int swipe_dir = detect_swipe(ps, now);

        if (toast_until_ms_ != 0 && now >= toast_until_ms_) {
            clear_toast();
            if (open_) dirty_ = true;
        }
        if (reset_all_confirm_until_ms_ != 0 && now >= reset_all_confirm_until_ms_) {
            reset_all_confirm_until_ms_ = 0;
            if (open_) dirty_ = true;
        }

        if (!open_) {
            if (can_open) {
                bool trigger = false;
                if (cfg.menu_combo >= 0 && cfg.menu_combo <= 3) {
                    if (swipe_dir == cfg.menu_combo) trigger = true;
                } else if (cfg.menu_combo == 4) {
                    constexpr uint32_t m = VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN;
                    if ((btns & m) == m) {
                        if (combo_hold_start_ms_ == 0) combo_hold_start_ms_ = now;
                        if (now - combo_hold_start_ms_ >= 100ULL) {
                            out.suppress_mask = VH_BTN_DOWN | VH_BTN_TOUCHPAD;
                        }
                        if (now - combo_hold_start_ms_ >= 350ULL) {
                            trigger = true;
                            wait_combo_release_ = true;
                        }
                    } else {
                        combo_hold_start_ms_ = 0;
                    }
                }
                if (trigger) {
                    open_ = true;
                    submenu_ = 0;
                    clamp_scroll();
                    combo_hold_start_ms_ = 0;
                    repeat_btn_ = 0;
                    repeat_next_ms_ = 0;
                    reset_all_confirm_until_ms_ = 0;
                    wait_release_mask_ = btns & (VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT |
                                                 VH_BTN_CROSS | VH_BTN_CIRCLE | VH_BTN_TRIANGLE | VH_BTN_SQUARE);
                    clear_toast();
                    dirty_ = true;
                    out.opened_now = true;
                    out.need_render = true;
                    out.suppress_mask = kMenuSuppressMask | VH_BTN_TOUCHPAD;
                    return out;
                }
            } else {
                combo_hold_start_ms_ = 0;
            }
            if (now < close_grace_until_ms_) {
                out.suppress_mask = kMenuSuppressMask;
            }
            return out;
        }

        // Menu is OPEN
        if (!can_open) {
            open_ = false;
            submenu_ = 0;
            repeat_btn_ = 0;
            repeat_next_ms_ = 0;
            wait_release_mask_ = 0;
            reset_all_confirm_until_ms_ = 0;
            clear_toast();
            out.closed_now = true;
            close_grace_until_ms_ = now + 200ULL;
            out.suppress_mask = kMenuSuppressMask;
            return out;
        }

        out.suppress_mask = kMenuSuppressMask | VH_BTN_TOUCHPAD;

        // Always clear released bits from wait_release_mask_ first (even while waiting for open-combo release!)
        wait_release_mask_ &= btns;

        if (wait_combo_release_) {
            if ((btns & (VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN | VH_BTN_TOUCHPAD)) == 0u) {
                wait_combo_release_ = false;
            }
            if (dirty_) {
                out.need_render = true;
                dirty_ = false;
            }
            return out;
        }

        // Mask still-held gated buttons (R4 Section 5.1)
        const uint32_t eff_btns    = btns & ~wait_release_mask_;
        const uint32_t eff_pressed = pressed & ~wait_release_mask_;

        // If 2-step Reset All confirmation is armed, pressing CIRCLE cancels confirmation cleanly without closing menu
        if ((eff_pressed & VH_BTN_CIRCLE) && reset_all_confirm_until_ms_ != 0) {
            reset_all_confirm_until_ms_ = 0;
            clear_toast();
            wait_release_mask_ |= (btns & VH_BTN_CIRCLE);
            dirty_ = true;
            out.need_render = true;
            dirty_ = false;
            return out;
        }

        // Back out of submenu on CIRCLE; save & close on CIRCLE (top-level) or repeating configured touchpad swipe
        bool swipe_close = (cfg.menu_combo >= 0 && cfg.menu_combo <= 3 && swipe_dir == cfg.menu_combo);
        if ((eff_pressed & VH_BTN_CIRCLE) && submenu_ != 0) {
            submenu_ = 0;
            row_ = 1; // Return cursor cleanly to "Dialogue Subtitles" row on General tab
            scroll_ = 0;
            clamp_scroll();
            repeat_btn_ = 0;
            repeat_next_ms_ = 0;
            reset_all_confirm_until_ms_ = 0;
            wait_release_mask_ |= (btns & (VH_BTN_CIRCLE | VH_BTN_CROSS | VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT));
            clear_toast();
            dirty_ = true;
            out.need_render = true;
            dirty_ = false;
            return out;
        }
        if ((eff_pressed & VH_BTN_CIRCLE) || swipe_close) {
            open_ = false;
            submenu_ = 0;
            repeat_btn_ = 0;
            repeat_next_ms_ = 0;
            wait_release_mask_ = 0;
            reset_all_confirm_until_ms_ = 0;
            clear_toast();
            close_grace_until_ms_ = now + 260ULL;
            out.closed_now = true;
            return out;
        }

        // Quick-switch to Standalone Bar on SQUARE inside Dialogue Submenu when currently in Native mode
        if (submenu_ == kSubmenuDialogue && (eff_pressed & VH_BTN_SQUARE)) {
            const auto eff = cfg.effective_dialogue(true, supports_backdrop);
            if (!eff.use_standalone_bar()) {
                cfg.dialogue_renderer = "custom";
                cfg.clamp_all();
                const auto eff2 = cfg.effective_dialogue(true, supports_backdrop);
                if (eff2.bottom_overlap_risk) {
                    set_toast(lang.toast_bottom_overlap, vicehud_html::MenuTone::Warning, now, 3000ULL);
                } else {
                    set_toast(lang.toast_switched_standalone, vicehud_html::MenuTone::Success, now, 3000ULL);
                }
                out.config_changed = true;
                dirty_ = true;
            }
        }

        // Single-item default restore on TRIANGLE (exclusive action; R4 Section 5.2 + R5 R4-P2-01)
        const int page = active_page_id(tab_, submenu_);
        if (eff_pressed & VH_BTN_TRIANGLE) {
            if (reset_all_confirm_until_ms_ != 0) {
                reset_all_confirm_until_ms_ = 0;
                clear_toast();
                dirty_ = true;
            }
            // Clear key-repeat & gate currently-held direction/confirm/reset keys until released
            // so same-frame repeat or simultaneous CROSS never corrupts the restored default.
            repeat_btn_ = 0;
            repeat_next_ms_ = 0;
            wait_release_mask_ |= (btns & (VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT |
                                           VH_BTN_CROSS | VH_BTN_TRIANGLE));
            if (reset_current_item(cfg, lang, page, row_, supports_backdrop, now)) {
                out.config_changed = true;
                dirty_ = true;
            }
            if (dirty_) {
                out.need_render = true;
                dirty_ = false;
            }
            return out;
        }

        // Switch tabs on L1 / R1 (strictly blocked inside submenu!).
        // Exclusive frame action (R2-P2-01): terminate current frame immediately and release-gate
        // any concurrently held action/navigation keys (e.g. R1 + CROSS) so they NEVER leak onto row 0 of the new tab.
        if (submenu_ == 0 && (eff_pressed & (VH_BTN_L1 | VH_BTN_R1))) {
            if (eff_pressed & VH_BTN_L1) {
                tab_ = (tab_ + kTabCount - 1) % kTabCount;
            } else {
                tab_ = (tab_ + 1) % kTabCount;
            }
            row_ = 0;
            scroll_ = 0;
            repeat_btn_ = 0;
            repeat_next_ms_ = 0;
            reset_all_confirm_until_ms_ = 0;
            wait_release_mask_ |= (btns & (VH_BTN_L1 | VH_BTN_R1 | VH_BTN_CROSS | VH_BTN_UP |
                                           VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT | VH_BTN_SQUARE));
            clear_toast();
            dirty_ = false;
            out.need_render = true;
            return out;
        }

        // Cancel armed 2-step Reset All confirmation BEFORE checking CROSS (R1 P1-01):
        // Any navigation/action button pressed OR held alongside CROSS must cancel confirmation, NEVER confirm!
        constexpr uint32_t kResetAllCancelMask =
            VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT |
            VH_BTN_SQUARE | VH_BTN_CIRCLE | VH_BTN_TRIANGLE | VH_BTN_L1 | VH_BTN_R1;
        if (reset_all_confirm_until_ms_ != 0 &&
            (((eff_pressed & kResetAllCancelMask) != 0u) || ((btns & kResetAllCancelMask) != 0u))) {
            reset_all_confirm_until_ms_ = 0;
            clear_toast();
            dirty_ = true;
            if ((btns & VH_BTN_CROSS) != 0u) {
                wait_release_mask_ |= VH_BTN_CROSS;
            }
        }

        // Edge-triggered 2-step Reset All Defaults on General tab Row 5 (STANDALONE CROSS ONLY; 4s confirmation window).
        // Strictly requires zero navigation/action buttons pressed or held in the same frame (R1 P1-01).
        const bool standalone_cross_press =
            ((eff_pressed & VH_BTN_CROSS) != 0u) &&
            ((wait_release_mask_ & VH_BTN_CROSS) == 0u) &&
            ((btns & kResetAllCancelMask) == 0u);
        if (submenu_ == 0 && tab_ == 0 && row_ == 5 && standalone_cross_press) {
            repeat_btn_ = 0;
            repeat_next_ms_ = 0;
            wait_release_mask_ |= (btns & (VH_BTN_CROSS | VH_BTN_LEFT | VH_BTN_RIGHT | VH_BTN_UP | VH_BTN_DOWN));
            if (reset_all_confirm_until_ms_ != 0 && now < reset_all_confirm_until_ms_) {
                cfg = ViceConfig{};
                cfg.clamp_all();
                reset_all_confirm_until_ms_ = 0;
                set_toast(lang.toast_reset_all_done, vicehud_html::MenuTone::Success, now, 3000ULL);
                out.config_changed = true;
                out.reset_all_triggered = true;
            } else {
                reset_all_confirm_until_ms_ = now + 4000ULL;
                set_toast(lang.toast_reset_all_confirm, vicehud_html::MenuTone::Warning, now, 4000ULL);
            }
            out.need_render = true;
            dirty_ = false;
            return out;
        }

        // Edge-triggered submenu entry on CROSS or RIGHT (never triggered via key-repeat; gates held button until release!)
        if (submenu_ == 0 && tab_ == 0 && row_ == 1 && (eff_pressed & (VH_BTN_CROSS | VH_BTN_RIGHT))) {
            submenu_ = kSubmenuDialogue;
            row_ = 0;
            scroll_ = 0;
            repeat_btn_ = 0;
            repeat_next_ms_ = 0;
            wait_release_mask_ |= (btns & (VH_BTN_CROSS | VH_BTN_RIGHT | VH_BTN_LEFT | VH_BTN_UP | VH_BTN_DOWN | VH_BTN_CIRCLE));
            clear_toast();
            dirty_ = true;
            out.need_render = true;
            dirty_ = false;
            return out;
        }

        // Navigation + value adjustment with smooth key-repeat (only from ungated buttons)
        uint32_t nav_btns = eff_btns & (VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT);
        uint32_t fire = eff_pressed & (VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT | VH_BTN_CROSS);
        if (fire & (VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT)) {
            repeat_btn_ = fire & (VH_BTN_UP | VH_BTN_DOWN | VH_BTN_LEFT | VH_BTN_RIGHT);
            repeat_next_ms_ = now + 320ULL;
        } else if (repeat_btn_ != 0 && (nav_btns & repeat_btn_) == repeat_btn_) {
            if (now >= repeat_next_ms_) {
                fire |= repeat_btn_;
                bool is_lr = (repeat_btn_ & (VH_BTN_LEFT | VH_BTN_RIGHT)) != 0u;
                repeat_next_ms_ = now + (is_lr ? 80ULL : 110ULL);
            }
        } else {
            repeat_btn_ = 0;
        }

        const int cur_page = active_page_id(tab_, submenu_);
        if (fire & VH_BTN_UP) {
            --row_;
            clamp_scroll();
            dirty_ = true;
        } else if (fire & VH_BTN_DOWN) {
            ++row_;
            clamp_scroll();
            dirty_ = true;
        } else if (fire & VH_BTN_LEFT) {
            if (adjust_item(cfg, lang, cur_page, row_, -1, supports_backdrop, now)) {
                out.config_changed = true;
                dirty_ = true;
            }
        } else if (fire & (VH_BTN_RIGHT | VH_BTN_CROSS)) {
            if (adjust_item(cfg, lang, cur_page, row_, +1, supports_backdrop, now)) {
                out.config_changed = true;
                dirty_ = true;
            }
        }

        if (dirty_) {
            out.need_render = true;
            dirty_ = false;
        }
        return out;
    }

    MenuRenderState build_view(const ViceConfig& cfg,
                               const vicehud_lang::ViceLang& lang,
                               bool supports_backdrop = true) const {
        MenuRenderState st{};
        st.tab = tab_;
        st.submenu = submenu_;
        st.in_submenu = (submenu_ != 0);
        st.row = row_;
        st.scroll = scroll_;
        const int page = active_page_id(tab_, submenu_);
        st.total_rows = tab_row_count(page);
        for (int i = 0; i < kTabCount; ++i) st.tab_names[i] = lang.tab_names[i].c_str();
        if (submenu_ == kSubmenuDialogue) {
            st.submenu_parent = lang.tab_names[0].c_str();
            st.submenu_title = lang.m_t0_label[1].c_str();
            st.submenu_status = summarize_dialogue_status(cfg, lang, supports_backdrop);
            const auto eff = cfg.effective_dialogue(true, supports_backdrop);
            st.show_square_hint = !eff.use_standalone_bar();
        }
        st.visible_count = std::min(kVisibleRows, st.total_rows - scroll_);
        st.items_above = scroll_;
        st.items_below = std::max(0, st.total_rows - (scroll_ + st.visible_count));
        const bool reset_all_armed = (reset_all_confirm_until_ms_ != 0);
        if (st.items_below > 0) {
            st.has_peek_next = true;
            st.peek_next = describe_item(cfg, lang, page, scroll_ + st.visible_count, supports_backdrop, reset_all_armed);
        }
        for (int i = 0; i < st.visible_count; ++i) {
            st.rows[i] = describe_item(cfg, lang, page, scroll_ + i, supports_backdrop, reset_all_armed);
            if (scroll_ + i == row_) {
                st.selected_desc = st.rows[i].desc;
                st.desc_tone = st.rows[i].desc_tone;
            }
        }
        st.toast = toast_;
        st.toast_tone = toast_tone_;
        return st;
    }
};

} // namespace vicehud_menu
