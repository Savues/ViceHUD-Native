#include "vice_config.h"
#include "game_profile.h"
#include "gfx_html.h"
#include "native_menu.h"
#include "web_proto.h"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

static void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

int main() try {
    // 1. Defaults & clamping
    ViceConfig cfg;
    check(cfg.enabled, "default enabled");
    check(cfg.npc_max_lines == 1, "default npc_max_lines == 1");
    check(cfg.menu_combo == 0, "default menu_combo == 0 (touchpad left)");

    cfg.npc_max_lines = -5;
    cfg.police_font_scale = 9.0f;
    cfg.menu_combo = 99;
    cfg.bilingual_dialogue = true;
    cfg.ui_lang = "invalid-code";
    cfg.clamp_all();
    check(cfg.npc_max_lines == 0, "npc_max_lines clamps to 0");
    check(std::fabs(cfg.police_font_scale - 2.50f) < 1e-4f, "police_font_scale clamps to 2.50");
    check(cfg.menu_combo == 5, "menu_combo clamps to 5");
    check(cfg.ui_lang == "auto", "invalid ui_lang falls back to auto");

    // 1b. Bilingual dialogue, bar scale/bottom_y & ui_lang JSON round-trip
    check(std::fabs(cfg.bilingual_font_scale - 1.00f) < 1e-4f, "default bilingual_font_scale == 1.00");
    check(std::fabs(cfg.bilingual_bottom_y - 2100.0f) < 1e-4f, "default bilingual_bottom_y == 2100");
    check(cfg.apply_json("{\"bilingual_dialogue\":true,\"bilingual_font_scale\":1.25,\"bilingual_bottom_y\":2120,\"ui_lang\":\"en\"}"),
          "apply_json accepts bilingual bar customization");
    check(cfg.bilingual_dialogue == true, "apply_json sets bilingual_dialogue=true");
    check(std::fabs(cfg.bilingual_font_scale - 1.25f) < 1e-4f, "apply_json sets bilingual_font_scale=1.25");
    check(std::fabs(cfg.bilingual_bottom_y - 2120.0f) < 1e-4f, "apply_json sets bilingual_bottom_y=2120");
    check(cfg.ui_lang == "en", "apply_json sets ui_lang=en");
    check(cfg.to_json().find("\"bilingual_dialogue\":true") != std::string::npos, "to_json includes bilingual_dialogue");
    check(cfg.to_json().find("\"bilingual_font_scale\":1.25") != std::string::npos, "to_json includes bilingual_font_scale");
    check(cfg.to_json().find("\"bilingual_bottom_y\":2120") != std::string::npos, "to_json includes bilingual_bottom_y");
    check(cfg.to_json().find("\"ui_lang\":\"en\"") != std::string::npos, "to_json includes ui_lang");

    // 2. npc_max_lines=0 & community npc_enabled=0 compatibility
    ViceConfig c2;
    c2.apply_kv("npc_enabled", "0");
    c2.clamp_all();
    check(c2.npc_max_lines == 0, "npc_enabled=0 disables NPC lines");
    check(std::fabs(c2.npc_min_gain - 0.045f) < 1e-4f, "disabling NPC preserves npc_min_gain");

    c2.apply_kv("npc_enabled", "1");
    check(c2.npc_max_lines == 1, "npc_enabled=1 restores 1 NPC line from 0");

    c2.apply_kv("npc_max_lines", "2");
    c2.apply_kv("npc_enabled", "1");
    check(c2.npc_max_lines == 2, "npc_enabled=1 preserves explicit 2 lines");

    // 3. JSON roundtrip including npc_max_lines == 0 & lyrics_hide_on_story
    ViceConfig c3;
    check(!c3.lyrics_hide_on_story, "default lyrics_hide_on_story == false");
    c3.npc_max_lines = 0;
    c3.lyrics_bilingual = false;
    c3.lyrics_hide_on_story = true;
    c3.menu_combo = 2;
    c3.lyrics_font_scale = 1.35f;
    std::string js = c3.to_json();
    check(js.find("\"npc_max_lines\":0") != std::string::npos, "to_json emits npc_max_lines:0");
    check(js.find("\"lyrics_hide_on_story\":true") != std::string::npos, "to_json emits lyrics_hide_on_story:true");

    ViceConfig c4;
    c4.apply_json(js);
    check(c4.npc_max_lines == 0, "apply_json preserves npc_max_lines=0");
    check(!c4.lyrics_bilingual, "apply_json preserves lyrics_bilingual=false");
    check(c4.lyrics_hide_on_story, "apply_json preserves lyrics_hide_on_story=true");
    check(c4.menu_combo == 2, "apply_json preserves menu_combo=2");
    check(std::fabs(c4.lyrics_font_scale - 1.35f) < 1e-3f, "apply_json preserves lyrics_font_scale");

    // 3b. v0.11.0 NPC placement defaults, clamping, legacy safety & JSON roundtrip
    ViceConfig c_npc;
    check(c_npc.npc_placement == 0, "default npc_placement == 0 (bar)");
    check(c_npc.npc_head_distance_m == 10, "default npc_head_distance_m == 10");
    check(c_npc.npc_head_scale_pct == 100, "default npc_head_scale_pct == 100");
    c_npc.apply_kv("npc_placement", "hybrid");
    c_npc.apply_kv("npc_head_distance_m", "14");
    c_npc.apply_kv("npc_head_scale_pct", "120");
    c_npc.clamp_all();
    check(c_npc.npc_placement == 1 && c_npc.npc_head_distance_m == 14 && c_npc.npc_head_scale_pct == 120, "hybrid config parsed");
    std::string j_npc = c_npc.to_json();
    check(j_npc.find("\"npc_placement\":\"hybrid\"") != std::string::npos, "to_json emits npc_placement:hybrid");
    ViceConfig c_npc2;
    c_npc2.apply_json(j_npc);
    check(c_npc2.npc_placement == 1 && c_npc2.npc_head_distance_m == 14 && c_npc2.npc_head_scale_pct == 120, "apply_json preserves npc placement");
    c_npc2.apply_kv("npc_placement", "invalid_mode");
    check(c_npc2.npc_placement == 0, "invalid npc_placement reverts to bar");

    // 4. Police tactical event classification
    auto rb = classify_tactical_event("dispatch", "前方已部署路障", "");
    check(rb.kind == PoliceTacticalKind::Roadblock, "roadblock classified");
    auto lost = classify_tactical_event("police", "我们失去目视了", "");
    check(lost.kind == PoliceTacticalKind::TargetLost && lost.breathing, "target lost breathing");
    auto disp = classify_tactical_event("dispatch", "收到，正在赶往现场", "");
    check(disp.kind == PoliceTacticalKind::NormalDispatch, "ordinary dispatch not misclassified as air unit");
    auto air = classify_tactical_event("air_unit", "空中监控中", "");
    check(air.kind == PoliceTacticalKind::AirUnit, "air unit classified");
    auto lost_tw = classify_tactical_event("police", "我們失去目視，正在搜尋周邊", "", true);
    check(lost_tw.kind == PoliceTacticalKind::TargetLost && lost_tw.breathing &&
          std::string(lost_tw.status_title) == "目標丟失", "zh-Hant target lost classified");
    auto down_tw = classify_tactical_event("police", "警員倒地，請求支援！", "", true);
    check(down_tw.kind == PoliceTacticalKind::OfficerDown &&
          std::string(down_tw.status_detail).find("火力升級") != std::string::npos, "zh-Hant officer down classified");

    // 5. Collision-free 5-slot virtual lyric pool allocator (regression test for v0.10.1 station-switch missing next line)
    struct FakeSlot {
        uint32_t track_id = 0;
        size_t cue_idx = static_cast<size_t>(-1);
        int role = -1;
        uint64_t free_after_ms = 0;
    };
    FakeSlot pool[5]{};

    // Case A: Mid-song tune-in / station switch (prev, cur, nxt all fresh -> must allocate 3 distinct slots!)
    auto a1 = assign_lyric_pool_slots(pool, 0x1111u, true, 4, true, 5, true, 6);
    check(a1.prev >= 0 && a1.cur >= 0 && a1.nxt >= 0, "mid-song tune-in allocates all 3 rows");
    check(a1.prev != a1.cur && a1.cur != a1.nxt && a1.prev != a1.nxt, "mid-song tune-in slots are distinct");

    // Commit slots to pool
    pool[a1.prev] = {0x1111u, 4, 1, 0};
    pool[a1.cur]  = {0x1111u, 5, 2, 0};
    pool[a1.nxt]  = {0x1111u, 6, 3, 0};

    // Case B: Normal line advance (5, 6, 7) -> prev reuses old cur, cur reuses old nxt, nxt gets a distinct fresh slot
    auto a2 = assign_lyric_pool_slots(pool, 0x1111u, true, 5, true, 6, true, 7);
    check(a2.prev == a1.cur, "line advance preserves prev <- old cur identity");
    check(a2.cur  == a1.nxt, "line advance preserves cur <- old nxt identity");
    check(a2.nxt >= 0 && a2.nxt != a2.prev && a2.nxt != a2.cur, "line advance allocates distinct fresh nxt");

    // Case C: Immediate station switch while 3 old slots are exiting (role==0) -> must allocate 3 distinct slots
    FakeSlot pool2[5]{};
    pool2[0] = {0x1111u, 5, 0, 1000};
    pool2[1] = {0x1111u, 6, 0, 1100};
    pool2[2] = {0x1111u, 7, 0, 1200};
    auto a3 = assign_lyric_pool_slots(pool2, 0x2222u, true, 10, true, 11, true, 12);
    check(a3.prev >= 0 && a3.cur >= 0 && a3.nxt >= 0, "station switch with 3 exiting slots allocates all 3 rows");
    check(a3.prev != a3.cur && a3.cur != a3.nxt && a3.prev != a3.nxt, "station switch slots are distinct");

    // Case D: 2-row mode (show_prev=false) fresh start -> must allocate BOTH cur & nxt distinctly
    FakeSlot pool3[5]{};
    auto a4 = assign_lyric_pool_slots(pool3, 0x3333u, false, 0, true, 1, true, 2);
    check(a4.prev == -1 && a4.cur >= 0 && a4.nxt >= 0 && a4.cur != a4.nxt, "2-row mode allocates both cur & nxt");

    // 6. Runtime ASLR GameProfile relocation (regression test for Issue #1 / #2)
    {
        auto id0 = relocate_game_profile(kProfiles[1], kNominalEbootBase);
        check(id0.player_ped_id == kProfiles[1].player_ped_id, "ASLR slide=0 preserves player_ped_id");
        check(id0.card_mbox_addr == kProfiles[1].card_mbox_addr, "ASLR slide=0 preserves card_mbox_addr");

        // Exact mapbase observed on FW 14.22 PPSA38500 01.003.001 (Issue #1)
        const uint64_t mb = 0x61fc8000ULL;
        const int64_t slide = static_cast<int64_t>(mb) - static_cast<int64_t>(kNominalEbootBase);
        auto rel = relocate_game_profile(kProfiles[1], mb);
        check(rel.player_ped_id == 0x68b60eb0ULL, "ASLR shifts 01.003.001 player_ped_id to 0x68b60eb0");
        check(rel.cave_sub - rel.hook_site == kProfiles[1].cave_sub - kProfiles[1].hook_site,
              "ASLR preserves relative branch delta cave_sub - hook_site");
        check(rel.pad_plt == kProfiles[1].pad_plt + static_cast<uint64_t>(slide), "ASLR shifts pad_plt");
        check(rel.vp_override == kProfiles[1].vp_override + static_cast<uint64_t>(slide), "ASLR shifts vp_override");
        check(rel.old_mbox_addr == 0ULL && rel.old_state_addr == 0ULL, "ASLR keeps optional 0 addresses as 0");
    }

    // 7. ViceLang multi-language resolution, external lang.ini override & custom tactical keywords (v0.12.0)
    {
        using namespace vicehud_lang;
        check(ViceLang::resolve_preset("auto", "Veyra-2026.12.7") == LangPreset::ZhHans, "auto bare tag -> ZhHans");
        check(ViceLang::resolve_preset("auto", "Veyra-2026.12.7:zh-Hant") == LangPreset::ZhHant, "auto zh-Hant -> ZhHant");
        check(ViceLang::resolve_preset("auto", "Veyra-2026.12.7:ko") == LangPreset::En, "auto :ko -> safe ASCII English");
        check(ViceLang::resolve_preset("en", "Veyra-2026.12.7") == LangPreset::En, "explicit en overrides zh-Hans DB");
        check(ViceLang::resolve_preset("auto", "ViceHUD-DB:v1.5.0:zh-Hans") == LangPreset::ZhHans, "auto clean ViceHUD-DB zh-Hans tag");
        check(ViceLang::resolve_preset("auto", "ViceHUD-DB:v1.5.0:zh-Hant") == LangPreset::ZhHant, "auto clean ViceHUD-DB zh-Hant tag");
        check(ViceLang::resolve_preset("auto", "ViceHUD-DB:v1.5.0:ja") == LangPreset::En, "auto clean ViceHUD-DB ja tag -> safe ASCII English");
        check(ViceLang::resolve_preset("auto", "zh-Hans") == LangPreset::ZhHans &&
              ViceLang::resolve_preset("auto", "zh-Hant") == LangPreset::ZhHant, "auto bare zh-Hans/zh-Hant tags");

        auto ko_lang = ViceLang::make_preset(LangPreset::En);
        check(ko_lang.wide_menu == true, "English preset enables wide_menu");
        check(ko_lang.apply_kv("code", "ko"), "apply_kv code");
        check(ko_lang.apply_kv("tag_police", "경찰"), "apply_kv tag_police");
        check(ko_lang.apply_kv("tac_officer_down_title", "긴급 경보"), "apply_kv tac_officer_down_title");
        check(ko_lang.apply_kv("kw_officer_down", "+경관 부상|경찰관 쓰러짐"), "apply_kv append kw_officer_down");

        auto ko_ev = classify_tactical_event("police", "경관 부상! 지원 요청!", "", ko_lang);
        check(ko_ev.kind == PoliceTacticalKind::OfficerDown, "custom Korean keyword triggers OfficerDown");
        check(std::string(ko_ev.status_title) == "긴급 경보", "custom Korean tactical title returned");

        // Built-in English keyword still works after '+' append
        auto en_ev = classify_tactical_event("police", "random", "We have an officer down!", ko_lang);
        check(en_ev.kind == PoliceTacticalKind::OfficerDown, "appended kw list preserves built-in English trigger");

        // P0-01 & P1-07 & P2-01 regression checks: safe placeholder replacement, code sanitization, strict item index
        check(vicehud_html::replace_first_int_placeholder("(%d%s%n more)", 3) == "(3%s%n more)",
              "P0-01: literal %d replacement never treats extra % specifiers as printf");
        auto bad_lang = ViceLang::make_preset(LangPreset::En);
        bad_lang.apply_kv("code", "ko<script>alert(1)</script>");
        check(bad_lang.active_code.find('<') == std::string::npos && bad_lang.active_code.size() <= 24,
              "P1-07: active_code strips HTML metacharacters and clamps length");
        std::string orig_t0_0 = bad_lang.m_t0_label[0];
        check(!bad_lang.apply_kv("t0_abc_label", "CORRUPT"), "P2-01: t0_abc_label rejected");
        check(!bad_lang.apply_kv("t0__label", "CORRUPT"), "P2-01: t0__label rejected");
        check(!bad_lang.apply_kv("t0_0abc_label", "CORRUPT"), "P2-01: t0_0abc_label rejected");
        check(bad_lang.m_t0_label[0] == orig_t0_0, "P2-01: invalid keys do not overwrite slot 0");
    }

    // 8. P1-01 & P1-02: Budget-aware Scaleform HTML never exceeds 447 B or truncates closing tags
    {
        auto verify_intact_html = [&](const std::string& html, const char* label) {
            check(!html.empty() && html.size() <= 447u, label);
            check(html.size() >= 4 && html.substr(html.size() - 4) == "</p>", label);
            // Count <font vs </font>
            size_t opens = 0, closes = 0, p = 0;
            while ((p = html.find("<font", p)) != std::string::npos) { ++opens; p += 5; }
            p = 0;
            while ((p = html.find("</font>", p)) != std::string::npos) { ++closes; p += 7; }
            check(opens == closes && opens >= 1, label);
        };

        std::string long_zh = "这是一段非常非常长的测试字幕文本，里面还包含了特殊符号 & < > 并且用来验证在最极端情况下是否会超出四百四十七字节上限导致标签截断或乱码！";
        std::string long_en = "This is an extraordinarily long English subtitle line with & < > symbols designed to exceed the 447-byte Scaleform HTML buffer if naive fixed truncation were used!";

        auto bil_bot = vicehud_html::build_tagged_bilingual_html(
            "center", "NPC", "#86EFAC", 42, "#FFFFFF", long_zh, 32, "#CBD5E1", long_en, true, 447);
        verify_intact_html(bil_bot.html, "P1-01: bilingual bottom slot 12 <= 447B with intact closing tags");
        check(!bil_bot.kept_text.empty() && !bil_bot.kept_en.empty(), "P1-01: keeps both primary and English text");

        auto bil_pol = vicehud_html::build_tagged_bilingual_html(
            "left", "Police", "#38BDF8", 29, "#FFFFFF", long_zh, 22, "#CBD5E1", long_en, true, 447);
        verify_intact_html(bil_pol.html, "P1-02: bilingual police card <= 447B with intact closing tags");

        auto bil_head = vicehud_html::build_npc_head_html(
            long_zh + "\n第二行继续测试 & < >", long_en + "\nSecond line & < >", 44, 32, true, 447);
        verify_intact_html(bil_head.html, "P1-01/03: bilingual overhead HTML <= 447B with intact closing tags");

        auto lyr = vicehud_html::build_lyric_html(long_zh, long_en, 35, 26, true, "#FFFFFF", "#CBD5E1", 447);
        verify_intact_html(lyr, "Lyric bilingual HTML <= 447B with intact closing tags");

        // R2-P2-02: Recycling unused English space keeps full long primary text when pair fits
        std::string med_zh(180, 'A');
        auto pair_fit = vicehud_html::build_tagged_bilingual_html(
            "center", "NPC", "#86EFAC", 42, "#FFFFFF", med_zh, 32, "#CBD5E1", "Hey!", true, 447);
        verify_intact_html(pair_fit.html, "R2-P2-02: pair fits cleanly <= 447B");
        check(pair_fit.kept_text == med_zh && pair_fit.kept_en == "Hey!",
              "R2-P2-02: short English does not force truncation of long primary text");

        // R2-P1-01 & R2-P1-02: Menu header, menu row block (with peek), footer, banner & tactical pill <= 447B
        std::string huge_tabs[4] = {
            "Allgemeine Einstellungen & Sprache",
            "Lauftext-Liedtexte & Banner <Test>",
            "Polizeifunk & Taktik-HUD > 100%",
            "NPC-Untertitel & Empfindlichkeit"
        };
        auto mhdr = vicehud_html::build_menu_header_html(
            "v0.12.1", "Offline-Einstellungen & Konfiguration", 7, 10, 4, 3, 2, huge_tabs, 447);
        verify_intact_html(mhdr, "R2-P1-02: menu header with long 4 tabs & arrows <= 447B");

        vicehud_html::MenuRowInput mrows[2] = {
            {"Zweisprachige Dialog-Untertitel & Lernmodus", "Aktiviert (4K Slot 12)", true},
            {"Polizeifunk-Empfindlichkeit & Schwellwert", "0.016 (Standard)", false}
        };
        auto mblk = vicehud_html::build_menu_row_block_html(
            mrows, 2, 30, 27, true,
            "Kopf-Untertitel Auslöseentfernung & Skala",
            "10 Meter (Hybrid)",
            "(↓ 3 weitere Optionen verfügbar)", 447);
        verify_intact_html(mblk, "R2-P1-01: menu row block with long labels + peek <= 447B");

        auto mftr = vicehud_html::build_menu_footer_html(
            "", long_zh + " " + long_en, "[L1/R1] Registerkarte wechseln · [Dreieck] Standard · [Kreis] Speichern", 447);
        verify_intact_html(mftr, "R2-P1-01: menu footer <= 447B");

        auto mban = vicehud_html::build_song_banner_html(
            "Blinding Lights (Super Extended Deluxe Edition & Remaster)",
            "THE WEEKND feat. Special Guests <Live>",
            "Flash FM Vice City International Super Long Custom Station Name & Radio",
            26, 20, 447);
        verify_intact_html(mban, "R2-P1-02: song/station banner <= 447B");

        auto tpill = vicehud_html::build_tactical_pill_html("#F87171", 25, long_zh, long_en, 447);
        verify_intact_html(tpill, "R2-P1-02: tactical pill <= 447B");

        // Native BMP station name validator: allows Korean Hangul, Russian Cyrillic & CJK, rejects control chars & emoji
        check(vicehud_html::is_valid_native_bmp_text("플래시 FM"), "BMP validator allows Korean Hangul station name");
        check(vicehud_html::is_valid_native_bmp_text("Радио Вайс"), "BMP validator allows Russian Cyrillic station name");
        check(vicehud_html::is_valid_native_bmp_text("闪电 FM"), "BMP validator allows CJK station name");
        check(!vicehud_html::is_valid_native_bmp_text("Bad\nCtrl"), "BMP validator rejects control chars");
        check(!vicehud_html::is_valid_native_bmp_text("Emoji \xF0\x9F\x94\xA5"), "BMP validator rejects 4-byte emoji");
    }

    // 9. P1-08 & R2-P1-04: Strict typed JSON parser rejects truncated, NaN, malformed, bad bool & decodes \uXXXX
    {
        ViceConfig c_strict;
        c_strict.bilingual_dialogue = false;
        c_strict.npc_max_lines = 1;
        c_strict.pol_min_gain = 0.016f;
        check(!c_strict.apply_json("{\"bilingual_dialogue\":true,\"npc_max_li"), "P1-08: truncated JSON rejected");
        check(!c_strict.bilingual_dialogue && c_strict.npc_max_lines == 1, "P1-08: rejected JSON does not mutate config");
        check(!c_strict.apply_json("not json"), "P1-08: non-JSON rejected");
        check(!c_strict.apply_json("{\"pol_min_gain\":nan}"), "R2-P1-04: nan rejected");
        check(!c_strict.apply_json("{\"pol_min_gain\":Infinity}"), "R2-P1-04: Infinity rejected");
        check(!c_strict.apply_json("{\"pol_min_gain\":0.04oops}"), "R2-P1-04: trailing junk in float rejected");
        check(!c_strict.apply_json("{\"bilingual_dialogue\":tru}"), "R2-P1-04: bad bool literal rejected");
        check(!c_strict.apply_json("{\"bilingual_dialogue\":true,}"), "R2-P1-04: trailing comma rejected");
        check(!c_strict.apply_json("{\"ui_lang\":\"invalid\"}"), "R2-P1-04: invalid enum rejected");
        check(!c_strict.apply_json("{\"unknown_field\":1}"), "R2-P1-04: unknown key rejected");
        check(!c_strict.apply_json("{\"npc_max_lines\":02}"), "R3-P2-01: leading-zero int rejected");
        check(!c_strict.apply_json("{\"lyrics_anim_ms\":0280}"), "R3-P2-01: leading-zero uint32 rejected");
        check(!c_strict.apply_json("{\"menu_combo\":-01}"), "R3-P2-01: negative leading-zero int rejected");
        check(std::fabs(c_strict.pol_min_gain - 0.016f) < 1e-6f, "R2-P1-04: failed parses never mutate config");

        check(c_strict.apply_json("{\"bilingual_dialogue\":true,\"npc_max_lines\":2,\"ui_lang\":\"\\u0065n\"}"),
              "R2-P1-04: valid JSON with \\u0065n escape accepted");
        check(c_strict.bilingual_dialogue && c_strict.npc_max_lines == 2 && c_strict.ui_lang == "en",
              "R2-P1-04: complete typed JSON applied atomically");
    }

    // 10. R2-P1-05 & R2-P2-01: HTTP header parsing & UTF-8 safe RuntimeStatus JSON
    {
        auto h_dup = vicehud_web::parse_http_headers(
            "POST /api/config HTTP/1.1\r\nContent-Length: 10\r\nContent-Length: 20");
        check(!h_dup.ok, "R2-P1-05: duplicate Content-Length rejected");

        auto h_te = vicehud_web::parse_http_headers(
            "POST /api/config HTTP/1.1\r\nTransfer-Encoding: chunked");
        check(h_te.ok && h_te.has_transfer_encoding, "R2-P1-05: Transfer-Encoding detected");

        auto h_ok = vicehud_web::parse_http_headers(
            "POST /api/config HTTP/1.1\r\nHost: ps5\r\nContent-Length: 42");
        check(h_ok.ok && h_ok.has_content_length && h_ok.content_length == 42u, "R2-P1-05: valid Content-Length parsed");

        vicehud_web::RuntimeStatus rs;
        rs.vhi_tag = std::string(63, 'X') + "中"; // 63 ASCII + 3-byte UTF-8 CJK = 66 bytes
        std::string rjs = rs.to_json();
        // Must truncate BEFORE the 3-byte CJK char (63 'X's), leaving zero dangling UTF-8 lead bytes!
        check(rjs.find("\"vhi_tag\":\"" + std::string(63, 'X') + "\"") != std::string::npos,
              "R2-P2-01: RuntimeStatus truncates UTF-8 cleanly at codepoint boundary");
    }

    // 11. R3-P0-01: End-to-end NativeMenuController -> MenuRenderState -> HTML builders across ALL tabs & presets
    {
        auto verify_menu_html = [&](const std::string& html, const char* what) {
            check(!html.empty() && html.size() <= VH_HTML_CAP - 1u, what);
            check(html.size() >= 11 && html.substr(html.size() - 11) == "</font></p>", what);
            size_t opens = 0, closes = 0, p = 0;
            while ((p = html.find("<font", p)) != std::string::npos) { ++opens; p += 5; }
            p = 0;
            while ((p = html.find("</font>", p)) != std::string::npos) { ++closes; p += 7; }
            check(opens == closes && opens >= 1, what);
        };

        // Default-initialized MenuItemView must never carry nullptr strings
        vicehud_menu::MenuItemView def_item{};
        check(def_item.label != nullptr && def_item.desc != nullptr, "R3-P0-01: MenuItemView defaults non-null");

        ViceConfig mcfg;
        mcfg.menu_combo = 4; // L1+R1+Down to drive menu open deterministically in test
        const vicehud_lang::LangPreset presets[3] = {
            vicehud_lang::LangPreset::ZhHans,
            vicehud_lang::LangPreset::ZhHant,
            vicehud_lang::LangPreset::En
        };
        for (auto pr : presets) {
            auto lang = vicehud_lang::ViceLang::make_preset(pr);
            vicehud_menu::NativeMenuController ctrl;
            uint64_t t = 1000;
            auto step_btn = [&](uint32_t btns) {
                vicehud_menu::PadSample ps{};
                ps.connected = true;
                ps.buttons = btns;
                t += 400;
                ctrl.update(ps, true, mcfg, lang, t);
            };
            // Open via L1+R1+Down hold, then release
            step_btn(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN);
            step_btn(VH_BTN_L1 | VH_BTN_R1 | VH_BTN_DOWN);
            step_btn(0);
            check(ctrl.is_open(), "R3-P0-01: menu opened in integration test");

            auto audit_current_view = [&]() {
                auto ms = ctrl.build_view(mcfg, lang);
                check(ms.peek_next.label != nullptr && ms.selected_desc != nullptr,
                      "R3-P0-01: MenuRenderState pointers non-null");
                auto hdr = ms.in_submenu
                    ? vicehud_html::build_menu_submenu_header_html(
                          ms.submenu_parent ? ms.submenu_parent : "",
                          ms.submenu_title ? ms.submenu_title : "",
                          ms.submenu_status,
                          ms.row + 1, ms.total_rows, ms.items_above, ms.items_below,
                          VH_HTML_CAP - 1, lang.ascii_nav)
                    : vicehud_html::build_menu_header_html(
                          "v0.14.0", lang.menu_title_sub, ms.row + 1, ms.total_rows,
                          ms.items_above, ms.items_below, ms.tab, ms.tab_names,
                          VH_HTML_CAP - 1, lang.ascii_nav);
                verify_menu_html(hdr, "R3-P0-01: live menu header HTML valid");
                const int row_sz = lang.wide_menu ? 28 : 30;
                for (int blk = 0; blk < 5; ++blk) {
                    int r0 = blk * 2;
                    if (r0 >= ms.visible_count) continue;
                    const bool has_peek = (blk == 4 && ms.has_peek_next);
                    vicehud_html::MenuRowInput r_in[2]{};
                    int rcnt = 0;
                    for (int k = 0; k < 2 && (r0 + k) < ms.visible_count; ++k) {
                        int idx = r0 + k;
                        r_in[rcnt++] = {ms.rows[idx].label ? ms.rows[idx].label : "",
                                        ms.rows[idx].value, (ms.scroll + idx == ms.row),
                                        ms.rows[idx].is_submenu, ms.rows[idx].disabled, lang.ascii_nav};
                    }
                    std::string more = has_peek
                        ? vicehud_html::replace_first_int_placeholder(lang.menu_more_fmt, ms.items_below)
                        : std::string{};
                    auto blk_html = vicehud_html::build_menu_row_block_html(
                        r_in, rcnt, row_sz, row_sz, has_peek,
                        has_peek ? std::string(ms.peek_next.label) : std::string{},
                        has_peek ? ms.peek_next.value : std::string{},
                        more, VH_HTML_CAP - 1);
                    verify_menu_html(blk_html, "R3-P0-01: live menu row block HTML valid");
                }
                const std::string& fhint = ms.in_submenu
                    ? (ms.show_square_hint ? lang.menu_sub_footer : lang.menu_sub_footer_std)
                    : lang.menu_footer;
                const auto ftr_tone = !ms.toast.empty() ? ms.toast_tone : ms.desc_tone;
                auto ftr = vicehud_html::build_menu_footer_html(
                    ms.toast, ms.selected_desc, fhint, VH_HTML_CAP - 1, ftr_tone);
                verify_menu_html(ftr, "R3-P0-01: live menu footer HTML valid");
            };

            // Audit Tab 0 (General, 4 rows), enter Dialogue Submenu (10 rows), exit, then cycle Tabs 1..3!
            for (int tab = 0; tab < 4; ++tab) {
                audit_current_view(); // Top of tab
                if (tab == 0) {
                    step_btn(VH_BTN_DOWN); step_btn(0);  // row 1: Dialogue Subtitles >
                    step_btn(VH_BTN_CROSS); step_btn(0); // enter submenu
                    audit_current_view();
                    for (int step = 0; step < 10; ++step) {
                        step_btn(VH_BTN_DOWN); step_btn(0);
                    }
                    audit_current_view();
                    step_btn(VH_BTN_CIRCLE); step_btn(0); // exit submenu back to Tab 0
                }
                for (int step = 0; step < 10; ++step) {
                    step_btn(VH_BTN_DOWN);
                    step_btn(0);
                }
                audit_current_view(); // Bottom of tab (items_below == 0, has_peek_next == false)
                step_btn(VH_BTN_R1);
                step_btn(0);
            }
        }
    }

    // 12. R3-P1-01: Atomic config save preserves existing file and cleans .tmp
    {
        auto dir = std::filesystem::temp_directory_path() / "vicehud_save_test";
        std::filesystem::create_directories(dir);
        auto cfg_file = dir / "config.ini";
        std::filesystem::remove(cfg_file);
        std::filesystem::remove(dir / "config.ini.tmp");

        ViceConfig s1;
        s1.npc_max_lines = 2;
        s1.bilingual_dialogue = true;
        check(s1.save(cfg_file.string().c_str()), "R3-P1-01: initial save succeeds");
        check(!std::filesystem::exists(dir / "config.ini.tmp"), "R3-P1-01: .tmp cleaned after initial save");

        ViceConfig s2;
        s2.npc_max_lines = 0;
        s2.ui_lang = "en";
        check(s2.save(cfg_file.string().c_str()), "R3-P1-01: atomic overwrite save succeeds");
        check(!std::filesystem::exists(dir / "config.ini.tmp"), "R3-P1-01: .tmp cleaned after overwrite");

        ViceConfig loaded;
        check(loaded.load(cfg_file.string().c_str()) && loaded.npc_max_lines == 0 && loaded.ui_lang == "en",
              "R3-P1-01: overwritten config reloaded intact");

        // Saving into a non-existent directory must fail cleanly
        auto bad_file = dir / "no_such_subdir" / "config.ini";
        check(!s2.save(bad_file.string().c_str()), "R3-P1-01: invalid target path returns false");
        std::filesystem::remove_all(dir);
    }

    // 13. v0.14.0 Verified Hard-Archetype NPC Speaker Roles (ps5/npc_roles.h + ViceLang + lang.ini)
    {
        using namespace vicehud_npc_roles;
        check(kNpcBankRoleCount == 285u, "npc_roles: exact verified bank table count == 285");

        size_t role_counts[8]{};
        for (size_t i = 0; i < kNpcBankRoleCount; ++i) {
            check(kNpcBankRoles[i].bank_val != 0ULL, "npc_roles: non-zero bank_val");
            const auto r = static_cast<uint8_t>(kNpcBankRoles[i].role);
            check(r >= 1u && r <= 7u, "npc_roles: entry role must be non-Generic valid archetype");
            ++role_counts[r];
            if (i > 0) {
                check(kNpcBankRoles[i].bank_val > kNpcBankRoles[i - 1].bank_val,
                      "npc_roles: table strictly ascending & duplicate-free");
            }
            check(lookup_npc_role_by_bank(kNpcBankRoles[i].bank_val) == kNpcBankRoles[i].role,
                  "npc_roles: binary search roundtrip exact");
        }
        check(role_counts[static_cast<uint8_t>(NpcRole::Gang)] == 160u, "npc_roles: gang count == 160");
        check(role_counts[static_cast<uint8_t>(NpcRole::Officer)] == 51u, "npc_roles: officer count == 51");
        check(role_counts[static_cast<uint8_t>(NpcRole::Elderly)] == 17u, "npc_roles: elderly count == 17");
        check(role_counts[static_cast<uint8_t>(NpcRole::Bartender)] == 16u, "npc_roles: bartender count == 16");
        check(role_counts[static_cast<uint8_t>(NpcRole::Homeless)] == 16u, "npc_roles: homeless count == 16");
        check(role_counts[static_cast<uint8_t>(NpcRole::Dancer)] == 15u, "npc_roles: dancer count == 15");
        check(role_counts[static_cast<uint8_t>(NpcRole::Military)] == 10u, "npc_roles: military count == 10");

        // Asset parsing valid & malformed/overflow edge cases
        check(parse_bank_val_from_asset("audio_306966000_008ad557") == 0x306966000ULL, "parse lowercase bank");
        check(parse_bank_val_from_asset("audio_5B967A000_12345678") == 0x5b967a000ULL, "parse uppercase bank");
        check(parse_bank_val_from_asset("audio_306966000_008ad557_s00001") == 0x306966000ULL, "parse suffixed asset");
        check(parse_bank_val_from_asset("") == 0ULL, "parse empty asset -> 0");
        check(parse_bank_val_from_asset("audio_") == 0ULL, "parse prefix-only -> 0");
        check(parse_bank_val_from_asset("audio__008ad557") == 0ULL, "parse empty bank -> 0");
        check(parse_bank_val_from_asset("audio_306966000") == 0ULL, "parse missing second underscore -> 0");
        check(parse_bank_val_from_asset("audio_306966000_") == 0ULL, "parse missing stream suffix -> 0");
        check(parse_bank_val_from_asset("audio_30696600g_008ad557") == 0ULL, "parse invalid hex -> 0");
        check(parse_bank_val_from_asset("audio_0123456789abcdef0_008ad557") == 0ULL, "parse 17-hex overflow -> 0");
        check(parse_bank_val_from_asset("other_306966000_008ad557") == 0ULL, "parse wrong prefix -> 0");
        check(parse_bank_val_from_asset("audio_000000000_008ad557") == 0ULL, "parse zero bank -> 0");

        // Representative real banks for all 7 hard archetypes
        check(lookup_npc_role_from_asset("audio_30ed72000_00000001") == NpcRole::Gang, "asset -> Gang");
        check(lookup_npc_role_from_asset("audio_306966000_008ad557") == NpcRole::Officer, "asset -> Officer");
        check(lookup_npc_role_from_asset("audio_377b78000_00000001") == NpcRole::Elderly, "asset -> Elderly");
        check(lookup_npc_role_from_asset("audio_5b967a000_00000001") == NpcRole::Bartender, "asset -> Bartender");
        check(lookup_npc_role_from_asset("audio_416640000_00000001") == NpcRole::Homeless, "asset -> Homeless");
        check(lookup_npc_role_from_asset("audio_47a945000_00000001") == NpcRole::Dancer, "asset -> Dancer");
        check(lookup_npc_role_from_asset("audio_5f74c8000_00000001") == NpcRole::Military, "asset -> Military");
        check(lookup_npc_role_from_asset("audio_fffffffff_00000001") == NpcRole::Generic, "unknown bank -> Generic");

        // All 8 purity-guard excluded mixed banks must safely fall back to Generic
        const char* excluded_assets[] = {
            "audio_33859b000_00000001", "audio_45b68c000_00000001",
            "audio_46e192000_00000001", "audio_4b1107000_00000001",
            "audio_4ba21e000_00000001", "audio_4d163b000_00000001",
            "audio_5346f7000_00000001", "audio_5e06ea000_00000001",
        };
        for (const char* ea : excluded_assets) {
            check(lookup_npc_role_from_asset(ea) == NpcRole::Generic,
                  "purity-excluded mixed bank stays Generic");
        }

        // ViceLang presets (zh-Hans / zh-Hant / en) & lang.ini overrides + explicit cue.role precedence
        const auto l_cn = vicehud_lang::ViceLang::make_preset(vicehud_lang::LangPreset::ZhHans);
        const auto l_tw = vicehud_lang::ViceLang::make_preset(vicehud_lang::LangPreset::ZhHant);
        const auto l_en = vicehud_lang::ViceLang::make_preset(vicehud_lang::LangPreset::En);
        check(l_cn.npc_role_tag(NpcRole::Gang) == "帮派成员", "zh-Hans Gang tag");
        check(l_cn.npc_role_tag(NpcRole::Officer) == "警员", "zh-Hans Officer tag");
        check(l_cn.npc_role_tag(NpcRole::Elderly) == "老人", "zh-Hans Elderly tag");
        check(l_cn.npc_role_tag(NpcRole::Bartender) == "酒保", "zh-Hans Bartender tag");
        check(l_cn.npc_role_tag(NpcRole::Homeless) == "流浪汉", "zh-Hans Homeless tag");
        check(l_cn.npc_role_tag(NpcRole::Dancer) == "舞者", "zh-Hans Dancer tag");
        check(l_cn.npc_role_tag(NpcRole::Military) == "军事守卫", "zh-Hans Military tag");
        check(l_cn.npc_role_tag(NpcRole::Generic) == "路人", "zh-Hans Generic tag");

        check(l_tw.npc_role_tag(NpcRole::Gang) == "幫派成員", "zh-Hant Gang tag");
        check(l_tw.npc_role_tag(NpcRole::Officer) == "警員", "zh-Hant Officer tag");
        check(l_tw.npc_role_tag(NpcRole::Homeless) == "流浪漢", "zh-Hant Homeless tag");
        check(l_tw.npc_role_tag(NpcRole::Military) == "軍事守衛", "zh-Hant Military tag");

        for (uint8_t ri = 0; ri <= 7; ++ri) {
            const std::string& et = l_en.npc_role_tag(static_cast<NpcRole>(ri));
            check(!et.empty(), "en role tag non-empty");
            for (unsigned char ch : et) {
                check(ch >= 0x20 && ch <= 0x7E, "en role tag pure printable ASCII");
            }
        }

        // lang.ini overrides, empty-override safe fallback, and explicit cue.role priority
        auto l_ov = l_cn;
        check(l_ov.apply_kv("tag_npc_gang", "黑帮"), "lang.ini override tag_npc_gang");
        check(l_ov.apply_kv("tag_npc_dancer", ""), "lang.ini empty override accepted");
        check(l_ov.npc_role_tag(NpcRole::Gang) == "黑帮", "overridden Gang tag active");
        check(l_ov.npc_role_tag(NpcRole::Dancer) == l_ov.tag_npc, "empty role override falls back to tag_npc");
        check(l_ov.resolve_npc_speaker_tag("自定义角色", NpcRole::Gang) == "自定义角色",
              "explicit cue.role takes precedence over bank archetype");
        check(l_ov.resolve_npc_speaker_tag("", NpcRole::Officer) == "警员",
              "empty cue.role resolves bank archetype when tag_npc not overridden");
        check(l_ov.resolve_npc_speaker_tag("", NpcRole::Generic) == "路人",
              "empty cue.role + Generic resolves tag_npc");

        // R4-P2-02: Legacy third-party lang.ini compatibility (only tag_npc defined, missing tag_npc_*)
        {
            // 1. Legacy Korean pack built on English preset (simulating :ko .vhi + v0.13.0 lang.ini)
            auto dir = std::filesystem::temp_directory_path() / "vicehud_legacy_lang_test";
            std::filesystem::create_directories(dir);
            auto ko_ini = dir / "ko_legacy.ini";
            {
                std::ofstream out(ko_ini, std::ios::binary);
                out << "code=ko\n";
                out << "tag_npc=\xED\x96\x89\xEC\x9D\xB8\n"; // "행인"
            }
            const auto l_ko = vicehud_lang::ViceLang::load_resolved("auto", "Veyra-v1.5.0:ko", ko_ini.string().c_str());
            check(l_ko.custom_loaded && l_ko.tag_npc == "\xED\x96\x89\xEC\x9D\xB8",
                  "R4-P2-02: legacy ko lang.ini loads custom tag_npc");
            for (uint8_t ri = 0; ri <= 7; ++ri) {
                check(l_ko.npc_role_tag(static_cast<NpcRole>(ri)) == "\xED\x96\x89\xEC\x9D\xB8",
                      "R4-P2-02: legacy lang.ini falls back all missing role tags to custom tag_npc (no English mix)");
            }
            check(l_ko.resolve_npc_speaker_tag("EXPLICIT_DB_SPEAKER", NpcRole::Gang) == "EXPLICIT_DB_SPEAKER",
                  "R4-P2-02: explicit cue.role keeps highest priority even with legacy lang.ini");

            // 2. Partial migration pack (defines tag_npc_gang BEFORE tag_npc + tag_npc_officer AFTER tag_npc)
            auto part_ini = dir / "ko_partial.ini";
            {
                std::ofstream out(part_ini, std::ios::binary);
                out << "code=ko\n";
                out << "tag_npc_gang=GangKR\n";
                out << "tag_npc=PasserbyKR\n";
                out << "tag_npc_officer=OfficerKR\n";
            }
            const auto l_part = vicehud_lang::ViceLang::load_resolved("auto", "Veyra-v1.5.0:ko", part_ini.string().c_str());
            check(l_part.npc_role_tag(NpcRole::Gang) == "GangKR",
                  "R4-P2-02: explicit tag_npc_gang before tag_npc preserved (order-independent)");
            check(l_part.npc_role_tag(NpcRole::Officer) == "OfficerKR",
                  "R4-P2-02: explicit tag_npc_officer after tag_npc preserved");
            check(l_part.npc_role_tag(NpcRole::Bartender) == "PasserbyKR" &&
                  l_part.npc_role_tag(NpcRole::Military) == "PasserbyKR" &&
                  l_part.npc_role_tag(NpcRole::Dancer) == "PasserbyKR",
                  "R4-P2-02: remaining unspecified roles fall back to custom tag_npc");

            // 3. Legacy non-English pack that happens to write tag_npc=NPC (same spelling as EN preset)
            auto de_ini = dir / "de_legacy.ini";
            {
                std::ofstream out(de_ini, std::ios::binary);
                out << "code=de\n";
                out << "tag_npc=NPC\n";
            }
            const auto l_de = vicehud_lang::ViceLang::load_resolved("auto", "Veyra-v1.5.0:de", de_ini.string().c_str());
            check(l_de.npc_role_tag(NpcRole::Gang) == "NPC" &&
                  l_de.npc_role_tag(NpcRole::Military) == "NPC",
                  "R4-P2-02: legacy pack setting tag_npc=NPC still prevents English role leakage");

            // 4. External lang.ini that does NOT touch tag_npc preserves full built-in preset role tags
            auto tweak_ini = dir / "tweak_only.ini";
            {
                std::ofstream out(tweak_ini, std::ios::binary);
                out << "menu_footer=Custom Footer\n";
            }
            const auto l_tweak = vicehud_lang::ViceLang::load_resolved("auto", "Veyra-v1.5.0:zh-Hans", tweak_ini.string().c_str());
            check(l_tweak.npc_role_tag(NpcRole::Gang) == "帮派成员" &&
                  l_tweak.npc_role_tag(NpcRole::Officer) == "警员",
                  "R4-P2-02: lang.ini without tag_npc preserves built-in zh-Hans role tags");

            // 5. Empty tag_npc= in lang.ini must not blank out the fallback tag
            auto l_empty_npc = l_en;
            check(l_empty_npc.apply_kv("tag_npc", ""), "R4-P2-02: empty tag_npc accepted gracefully");
            check(l_empty_npc.tag_npc == "NPC" && l_empty_npc.npc_role_tag(NpcRole::Gang) == "Gang Member",
                  "R4-P2-02: empty tag_npc does not erase built-in fallback or roles");

            std::filesystem::remove_all(dir);
        }
    }

    std::cout << "PASS vice_config, tactical classifier, lyric pool allocator, ASLR, ViceLang, NPC roles, HTML budget & menu E2E\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
