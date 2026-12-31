#include "lyric_layout.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

static void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

static bool is_valid_utf8(const std::string& s) {
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80u) { ++i; continue; }
        size_t need = 0;
        if ((c & 0xE0u) == 0xC0u) need = 2;
        else if ((c & 0xF0u) == 0xE0u) need = 3;
        else if ((c & 0xF8u) == 0xF0u) need = 4;
        else return false;
        if (i + need > s.size()) return false;
        for (size_t k = 1; k < need; ++k) {
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0u) != 0x80u) return false;
        }
        i += need;
    }
    return true;
}

static void assert_physical_invariants(const vicehud_lyric::AppliedRowState& prev,
                                       const vicehud_lyric::AppliedRowState& cur,
                                       const vicehud_lyric::AppliedRowState& nxt,
                                       const vicehud_lyric::LyricLayoutResult& lay,
                                       const char* ctx) {
    const float eps = 0.02f;
    if (cur.visible && !lay.cur_requires_truncate) {
        const float ch = (lay.eff_cur_h > 0.0f) ? lay.eff_cur_h : cur.h;
        check(cur.y >= -eps, ctx);
        check(cur.y + ch <= lay.clip_h + eps, ctx);
    }
    if (prev.visible) {
        check(prev.y >= -eps, ctx);
        check(prev.y + prev.h <= lay.clip_h + eps, ctx);
        if (cur.visible) {
            check(prev.y + prev.h <= cur.y + eps, ctx);
        } else if (nxt.visible) {
            check(prev.y + prev.h <= nxt.y + eps, ctx);
        }
    }
    if (nxt.visible) {
        check(nxt.y >= -eps, ctx);
        check(nxt.y + nxt.h <= lay.clip_h + eps, ctx);
        if (cur.visible && !lay.cur_requires_truncate) {
            const float ch = (lay.eff_cur_h > 0.0f) ? lay.eff_cur_h : cur.h;
            check(nxt.y >= cur.y + ch - eps, ctx);
        }
    }
}

int main() try {
    using namespace vicehud_lyric;

    // 1. Unified clip_height across startup, reload, and menu preview
    {
        check(std::fabs(compute_clip_height(1.0f, 824.0f) - 620.0f) < 1e-3f,
              "1.0x @ y=824 keeps exact 620px clip_h");
        check(std::fabs(compute_clip_height(0.8f, 824.0f) - 620.0f) < 1e-3f,
              "0.8x @ y=824 keeps 620px clip_h");
        const float h20 = compute_clip_height(2.0f, 820.0f);
        check(h20 >= 1050.0f && h20 <= 1240.0f,
              "2.0x @ y=820 scales clip_h past 1050px");
        check(std::fabs(compute_clip_height(2.5f, 820.0f) - kMaxClipH) < 1e-3f,
              "2.5x @ y=820 reaches max 1240px clip_h");
        check(std::fabs(compute_clip_height(2.0f, 1500.0f) - 620.0f) < 1e-3f,
              "lyrics_y=1500 bounds clip_h cleanly to 620px");
        check(std::fabs(compute_clip_height(2.0f, 1600.0f) - 520.0f) < 1e-3f,
              "lyrics_y=1600 bounds clip_h to 520px");
    }

    // 2. P2-02: Normal scales (1.0x, 1.2x, 1.4x) visual regression — short AND long wrapped CJK+EN + bold
    {
        for (float ls : {1.0f, 1.2f, 1.4f}) {
            const int p_zh = scale_font_px(27, ls), p_en = scale_font_px(20, ls);
            const int c_zh = scale_font_px(35, ls), c_en = scale_font_px(26, ls);
            const int n_zh = scale_font_px(30, ls), n_en = scale_font_px(22, ls);

            // 2A: Standard short bilingual lines
            LyricLayoutInput in{};
            in.font_scale = ls;
            in.lyrics_y   = 824.0f;
            in.has_prev = in.has_cur = in.has_nxt = true;
            in.prev_h = estimate_lyric_block_height("我一直在试图联系你", "I've been tryna call", p_zh, p_en, false);
            in.cur_h  = estimate_lyric_block_height("我说哦，我被炫目的灯光照晕了眼", "I said, ooh, I'm blinded by the lights", c_zh, c_en, true);
            in.cur_primary_only_h = estimate_lyric_block_height("我说哦，我被炫目的灯光照晕了眼", "", c_zh, c_en, true);
            in.nxt_h  = estimate_lyric_block_height("不，直到感受到你的触碰前我无法入眠", "No, I can't sleep until I feel your touch", n_zh, n_en, false);

            auto res = solve_lyric_vertical_layout(in);
            check(res.show_prev && res.show_cur && res.show_nxt, "normal short: keeps all 3 rows");
            check(!res.cur_lifted && !res.cur_drop_secondary && std::fabs(res.cur_scale_mul - 1.0f) < 1e-4f,
                  "normal short: no fallback triggered");
            check(std::fabs(res.y_cur - kBaseCurAnchorY * ls) < 1e-3f,
                  "normal short: preserves exact y_cur anchor");
            check(std::fabs(res.gap_prev - kBaseGapPrev * ls) < 1e-3f,
                  "normal short: preserves standard prev gap");
            check(std::fabs(res.gap_nxt - kBaseGapNxt * ls) < 1e-3f,
                  "normal short: preserves standard next gap");
            assert_physical_invariants({res.show_prev, res.y_prev, in.prev_h},
                                       {res.show_cur, res.y_cur, res.eff_cur_h},
                                       {res.show_nxt, res.y_nxt, in.nxt_h}, res, "normal short");

            // 2B: Long wrapped CJK+EN lines & bold current row at normal scales
            const std::string long_zh = "这是一段比较长的中文说唱歌词用来检验在常规缩放倍率下发生自动折行时的双语排版间距与上下边界安全";
            const std::string long_en = "This is a noticeably longer bilingual English lyric line with word boundaries that wraps cleanly onto two lines at normal font scales";
            LyricLayoutInput inL{};
            inL.font_scale = ls;
            inL.lyrics_y   = 824.0f;
            inL.has_prev = inL.has_cur = inL.has_nxt = true;
            inL.prev_h = estimate_lyric_block_height("较长的上一句中文字幕内容测试", "A medium previous English line", p_zh, p_en, false);
            inL.cur_h  = estimate_lyric_block_height(long_zh, long_en, c_zh, c_en, true);
            inL.cur_primary_only_h = estimate_lyric_block_height(long_zh, "", c_zh, c_en, true);
            inL.nxt_h  = estimate_lyric_block_height(long_zh, long_en, n_zh, n_en, false);
            check(estimate_wrapped_lines(long_zh, c_zh, true) >= 2, "normal long: bold CJK wraps to >=2 lines");
            check(estimate_wrapped_lines(long_en, c_en, false) >= 2, "normal long: EN wraps to >=2 lines");

            auto resL = solve_lyric_vertical_layout(inL);
            check(resL.show_cur && resL.show_nxt && !resL.cur_lifted,
                  "normal long: wrapped cur + wrapped nxt fit without lifting cur");
            assert_physical_invariants({resL.show_prev, resL.y_prev, inL.prev_h},
                                       {resL.show_cur, resL.y_cur, resL.eff_cur_h},
                                       {resL.show_nxt, resL.y_nxt, inL.nxt_h}, resL, "normal long");
        }
    }

    // 3. Issue #4 exact reproduction: Shot A & Shot B at lyrics_font_scale=2.0, lyrics_y=820
    {
        const float ls = 2.0f;
        const int p_zh = scale_font_px(27, ls), p_en = scale_font_px(20, ls);
        const int c_zh = scale_font_px(35, ls), c_en = scale_font_px(26, ls);
        const int n_zh = scale_font_px(30, ls), n_en = scale_font_px(22, ls);

        const std::string a_cur_zh = "钱，钱…我的事都在掌控中，身上戴着";
        const std::string a_cur_en = "dollar dollars keeps my shit in control, Draped up in";
        const std::string a_nxt_zh = "钻石和黄金，玩家们都涌进我的灵魂，我连续开着";
        const std::string a_nxt_en = "diamonds and gold, players all up in my soul, I pass the";

        const float a_prev_h = estimate_lyric_block_height("钱在唠那呢？", "Where the dough at?", p_zh, p_en, false);
        const float a_cur_h  = estimate_lyric_block_height(a_cur_zh, a_cur_en, c_zh, c_en, true);
        const float a_nxt_h  = estimate_lyric_block_height(a_nxt_zh, a_nxt_en, n_zh, n_en, false);

        LyricLayoutInput inA{};
        inA.font_scale = ls; inA.lyrics_y = 820.0f;
        inA.has_prev = inA.has_cur = inA.has_nxt = true;
        inA.prev_h = a_prev_h; inA.cur_h = a_cur_h; inA.nxt_h = a_nxt_h;
        inA.cur_primary_only_h = estimate_lyric_block_height(a_cur_zh, "", c_zh, c_en, true);
        auto resA = solve_lyric_vertical_layout(inA);
        check(resA.show_prev && resA.show_cur && resA.show_nxt, "Shot A: all 3 rows visible");
        assert_physical_invariants({resA.show_prev, resA.y_prev, inA.prev_h},
                                   {resA.show_cur, resA.y_cur, resA.eff_cur_h},
                                   {resA.show_nxt, resA.y_nxt, inA.nxt_h}, resA, "Shot A");

        const float b_cur_h = estimate_lyric_block_height(a_nxt_zh, a_nxt_en, c_zh, c_en, true);
        check(b_cur_h >= 310.0f && b_cur_h <= 360.0f, "Shot B: cur height calibrated near observed ~333px");
        LyricLayoutInput inB{};
        inB.font_scale = ls; inB.lyrics_y = 820.0f;
        inB.has_prev = inB.has_cur = inB.has_nxt = true;
        inB.prev_h = estimate_lyric_block_height(a_cur_zh, a_cur_en, p_zh, p_en, false);
        inB.cur_h  = b_cur_h;
        inB.cur_primary_only_h = estimate_lyric_block_height(a_nxt_zh, "", c_zh, c_en, true);
        inB.nxt_h  = a_nxt_h;
        auto resB = solve_lyric_vertical_layout(inB);
        check(resB.show_cur && resB.show_nxt, "Shot B: wrapped 2+2 cur & nxt both visible");
        check(!resB.cur_lifted && std::fabs(resB.y_cur - resA.y_cur) < 1e-3f,
              "Shot A -> Shot B: current anchor rock-steady");
        assert_physical_invariants({resB.show_prev, resB.y_prev, inB.prev_h},
                                   {resB.show_cur, resB.y_cur, resB.eff_cur_h},
                                   {resB.show_nxt, resB.y_nxt, inB.nxt_h}, resB, "Shot B");
    }

    // 4. Round 2 P1-01 regression: next & prev reflow hysteresis NEVER exceeds physical [0, clip_h]
    {
        // Exact P1-01 repro input: font_scale=2.0, lyrics_y=1500, cur_h=200, nxt_h=194, is_reflow=true, nxt_was_visible=true
        LyricLayoutInput p101{};
        p101.font_scale = 2.0f;
        p101.lyrics_y   = 1500.0f; // clip_h=620, y_cur=217, avail_below=203
        p101.has_cur = true;
        p101.has_nxt = true;
        p101.cur_h   = 200.0f;
        p101.nxt_h   = 194.0f;
        p101.is_reflow = true;
        p101.nxt_was_visible = true;
        auto r101 = solve_lyric_vertical_layout(p101);
        check(r101.show_nxt, "P1-01: nxt fits via tighter reflow gap (9px >= 8px) without flicker");
        check(r101.y_nxt + p101.nxt_h <= r101.clip_h + 0.01f,
              "P1-01: nxt bottom NEVER exceeds clip_h (620)");
        check(r101.y_nxt >= r101.y_cur + p101.cur_h + 8.0f - 0.01f,
              "P1-01: nxt keeps clean >=8px gap below cur");

        // Slightly taller nxt_h=200 (200+8=208 > 203): MUST degrade cleanly instead of clipping!
        LyricLayoutInput p101b = p101;
        p101b.nxt_h = 200.0f;
        auto r101b = solve_lyric_vertical_layout(p101b);
        check(!r101b.show_nxt, "P1-01b: nxt exceeding avail_below - reflow_min_gap degrades instead of clipping");

        // Symmetric top-edge prev reflow check (avail_above=217, prev_h=210 -> 210+8=218 > 217 -> must degrade!)
        LyricLayoutInput p101_top{};
        p101_top.font_scale = 2.0f;
        p101_top.lyrics_y   = 1500.0f;
        p101_top.has_prev = true;
        p101_top.has_cur  = true;
        p101_top.prev_h   = 210.0f;
        p101_top.cur_h    = 200.0f;
        p101_top.is_reflow = true;
        p101_top.prev_was_visible = true;
        auto r101t = solve_lyric_vertical_layout(p101_top);
        check(!r101t.show_prev, "P1-01 top: prev exceeding avail_above - reflow_min_gap degrades instead of overlapping");

        // prev_h=208 (208+8=216 <= 217): keeps visible at y_prev=0 with 9px gap, ZERO top clip & ZERO overlap
        p101_top.prev_h = 208.0f;
        auto r101t2 = solve_lyric_vertical_layout(p101_top);
        check(r101t2.show_prev && r101t2.y_prev >= 0.0f && r101t2.y_prev + p101_top.prev_h <= r101t2.y_cur - 8.0f + 0.01f,
              "P1-01 top fit: prev stays inside [0, y_cur - 8]");
    }

    // 5. Round 2 P1-02 regression: Current row NEVER gets positive reflow overflow tolerance
    {
        // Exact P1-02 repro input: font_scale=2.0, lyrics_y=1500, has_cur=true, cur_h=410, is_reflow=true
        LyricLayoutInput p102{};
        p102.font_scale = 2.0f;
        p102.lyrics_y   = 1500.0f; // clip_h=620, y_cur_nom=217, 217+410=627 > 620
        p102.has_cur    = true;
        p102.cur_h      = 410.0f;
        p102.is_reflow  = true;
        auto r102 = solve_lyric_vertical_layout(p102);
        check(r102.cur_lifted, "P1-02: overflowing cur MUST lift on reflow");
        check(r102.y_cur + p102.cur_h <= r102.clip_h + 0.01f,
              "P1-02: cur_end NEVER exceeds clip_h (620)");
        check(std::fabs(r102.y_cur - 210.0f) < 0.01f, "P1-02: cur lifted to exact 210.0px");
    }

    // 6. Round 2 P1-03 regression: continuous height transitions (large->small & small->large) + applied positions
    {
        // Exact P1-03 scenario: font_scale=2.0, lyrics_y=1500, prev_h=80, initial cur_h=500 -> measured cur_h=380
        LyricLayoutInput init{};
        init.font_scale = 2.0f;
        init.lyrics_y   = 1500.0f; // clip_h=620
        init.has_prev = true;
        init.has_cur  = true;
        init.prev_h   = 80.0f;
        init.cur_h    = 500.0f;
        auto r_init = solve_lyric_vertical_layout(init);
        check(r_init.cur_lifted && std::fabs(r_init.y_cur - 120.0f) < 0.01f, "P1-03 step1: cur lifted to 120");
        check(r_init.show_prev && std::fabs(r_init.y_prev - 0.0f) < 0.01f, "P1-03 step1: prev at 0");

        AppliedRowState live_prev{r_init.show_prev, r_init.y_prev, init.prev_h};
        AppliedRowState live_cur {r_init.show_cur,  r_init.y_cur,  r_init.eff_cur_h};
        AppliedRowState live_nxt {false, 0.0f, 0.0f};

        // 6A: Real runtime path (passes has_cur_y_actual=true, cur_y_actual=120): stays steady at 120, ZERO overlap
        LyricLayoutInput rf_actual = init;
        rf_actual.cur_h = 380.0f;
        rf_actual.is_reflow = true;
        rf_actual.prev_was_visible = live_prev.visible;
        rf_actual.has_cur_y_actual = true;
        rf_actual.cur_y_actual     = live_cur.y;
        auto r_rfA = solve_lyric_vertical_layout(rf_actual);
        auto appA = apply_lyric_reflow_state(live_prev, {true, live_cur.y, 380.0f}, live_nxt, r_rfA);
        check(!appA.cur_moved && std::fabs(appA.cur.y - 120.0f) < 0.01f,
              "P1-03A: keeps lifted cur anchor steady at 120 (no downward mid-cue jump)");
        assert_physical_invariants(appA.prev, appA.cur, appA.nxt, r_rfA, "P1-03A applied");

        // 6B: Even if solver restores nominal anchor (has_cur_y_actual=false -> y_cur=217, cur_lifted=false):
        //     apply_lyric_reflow_state MUST still synchronize cur to 217 so prev (93) NEVER overlaps cur!
        LyricLayoutInput rf_nom = init;
        rf_nom.cur_h = 380.0f;
        rf_nom.is_reflow = true;
        rf_nom.prev_was_visible = live_prev.visible;
        rf_nom.has_cur_y_actual = false;
        auto r_rfB = solve_lyric_vertical_layout(rf_nom);
        check(!r_rfB.cur_lifted && std::fabs(r_rfB.y_cur - 217.0f) < 0.01f, "P1-03B: nominal anchor 217");
        auto appB = apply_lyric_reflow_state(live_prev, {true, live_cur.y, 380.0f}, live_nxt, r_rfB);
        check(appB.cur_moved && std::fabs(appB.cur.y - 217.0f) < 0.01f,
              "P1-03B: apply synchronizes cur to 217 even when cur_lifted==false");
        assert_physical_invariants(appB.prev, appB.cur, appB.nxt, r_rfB, "P1-03B applied");

        // 6C: Small -> Large growth causing deadband bypass when old target_y would overlap!
        LyricLayoutInput g_init{};
        g_init.font_scale = 2.0f; g_init.lyrics_y = 1300.0f; // clip_h=820, y_cur=224
        g_init.has_prev = g_init.has_cur = g_init.has_nxt = true;
        g_init.prev_h = 120.0f; g_init.cur_h = 340.0f; g_init.nxt_h = 240.0f;
        auto rg1 = solve_lyric_vertical_layout(g_init);
        check(rg1.show_prev && rg1.show_cur && rg1.show_nxt, "P1-03C init: all 3 visible");
        // cur grows from 340 -> 355 (+15px), pushing avail_below from 256 -> 241 (240+8=248 > 241 -> fades nxt)
        LyricLayoutInput g_rf = g_init;
        g_rf.cur_h = 355.0f;
        g_rf.is_reflow = true;
        g_rf.prev_was_visible = rg1.show_prev;
        g_rf.nxt_was_visible  = rg1.show_nxt;
        g_rf.has_cur_y_actual = true;
        g_rf.cur_y_actual     = rg1.y_cur;
        auto rg2 = solve_lyric_vertical_layout(g_rf);
        auto appC = apply_lyric_reflow_state({rg1.show_prev, rg1.y_prev, g_rf.prev_h},
                                             {rg1.show_cur,  rg1.y_cur,  g_rf.cur_h},
                                             {rg1.show_nxt,  rg1.y_nxt,  g_rf.nxt_h}, rg2);
        check(appC.nxt_faded && !appC.nxt.visible && appC.prev.visible,
              "P1-03C: growth fades overflowing nxt while keeping prev intact");
        assert_physical_invariants(appC.prev, appC.cur, appC.nxt, rg2, "P1-03C applied");
    }

    // 7. Independent top vs bottom budgets (never pointlessly hide Previous when bottom is tight)
    {
        LyricLayoutInput bot_tight{};
        bot_tight.font_scale = 2.0f;
        bot_tight.lyrics_y   = 1480.0f; // clip_h=640, y_cur=224, avail_above=224, bottom_budget=416
        bot_tight.has_prev = bot_tight.has_cur = bot_tight.has_nxt = true;
        bot_tight.prev_h = 120.0f;
        bot_tight.cur_h  = 340.0f; // avail_below=76 < nxt_h=200
        bot_tight.nxt_h  = 200.0f;
        auto r = solve_lyric_vertical_layout(bot_tight);
        check(!r.cur_lifted && !r.show_nxt && r.show_prev && r.y_prev >= 0.0f,
              "Independent budget: prev NOT pointlessly hidden when bottom is tight");
    }

    // 8. Round 2 P2-01 regression: truthful eff_cur_h past kMinCurScaleMul + real UTF-8 truncation
    {
        LyricLayoutInput ext{};
        ext.font_scale = 2.5f;
        ext.lyrics_y   = 1600.0f; // clip_h = 520
        ext.has_cur    = true;
        ext.cur_h      = 1600.0f;
        ext.cur_primary_only_h = 1500.0f; // 1500 * 0.40 = 600 > 520!
        auto r = solve_lyric_vertical_layout(ext);
        check(r.show_cur && r.cur_lifted && r.cur_drop_secondary && r.cur_requires_truncate,
              "P2-01: signals cur_requires_truncate when even min-scaled primary exceeds clip_h");
        check(std::fabs(r.cur_scale_mul - kMinCurScaleMul) < 1e-4f,
              "P2-01: clamps scale multiplier to kMinCurScaleMul");
        check(r.eff_cur_h > r.clip_h,
              "P2-01: reports truthful eff_cur_h instead of faking min(clip_h, ...)");

        // Verify truncate_text_to_fit_height trims huge CJK string cleanly into clip_h
        std::string huge_zh;
        for (int k = 0; k < 25; ++k) huge_zh += "这是一段超长中文测试歌词内容";
        const int eff_px = scale_font_px(scale_font_px(35, 2.5f), r.cur_scale_mul);
        std::string trimmed = truncate_text_to_fit_height(huge_zh, eff_px, true, 240.0f, kDefaultLyricW);
        check(is_valid_utf8(trimmed), "P2-01: truncated UTF-8 is valid");
        check(trimmed.size() >= 3 && trimmed.substr(trimmed.size() - 3) == "...", "P2-01: ends with ellipsis");
        const float trimmed_h = estimate_lyric_block_height(trimmed, "", eff_px, eff_px, true, kDefaultLyricW);
        check(trimmed_h <= 240.0f + 0.01f, "P2-01: truncated text actually fits inside max_h");
    }

    // 9. Round 2 P1-04 & P2-03: metric-preserving flush, write failure handling, cache invalidation & retry recovery
    {
        VhMailbox ps5_mem{};
        // Simulate card_stub having written real measurements on slots 0, 4, 12, 16 (VHMBOX07 17 slots)
        ps5_mem.texts[0].measured_seq = 3u;  ps5_mem.texts[0].measured_w = 500.0f;  ps5_mem.texts[0].measured_h = 84.0f;
        ps5_mem.texts[4].measured_seq = 7u;  ps5_mem.texts[4].measured_w = 1120.5f; ps5_mem.texts[4].measured_h = 338.25f;
        ps5_mem.texts[12].measured_seq = 2u; ps5_mem.texts[12].measured_w = 900.0f; ps5_mem.texts[12].measured_h = 104.0f;
        ps5_mem.texts[16].measured_seq = 5u; ps5_mem.texts[16].measured_w = 740.0f; ps5_mem.texts[16].measured_h = 148.0f;

        VhMailbox shadow{};
        VhMailbox last_flushed{};
        bool have_last = false;

        shadow.master_visible = 1u;
        shadow.embed_fonts = 1u;
        shadow.clip_seq = 1u;
        shadow.clip_x = 2480.0f; shadow.clip_y = 820.0f; shadow.clip_w = 1284.0f; shadow.clip_h = 1116.0f;
        shadow.texts[4].flags = VH_TF_VISIBLE | VH_TF_SHADOW;
        shadow.texts[4].html_seq = 7u;
        shadow.texts[4].anim_seq = 1u;
        shadow.texts[4].y = 224.0f;
        shadow.texts[4].w = 1280.0f;
        shadow.texts[4].alpha = 1.0f;
        shadow.texts[4].measured_seq = 0u; // stale local value
        std::strcpy(shadow.texts[4].html, "<p>Shot B lyric</p>");

        auto healthy_write = [&](size_t off, const void* src, size_t len) -> bool {
            std::memcpy(reinterpret_cast<uint8_t*>(&ps5_mem) + off, src, len);
            return true;
        };

        // 9A: Inject failure on 3rd write call -> MUST return ok=false and invalidate have_last
        size_t call_no = 0;
        auto failing_write = [&](size_t off, const void* src, size_t len) -> bool {
            if (++call_no == 3u) return false;
            std::memcpy(reinterpret_cast<uint8_t*>(&ps5_mem) + off, src, len);
            return true;
        };
        auto st_fail = flush_mailbox_payload(shadow, last_flushed, have_last, failing_write);
        check(!st_fail.ok && !have_last, "P1-04: write failure returns ok=false and invalidates cache");

        // 9B: Retry with healthy writer -> fully syncs & sets have_last=true while preserving stub metrics
        auto st_full = flush_mailbox_payload(shadow, last_flushed, have_last, healthy_write);
        check(st_full.ok && have_last, "P1-04: retry after failure succeeds cleanly");
        check(ps5_mem.texts[0].measured_seq == 3u && std::fabs(ps5_mem.texts[0].measured_h - 84.0f) < 1e-3f,
              "P1-04: slot 0 stub metrics untouched");
        check(ps5_mem.texts[4].measured_seq == 7u && std::fabs(ps5_mem.texts[4].measured_h - 338.25f) < 1e-3f,
              "P1-04: slot 4 stub metrics untouched");
        check(ps5_mem.texts[12].measured_seq == 2u && std::fabs(ps5_mem.texts[12].measured_h - 104.0f) < 1e-3f,
              "P1-04: slot 12 stub metrics untouched");
        check(ps5_mem.texts[16].measured_seq == 5u && std::fabs(ps5_mem.texts[16].measured_h - 148.0f) < 1e-3f,
              "VHMBOX07: slot 16 stub metrics untouched");
        check(std::strcmp(ps5_mem.texts[4].html, "<p>Shot B lyric</p>") == 0 &&
              std::fabs(ps5_mem.texts[4].y - 224.0f) < 1e-3f,
              "P1-04: slot 4 payload fields synced intact");

        // 9C: No-op idle flush writes 0 calls / 0 bytes
        auto st_noop = flush_mailbox_payload(shadow, last_flushed, have_last, healthy_write);
        check(st_noop.ok && st_noop.write_calls == 0u && st_noop.bytes_written == 0u,
              "P2-03: unchanged mailbox performs 0 writes");

        // 9D: Single reflow move (only y + anim_seq changed on slot 4) -> skips html & skips header!
        shadow.texts[4].y = 240.0f;
        shadow.texts[4].anim_seq = 2u;
        auto st_move = flush_mailbox_payload(shadow, last_flushed, have_last, healthy_write);
        check(st_move.ok && st_move.write_calls == 2u && st_move.bytes_written == 60u,
              "P2-03: single-slot reflow writes exactly 2 slices (16B + 44B = 60B)");
        check(ps5_mem.texts[4].measured_seq == 7u && std::fabs(ps5_mem.texts[4].y - 240.0f) < 1e-3f,
              "P2-03: reflow write updates y while keeping measured_seq intact");

        // 9E: Single slot HTML change -> writes slices including html, preserves metrics, fails cleanly on mid-slot error
        shadow.texts[5].flags = VH_TF_VISIBLE | VH_TF_SHADOW;
        shadow.texts[5].html_seq = 1u;
        shadow.texts[5].y = 580.0f;
        std::strcpy(shadow.texts[5].html, "<p>Next line</p>");
        size_t f2 = 0;
        auto fail_slot5 = [&](size_t off, const void* src, size_t len) -> bool {
            if (++f2 == 2u) return false; // fail mid-slot5
            std::memcpy(reinterpret_cast<uint8_t*>(&ps5_mem) + off, src, len);
            return true;
        };
        auto st_mid_fail = flush_mailbox_payload(shadow, last_flushed, have_last, fail_slot5);
        check(!st_mid_fail.ok && !have_last, "P1-04: mid-slot write failure invalidates cache");
        auto st_rec = flush_mailbox_payload(shadow, last_flushed, have_last, healthy_write);
        check(st_rec.ok && have_last && std::strcmp(ps5_mem.texts[5].html, "<p>Next line</p>") == 0,
              "P1-04: recovery flush completes slot 5 cleanly");
        check(ps5_mem.texts[4].measured_seq == 7u, "P1-04: recovery still preserves slot 4 measured_seq");
    }

    // 10. Exhaustive sweep across BOTH is_reflow={false,true}, ALL 4 (prev_was_vis, nxt_was_vis) combos,
    //     AND continuous 2-step height transitions (grow & shrink) checking FINAL APPLIED DISPLAY POSITIONS!
    {
        size_t cases = 0;
        for (int si = 8; si <= 25; si += 2) {
            const float ls = static_cast<float>(si) * 0.1f;
            for (float ly : {200.0f, 600.0f, 820.0f, 1100.0f, 1400.0f, 1500.0f, 1600.0f}) {
                for (float mult : {0.8f, 1.5f, 2.5f, 4.0f}) {
                    const float ph = 60.0f * ls * mult;
                    const float ch = 80.0f * ls * mult;
                    const float cp = 46.0f * ls * mult;
                    const float nh = 66.0f * ls * mult;

                    // 10A: Direct sweep across is_reflow={false,true} x 4 visibility history combos
                    for (bool is_rf : {false, true}) {
                        for (int vm = 0; vm < (is_rf ? 4 : 1); ++vm) {
                            LyricLayoutInput in{};
                            in.font_scale = ls; in.lyrics_y = ly;
                            in.has_prev = in.has_cur = in.has_nxt = true;
                            in.prev_h = ph; in.cur_h = ch; in.cur_primary_only_h = cp; in.nxt_h = nh;
                            in.is_reflow = is_rf;
                            in.prev_was_visible = ((vm & 1) != 0);
                            in.nxt_was_visible  = ((vm & 2) != 0);
                            auto r = solve_lyric_vertical_layout(in);
                            check(std::isfinite(r.clip_h) && r.clip_h >= kMinClipH && r.clip_h <= kMaxClipH,
                                  "sweep: clip_h finite and bounded");
                            check(r.show_cur, "sweep: current row always visible");
                            assert_physical_invariants({r.show_prev, r.y_prev, ph},
                                                       {r.show_cur,  r.y_cur,  r.eff_cur_h},
                                                       {r.show_nxt,  r.y_nxt,  nh}, r, "sweep direct");
                            ++cases;
                        }
                    }

                    // 10B: Continuous 2-step transition (init -> reflow grow +25% AND init -> reflow shrink -25%)
                    //      verifying FINAL APPLIED display positions via apply_lyric_reflow_state()!
                    LyricLayoutInput in0{};
                    in0.font_scale = ls; in0.lyrics_y = ly;
                    in0.has_prev = in0.has_cur = in0.has_nxt = true;
                    in0.prev_h = ph; in0.cur_h = ch; in0.cur_primary_only_h = cp; in0.nxt_h = nh;
                    auto r0 = solve_lyric_vertical_layout(in0);

                    for (float delta : {0.75f, 1.05f, 1.25f}) {
                        for (bool pass_actual_cur : {true, false}) {
                            const float ph1 = ph * delta;
                            const float ch1 = ch * delta;
                            const float cp1 = cp * delta;
                            const float nh1 = nh * delta;

                            LyricLayoutInput in1 = in0;
                            in1.prev_h = ph1; in1.cur_h = ch1; in1.cur_primary_only_h = cp1; in1.nxt_h = nh1;
                            in1.is_reflow = true;
                            in1.prev_was_visible = r0.show_prev;
                            in1.nxt_was_visible  = r0.show_nxt;
                            in1.has_cur_y_actual = pass_actual_cur;
                            in1.cur_y_actual     = r0.y_cur;
                            auto r1 = solve_lyric_vertical_layout(in1);

                            const AppliedRowState old_p{r0.show_prev, r0.y_prev, ph1};
                            const AppliedRowState old_c{r0.show_cur,  r0.y_cur,  ch1};
                            const AppliedRowState old_n{r0.show_nxt,  r0.y_nxt,  nh1};
                            auto app = apply_lyric_reflow_state(old_p, old_c, old_n, r1);
                            assert_physical_invariants(app.prev, app.cur, app.nxt, r1, "sweep 2-step applied");
                            ++cases;
                        }
                    }

                    // 10C: Inter-line vocal-gap sweep (has_prev=true, has_cur=false, has_nxt=true)
                    {
                        LyricLayoutInput gap0{};
                        gap0.font_scale = ls; gap0.lyrics_y = ly;
                        gap0.has_prev = true; gap0.has_cur = false; gap0.has_nxt = true;
                        gap0.prev_h = ph; gap0.nxt_h = nh;
                        auto gr0 = solve_lyric_vertical_layout(gap0);
                        assert_physical_invariants({gr0.show_prev, gr0.y_prev, ph},
                                                   {false, 0.0f, 0.0f},
                                                   {gr0.show_nxt, gr0.y_nxt, nh}, gr0, "sweep gap init");
                        ++cases;

                        for (float delta : {0.75f, 1.25f}) {
                            LyricLayoutInput gap1 = gap0;
                            gap1.prev_h = ph * delta;
                            gap1.nxt_h  = nh * delta;
                            gap1.is_reflow = true;
                            gap1.prev_was_visible = gr0.show_prev;
                            gap1.nxt_was_visible  = gr0.show_nxt;
                            auto gr1 = solve_lyric_vertical_layout(gap1);
                            auto gapp = apply_lyric_reflow_state({gr0.show_prev, gr0.y_prev, gap1.prev_h},
                                                                 {false, 0.0f, 0.0f},
                                                                 {gr0.show_nxt, gr0.y_nxt, gap1.nxt_h}, gr1);
                            assert_physical_invariants(gapp.prev, gapp.cur, gapp.nxt, gr1, "sweep gap reflow");
                            ++cases;
                        }
                    }
                }
            }
        }
        std::cout << "  [lyric_layout sweep] verified " << cases
                  << " layout + reflow + applied-state transitions with 0 clip/overlap violations\n";
    }

    // 11. Round 3 R2-P1-01 regression: end-to-end measurement adoption -> solver -> apply_lyric_reflow_state
    {
        // Exact R2-P1-01 counterexample: font_scale=2.0, lyrics_y=1500, clip_h=620,
        // initial est_h=421.56 -> y_cur=198.44, measured_h=426.0 (+4.44px < 6px deadband!)
        float cur_est_h = 421.56f;
        bool cur_measured_done = false;

        // Invalid / out-of-range measurements are ignored and do NOT lock measured_done
        check(!adopt_lyric_measurement(cur_est_h, cur_measured_done, std::numeric_limits<float>::quiet_NaN()),
              "R2-P1-01: NaN measurement ignored");
        check(!adopt_lyric_measurement(cur_est_h, cur_measured_done, 5.0f),
              "R2-P1-01: tiny measurement ignored");
        check(!adopt_lyric_measurement(cur_est_h, cur_measured_done, 600.0f),
              "R2-P1-01: out-of-cap measurement ignored");
        check(!cur_measured_done && std::fabs(cur_est_h - 421.56f) < 1e-4f,
              "R2-P1-01: invalid measurements leave state intact");

        LyricLayoutInput init{};
        init.font_scale = 2.0f;
        init.lyrics_y   = 1500.0f;
        init.has_cur    = true;
        init.cur_h      = cur_est_h;
        auto r0 = solve_lyric_vertical_layout(init);
        check(std::fabs(r0.clip_h - 620.0f) < 1e-3f, "R2-P1-01: clip_h=620");
        check(std::fabs(r0.y_cur - 198.44f) < 1e-2f, "R2-P1-01: initial y_cur=198.44");

        // Valid sub-6px measurement (+4.44px) arrives from Scaleform -> MUST be adopted and trigger reflow!
        const bool need_reflow = adopt_lyric_measurement(cur_est_h, cur_measured_done, 426.0f);
        check(need_reflow && cur_measured_done && std::fabs(cur_est_h - 426.0f) < 1e-4f,
              "R2-P1-01: sub-6px valid measurement adopted into est_h");
        check(!adopt_lyric_measurement(cur_est_h, cur_measured_done, 430.0f),
              "R2-P1-01: measured_done prevents second adoption for same html_seq");

        LyricLayoutInput rf = init;
        rf.cur_h = cur_est_h;
        rf.is_reflow = true;
        rf.has_cur_y_actual = true;
        rf.cur_y_actual = r0.y_cur;
        auto r1 = solve_lyric_vertical_layout(rf);
        auto app = apply_lyric_reflow_state({}, {true, r0.y_cur, cur_est_h}, {}, r1);
        check(app.cur_moved && std::fabs(app.cur.y - 194.0f) < 1e-2f,
              "R2-P1-01: cur lifts from 198.44 to 194.0 instead of overflowing to 624.44");
        check(app.cur.y + cur_est_h <= r1.clip_h + 1e-3f,
              "R2-P1-01: applied cur bottom <= 620.0");
        assert_physical_invariants(app.prev, app.cur, app.nxt, r1, "R2-P1-01 cur overflow");

        // Sub-6px growth on cur that would push nxt past clip_h also triggers safety reflow
        float c2_h = 200.0f; bool c2_done = false;
        LyricLayoutInput cn0{};
        cn0.font_scale = 2.0f; cn0.lyrics_y = 1500.0f; // clip_h=620, y_cur=217
        cn0.has_cur = true; cn0.has_nxt = true;
        cn0.cur_h = c2_h; cn0.nxt_h = 195.0f; // avail_below=203 -> 195+8=203, tight at y_nxt=425 (bot=620)
        auto rn0 = solve_lyric_vertical_layout(cn0);
        // Simulate nxt initially visible at y_nxt=425 (reflow fit) and cur growing +4px to 204
        check(adopt_lyric_measurement(c2_h, c2_done, 204.0f), "R2-P1-01b: adopts +4px cur growth");
        LyricLayoutInput cn1 = cn0;
        cn1.cur_h = c2_h; cn1.is_reflow = true; cn1.nxt_was_visible = true;
        cn1.has_cur_y_actual = true; cn1.cur_y_actual = rn0.y_cur;
        auto rn1 = solve_lyric_vertical_layout(cn1);
        auto appn = apply_lyric_reflow_state({}, {true, rn0.y_cur, c2_h}, {true, 425.0f, cn1.nxt_h}, rn1);
        check(appn.nxt_faded && !appn.nxt.visible,
              "R2-P1-01b: sub-6px cur growth cleanly fades overflowing nxt");
        assert_physical_invariants(appn.prev, appn.cur, appn.nxt, rn1, "R2-P1-01b nxt fade");

        // Non-overflowing sub-6px measurement preserves anti-jitter deadband (0 visual movement!)
        float safe_h = 200.0f; bool safe_done = false;
        LyricLayoutInput s0{};
        s0.font_scale = 2.0f; s0.lyrics_y = 820.0f; // roomy clip_h=1116
        s0.has_prev = s0.has_cur = s0.has_nxt = true;
        s0.prev_h = 120.0f; s0.cur_h = safe_h; s0.nxt_h = 180.0f;
        auto rs0 = solve_lyric_vertical_layout(s0);
        check(adopt_lyric_measurement(safe_h, safe_done, 204.0f), "R2-P1-01c: adopts safe +4px");
        LyricLayoutInput s1 = s0;
        s1.cur_h = safe_h; s1.is_reflow = true;
        s1.prev_was_visible = rs0.show_prev; s1.nxt_was_visible = rs0.show_nxt;
        s1.has_cur_y_actual = true; s1.cur_y_actual = rs0.y_cur;
        auto rs1 = solve_lyric_vertical_layout(s1);
        auto apps = apply_lyric_reflow_state({rs0.show_prev, rs0.y_prev, s1.prev_h},
                                             {rs0.show_cur,  rs0.y_cur,  safe_h},
                                             {rs0.show_nxt,  rs0.y_nxt,  s1.nxt_h}, rs1);
        check(!apps.cur_moved && !apps.prev_moved && !apps.nxt_moved && !apps.prev_faded && !apps.nxt_faded,
              "R2-P1-01c: safe sub-6px measurement still triggers ZERO visual jitter");
        assert_physical_invariants(apps.prev, apps.cur, apps.nxt, rs1, "R2-P1-01c no jitter");
    }

    // 12. Round 3 R2-P2-01 regression: sub-0.5px illegal-position fixes MUST apply
    {
        // Exact R2-P2-01 repro: old_y=217, cur_h=403.25, clip_h=620 -> solved y=216.75 (delta=0.25 < 0.5)
        LyricLayoutInput p201{};
        p201.font_scale = 2.0f;
        p201.lyrics_y   = 1500.0f;
        p201.has_cur    = true;
        p201.cur_h      = 403.25f;
        p201.is_reflow  = true;
        p201.has_cur_y_actual = true;
        p201.cur_y_actual     = 217.0f;
        auto r = solve_lyric_vertical_layout(p201);
        check(std::fabs(r.y_cur - 216.75f) < 1e-4f, "R2-P2-01: solver produces 216.75");
        auto app = apply_lyric_reflow_state({}, {true, 217.0f, 403.25f}, {}, r);
        check(app.cur_moved && std::fabs(app.cur.y - 216.75f) < 1e-4f,
              "R2-P2-01: sub-0.5px illegal cur fix MUST apply");
        assert_physical_invariants(app.prev, app.cur, app.nxt, r, "R2-P2-01 cur");

        // Sub-0.5px illegal prev (y = -0.25) and illegal nxt (bottom = 620.25) MUST also apply
        LyricLayoutResult fake_lay{};
        fake_lay.clip_h = 620.0f;
        fake_lay.y_cur  = 217.0f;
        fake_lay.eff_cur_h = 180.0f;
        fake_lay.show_cur  = true;
        fake_lay.show_prev = true; fake_lay.y_prev = 0.0f;
        fake_lay.show_nxt  = true; fake_lay.y_nxt  = 420.0f;
        auto app_pn = apply_lyric_reflow_state({true, -0.25f, 100.0f},
                                               {true, 217.0f, 180.0f},
                                               {true, 420.25f, 200.0f}, fake_lay);
        check(app_pn.prev_moved && std::fabs(app_pn.prev.y - 0.0f) < 1e-4f,
              "R2-P2-01: sub-0.5px illegal prev top clip fix applies");
        check(app_pn.nxt_moved && std::fabs(app_pn.nxt.y - 420.0f) < 1e-4f,
              "R2-P2-01: sub-0.5px illegal nxt bottom clip fix applies");

        // Valid sub-0.5px drift on cur still suppressed by 0.5px deadband
        auto app_ok = apply_lyric_reflow_state({}, {true, 216.75f, 180.0f}, {}, fake_lay);
        check(!app_ok.cur_moved && std::fabs(app_ok.cur.y - 216.75f) < 1e-4f,
              "R2-P2-01: legal sub-0.5px drift keeps 0.5px deadband");
    }

    // 13. Round 3 R2-P2-02 regression: has_prev=true, has_cur=false, has_nxt=true never overlaps
    {
        // Case A: lifted Next (y_nxt=170) compresses Previous cleanly to y_prev=0 with 20px gap
        LyricLayoutInput gA{};
        gA.font_scale = 2.0f; gA.lyrics_y = 1500.0f; // clip_h=620, y_cur_nom=217
        gA.has_prev = true; gA.has_cur = false; gA.has_nxt = true;
        gA.prev_h = 150.0f; gA.nxt_h = 450.0f;
        auto rA = solve_lyric_vertical_layout(gA);
        check(rA.show_nxt && std::fabs(rA.y_nxt - 170.0f) < 1e-3f, "R2-P2-02A: nxt lifts to 170");
        check(rA.show_prev && std::fabs(rA.y_prev - 0.0f) < 1e-3f, "R2-P2-02A: prev fits above lifted nxt at y=0");
        assert_physical_invariants({rA.show_prev, rA.y_prev, gA.prev_h}, {},
                                   {rA.show_nxt, rA.y_nxt, gA.nxt_h}, rA, "R2-P2-02A");

        // Case B: taller Next (y_nxt=120) degrades Previous cleanly (Next > Previous)
        LyricLayoutInput gB = gA;
        gB.nxt_h = 500.0f;
        auto rB = solve_lyric_vertical_layout(gB);
        check(rB.show_nxt && !rB.show_prev, "R2-P2-02B: Next > Previous when lifted nxt leaves insufficient room");
        assert_physical_invariants({rB.show_prev, rB.y_prev, gB.prev_h}, {},
                                   {rB.show_nxt, rB.y_nxt, gB.nxt_h}, rB, "R2-P2-02B");

        // Case C: Reflow shrink at 1.0x scale (rf_min_gap=4px, y_cur_nom=112, clip_h=620):
        //         lifted Next shrinks 550 -> 545 (y_nxt: 70 -> 75, delta=5px <= 6px deadband),
        //         prev_h=70.5 solves to y_prev=0 (end=70.5 > old y_nxt=70!). Anchor deadband (0.5px)
        //         syncs Next to 75 so Previous [0,70.5] and Next [75,620] NEVER overlap!
        LyricLayoutInput gC{};
        gC.font_scale = 1.0f; gC.lyrics_y = 1500.0f;
        gC.has_prev = true; gC.has_cur = false; gC.has_nxt = true;
        gC.prev_h = 70.5f; gC.nxt_h = 545.0f; // lifted to y_nxt=75 (< y_cur_nom=112)
        gC.is_reflow = true; gC.prev_was_visible = true; gC.nxt_was_visible = true;
        auto rC = solve_lyric_vertical_layout(gC);
        check(rC.show_nxt && std::fabs(rC.y_nxt - 75.0f) < 1e-3f, "R2-P2-02C: lifted nxt solves to 75");
        check(rC.show_prev && std::fabs(rC.y_prev - 0.0f) < 1e-3f, "R2-P2-02C: prev solves to 0 (gap=4.5)");
        auto appC = apply_lyric_reflow_state({true, 0.0f, 70.5f}, {}, {true, 70.0f, 545.0f}, rC);
        check(appC.nxt_moved && std::fabs(appC.nxt.y - 75.0f) < 1e-3f,
              "R2-P2-02C: anchor nxt syncs cleanly within 0.5px when cur is absent");
        assert_physical_invariants(appC.prev, appC.cur, appC.nxt, rC, "R2-P2-02C");
    }

    // 14. Round 4 R3-P2-01 regression: aligned (8, 600) measurement bounds & 0.0f failure sentinel
    {
        // Boundary checks matching card_stub.c measure_member("textHeight", 0.0f, 8.0f, 600.0f)
        check(!is_valid_measured_height(0.0f),   "R3-P2-01: 0.0f stub failure sentinel rejected");
        check(!is_valid_measured_height(8.0f),   "R3-P2-01: 8.0f lower bound exclusive");
        check(is_valid_measured_height(8.01f),   "R3-P2-01: 8.01f accepted");
        check(is_valid_measured_height(590.0f),  "R3-P2-01: 590.0f accepted");
        check(is_valid_measured_height(599.9f),  "R3-P2-01: 599.9f accepted");
        check(!is_valid_measured_height(600.0f), "R3-P2-01: 600.0f upper bound exclusive");

        // Failure sentinel 0.0f NEVER corrupts est_h (replaces old 32.0f failure fallback)
        float fail_est_h = 350.0f;
        bool fail_done = false;
        check(!adopt_lyric_measurement(fail_est_h, fail_done, 0.0f),
              "R3-P2-01: stub failure sentinel 0.0f rejected without modifying est_h");
        check(!fail_done && std::fabs(fail_est_h - 350.0f) < 1e-4f,
              "R3-P2-01: failed measurement preserves safe estimate 350px");

        // Exact R3-P2-01 counterexample: font_scale=2.0, lyrics_y=1500, clip_h=620,
        // initial est_h=560 -> y_cur=60, measured_h=590 -> MUST adopt and lift y_cur to 30 (end=620)!
        float cur_est_h = 560.0f;
        bool cur_done = false;
        LyricLayoutInput init{};
        init.font_scale = 2.0f;
        init.lyrics_y   = 1500.0f;
        init.has_cur    = true;
        init.cur_h      = cur_est_h;
        auto r0 = solve_lyric_vertical_layout(init);
        check(std::fabs(r0.clip_h - 620.0f) < 1e-3f && std::fabs(r0.y_cur - 60.0f) < 1e-3f,
              "R3-P2-01: initial y_cur=60 for est_h=560");

        check(adopt_lyric_measurement(cur_est_h, cur_done, 590.0f),
              "R3-P2-01: 590px measurement adopted instead of rejected by 580px cap");
        check(cur_done && std::fabs(cur_est_h - 590.0f) < 1e-4f,
              "R3-P2-01: est_h updated to 590px");

        LyricLayoutInput rf = init;
        rf.cur_h = cur_est_h;
        rf.is_reflow = true;
        rf.has_cur_y_actual = true;
        rf.cur_y_actual = r0.y_cur;
        auto r1 = solve_lyric_vertical_layout(rf);
        auto app = apply_lyric_reflow_state({}, {true, r0.y_cur, cur_est_h}, {}, r1);
        check(app.cur_moved && std::fabs(app.cur.y - 30.0f) < 1e-3f,
              "R3-P2-01: lifts y_cur from 60 to 30 so 30+590=620 <= clip_h");
        assert_physical_invariants(app.prev, app.cur, app.nxt, r1, "R3-P2-01 590px");
    }

    // 15. PS5 live-test race-free master_visible ordering in flush_mailbox_payload()
    //     Eliminates 1-frame menu flash & orphan police/dialogue backdrop residue on menu open/close.
    {
        VhMailbox remote_mb{};
        // Simulate stale menu + preview slots lingering in PS5 RAM while menu was just hidden (master_visible == 0)
        remote_mb.master_visible = 0u;
        remote_mb.rects[1].flags = VH_RF_VISIBLE; // stale menu panel
        remote_mb.texts[0].flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP; // stale police preview
        remote_mb.texts[10].flags = VH_TF_VISIBLE; // stale menu header
        remote_mb.texts[12].flags = VH_TF_VISIBLE | VH_TF_HUG_STRIP; // stale dialogue preview

        VhMailbox shadow{};
        shadow.master_visible = 1u;
        shadow.embed_fonts = 1u;
        shadow.rects[0].flags = VH_RF_OWNED_BY_TEXT;
        shadow.rects[1].flags = VH_RF_OWNED_BY_TEXT;
        shadow.rects[8].flags = VH_RF_OWNED_BY_TEXT;
        shadow.texts[12].flags = VH_TF_VISIBLE | VH_TF_SHADOW | VH_TF_HUG_STRIP;
        shadow.texts[12].bg_rect_idx = 8;
        std::memcpy(shadow.texts[12].html, "LiveSub", 8);
        shadow.texts[12].html_seq = 2u;

        VhMailbox last_flushed{};
        bool have_last = false;
        std::vector<size_t> write_offs;
        bool saw_stale_while_master_on = false;

        auto st_on = flush_mailbox_payload(
            shadow, last_flushed, have_last,
            [&](size_t off, const void* data, size_t len) {
                write_offs.push_back(off);
                std::memcpy(reinterpret_cast<uint8_t*>(&remote_mb) + off, data, len);
                // Concurrent card_tick() check after EVERY individual write slice!
                if (remote_mb.master_visible != 0u) {
                    if ((remote_mb.texts[0].flags & VH_TF_VISIBLE) != 0u ||
                        (remote_mb.texts[10].flags & VH_TF_VISIBLE) != 0u ||
                        (remote_mb.rects[1].flags & VH_RF_VISIBLE) != 0u) {
                        saw_stale_while_master_on = true;
                    }
                }
                return true;
            });
        check(st_on.ok && have_last && !write_offs.empty(), "LiveFix-1: flush_on succeeds");
        check(write_offs.back() == offsetof(VhMailbox, master_visible),
              "LiveFix-1: turning master_visible ON writes master_visible strictly LAST");
        check(!saw_stale_while_master_on,
              "LiveFix-1: concurrent card_tick NEVER sees master_visible==1 alongside stale menu/preview slots");

        // Now turn master_visible OFF (0) alongside slot updates -> master_visible=0 MUST be written strictly FIRST!
        shadow.master_visible = 0u;
        shadow.texts[12].flags = 0u;
        write_offs.clear();
        auto st_off = flush_mailbox_payload(
            shadow, last_flushed, have_last,
            [&](size_t off, const void* data, size_t len) {
                write_offs.push_back(off);
                std::memcpy(reinterpret_cast<uint8_t*>(&remote_mb) + off, data, len);
                return true;
            });
        check(st_off.ok && write_offs.size() >= 2u &&
              write_offs.front() == offsetof(VhMailbox, master_visible) &&
              remote_mb.master_visible == 0u,
              "LiveFix-1: turning master_visible OFF writes master_visible=0 strictly FIRST");
    }

    std::cout << "PASS all lyric_layout Round 4 tests (P1-01..04, P2-01..03, R2-P1-01, R2-P2-01/02, R3-P2-01, LiveFix-1, Shot A/B, reflow & gap sweep)\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
