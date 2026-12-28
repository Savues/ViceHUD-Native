#include "vice_config.h"
#include "game_profile.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

static void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

int main() {
    // 1. Defaults & clamping
    ViceConfig cfg;
    check(cfg.enabled, "default enabled");
    check(cfg.npc_max_lines == 1, "default npc_max_lines == 1");
    check(cfg.menu_combo == 0, "default menu_combo == 0 (touchpad left)");

    cfg.npc_max_lines = -5;
    cfg.police_font_scale = 9.0f;
    cfg.menu_combo = 99;
    cfg.clamp_all();
    check(cfg.npc_max_lines == 0, "npc_max_lines clamps to 0");
    check(std::fabs(cfg.police_font_scale - 2.50f) < 1e-4f, "police_font_scale clamps to 2.50");
    check(cfg.menu_combo == 5, "menu_combo clamps to 5");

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

    std::cout << "PASS vice_config, tactical classifier, lyric pool allocator & ASLR relocation\n";
    return 0;
}
