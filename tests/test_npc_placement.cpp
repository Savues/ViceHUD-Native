#include "npc_placement.hpp"
#include "vice_config.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace vicehud::npc;

namespace {

void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

NpcCandidate make_cand(CueKey key, ActorKey actor, const std::string& text,
                       uint64_t now_ms, uint64_t end_ms,
                       float x, float y, float dist_m = 6.0f,
                       Visibility vis = Visibility::Clear,
                       bool verified = true, bool projected = true,
                       uint64_t observed_offset_ms = 0,
                       bool render_rejected = false) {
    NpcCandidate c{};
    c.key = key;
    c.text = text;
    c.remaining_ms = (end_ms > now_ms) ? static_cast<uint32_t>(end_ms - now_ms) : 0u;
    c.audible = (c.remaining_ms > 0u);
    c.has_head_sample = true;
    c.sample.key = key;
    c.sample.actor = actor;
    c.sample.observed_ms = (now_ms >= observed_offset_ms) ? (now_ms - observed_offset_ms) : 0ULL;
    c.sample.x = x;
    c.sample.y = y;
    c.sample.distance_m = dist_m;
    c.sample.verified = verified;
    c.sample.projected = projected;
    c.sample.visibility = vis;
    c.render_rejected = render_rejected;
    return c;
}

FrameInput make_frame(uint64_t now_ms, std::vector<NpcCandidate> cands,
                      uint64_t session = 1, bool paused = false,
                      bool story = false, bool menu = false,
                      StageViewport vp = StageViewport::preset_2160p()) {
    FrameInput f{};
    f.now_ms = now_ms;
    f.session_id = session;
    f.enabled = true;
    f.paused = paused;
    f.story_active = story;
    f.menu_open = menu;
    f.viewport = vp;
    f.candidates = std::move(cands);
    return f;
}

PlacementConfig hybrid_cfg(int max_lines = 1, int max_head = 1) {
    PlacementConfig cfg{};
    cfg.mode = PlacementMode::Hybrid;
    cfg.max_lines = max_lines;
    cfg.max_head_slots = max_head;
    cfg.head_distance_m = 10.0f;
    cfg.head_scale_pct = 100;
    return cfg;
}

// Case 1: 单人遮挡 — 600 被树干挡住，800 恢复 -> 一直由同一头顶槽负责，不出现底栏副本
void test_01_short_occlusion() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 100, 1};
    ActorKey aA{42, 3};

    int slot0 = -1;
    for (uint64_t t = 0; t <= 1200; t += 50) {
        Visibility vis = (t >= 600 && t < 800) ? Visibility::Blocked : Visibility::Clear;
        auto ds = eng.update(make_frame(t, {make_cand(kA, aA, "这咖啡真不错。", t, 3000, 1200.f, 700.f, 5.5f, vis)}), cfg);
        check(ds.size() == 1, "case01: exactly one decision");
        check(ds[0].route == Route::Head, "case01: stays Head throughout short occlusion (no Bar duplicate)");
        if (slot0 < 0) slot0 = ds[0].head_slot;
        check(ds[0].head_slot == slot0, "case01: same head slot preserved");
        if (t >= 600 && t < 800) {
            check(ds[0].reason == Reason::OccludedGrace, "case01: reason is OccludedGrace");
        }
        if (t == 800) {
            check(ds[0].reason == Reason::HeadKept, "case01: restores cleanly without replay");
            check(ds[0].alpha > 0.95f, "case01: no fade-in replay on restore");
        }
    }
}

// Case 2: 长遮挡 — 600 遮挡持续至 1400 -> 首个达到 900 回退(余约2100)，1400后仍留底栏
void test_02_long_occlusion() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 101, 1};
    ActorKey aA{42, 3};

    for (uint64_t t = 0; t <= 1600; t += 50) {
        Visibility vis = (t >= 600 && t < 1400) ? Visibility::Blocked : Visibility::Clear;
        auto ds = eng.update(make_frame(t, {make_cand(kA, aA, "你听说昨晚海滩的事了吗？", t, 3000, 1200.f, 700.f, 6.0f, vis)}), cfg);
        check(ds.size() == 1, "case02: one decision");
        if (t < 900) {
            check(ds[0].route == Route::Head, "case02: Head before 300ms grace expires");
        } else if (t == 900) {
            check(ds[0].route == Route::Bar, "case02: falls back to Bar at 900ms");
            check(ds[0].reason == Reason::OccludedFallback, "case02: OccludedFallback reason");
            check(ds[0].remaining_ms == 2100u, "case02: remaining_ms == 2100");
        } else {
            check(ds[0].route == Route::Bar, "case02: stays Bar even after 1400ms visible again");
        }
    }
}

// Case 3: 句尾遮挡 — 2400 遮挡，2700 超时 -> 余 300 (<400)，不在底栏补闪
void test_03_tail_occlusion() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 102, 1};
    ActorKey aA{42, 3};

    for (uint64_t t = 0; t <= 2900; t += 100) {
        Visibility vis = (t >= 2400) ? Visibility::Blocked : Visibility::Clear;
        auto ds = eng.update(make_frame(t, {make_cand(kA, aA, "待会老地方见。", t, 3000, 1200.f, 700.f, 6.0f, vis)}), cfg);
        if (t < 2700) {
            check(ds[0].route == Route::Head, "case03: Head until 2700ms");
        } else if (t == 2700) {
            check(ds[0].route == Route::Hidden, "case03: <400ms left -> Hidden, no bottom flash");
            check(ds[0].reason == Reason::TooShortForBarFallback, "case03: TooShortForBarFallback");
        } else {
            check(ds[0].route != Route::Head, "case03: never returns to Head");
        }
    }
}

// Case 4: 甩镜 — 800 出画，870 返回；1500 再出画至 1800 -> 首次不贴边不补底栏；第二次回退一次
void test_04_whip_pan() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 103, 1};
    ActorKey aA{42, 3};

    int bar_transitions = 0;
    Route prev_route = Route::Hidden;
    for (uint64_t t = 0; t <= 2000; t += 10) {
        bool off = (t >= 800 && t < 870) || (t >= 1500 && t < 1800);
        Visibility vis = off ? Visibility::Offscreen : Visibility::Clear;
        auto ds = eng.update(make_frame(t, {make_cand(kA, aA, "看那辆车开得多快！", t, 3000,
                                                      off ? -400.f : 1200.f, 700.f, 6.0f, vis, true, !off)}), cfg);
        Route r = ds[0].route;
        if (t >= 800 && t < 870) {
            check(r == Route::Hidden && ds[0].reason == Reason::OffscreenGrace, "case04: first brief offscreen hides immediately without clamping or Bar");
        } else if (t == 870) {
            check(r == Route::Head, "case04: returns to Head at 870ms");
        } else if (t >= 1500 && t < 1620) {
            check(r == Route::Hidden && ds[0].reason == Reason::OffscreenGrace, "case04: second offscreen holds 120ms");
        } else if (t == 1620) {
            check(r == Route::Bar && ds[0].reason == Reason::OffscreenFallback, "case04: falls back to Bar at 1620ms");
        } else if (t >= 1800) {
            check(r == Route::Bar, "case04: stays Bar after returning on screen");
        }
        if (prev_route != Route::Bar && r == Route::Bar) ++bar_transitions;
        prev_route = r;
    }
    check(bar_transitions == 1, "case04: fell back to Bar exactly once");
}

// Case 5: 错绑 — 1000 时角色代次变更，语音实例不变 -> 撤旧行，不把剩余内容挂在新角色上
void test_05_actor_generation_change() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 104, 1};
    ActorKey gen1{42, 3};
    ActorKey gen2{42, 4}; // recycled pool slot, new generation!

    auto d0 = eng.update(make_frame(0, {make_cand(kA, gen1, "别挡我的路。", 0, 3000, 1200.f, 700.f)}), cfg);
    check(d0[0].route == Route::Head && d0[0].actor == gen1, "case05: starts on gen1");

    auto d1 = eng.update(make_frame(1000, {make_cand(kA, gen2, "别挡我的路。", 1000, 3000, 1200.f, 700.f)}), cfg);
    check(d1[0].route == Route::Bar, "case05: withdraws Head and falls back to Bar on generation mismatch");
    check(d1[0].reason == Reason::ActorChangedFallback, "case05: ActorChangedFallback");
    check(eng.active_head_slots() == 0, "case05: head slot cleared immediately");

    // Next frame must NOT attach to gen2 either
    auto d2 = eng.update(make_frame(1050, {make_cand(kA, gen2, "别挡我的路。", 1050, 3000, 1200.f, 700.f)}), cfg);
    check(d2[0].route == Route::Bar, "case05: never re-attaches remaining text to new actor");
}

// Case 6: 并发相同对白 — 两个实例同资源、同文本，位置分离 -> 分别持有唯一键，两个槽不互相覆盖
void test_06_concurrent_identical_dialogue() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(2, 2);
    CueKey k1{1, 201, 1};
    CueKey k2{1, 202, 1};
    ActorKey a1{10, 1};
    ActorKey a2{20, 1};

    auto ds = eng.update(make_frame(100, {
        make_cand(k1, a1, "让开！", 100, 3000, 900.f, 700.f),
        make_cand(k2, a2, "让开！", 100, 3000, 2900.f, 700.f),
    }), cfg);
    check(ds.size() == 2, "case06: two decisions");
    check(ds[0].route == Route::Head && ds[1].route == Route::Head, "case06: both Head");
    check(ds[0].head_slot != ds[1].head_slot, "case06: distinct head slots");
    check(ds[0].key == k1 && ds[1].key == k2, "case06: unique keys preserved");
    check(std::fabs(ds[0].anchor_x - 900.f) < 1.f && std::fabs(ds[1].anchor_x - 2900.f) < 1.f, "case06: independent positions");
}

// Case 7: 双人交叉 — 开启两条，A 和 B 从两侧接近并交叉 -> 至少一条回退，头顶框不重叠，不能互换绑定
void test_07_two_person_crossing() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(2, 2);
    CueKey kA{1, 301, 1};
    CueKey kB{1, 302, 1};
    ActorKey aA{11, 1};
    ActorKey aB{12, 1};

    int slotA = -1, slotB = -1;
    bool saw_fallback_during_cross = false;

    for (uint64_t t = 0; t <= 1000; t += 50) {
        float frac = static_cast<float>(t) / 1000.0f;
        float xA = 1000.f + frac * 1600.f; // 1000 -> 2600 (crosses around 1800)
        float xB = 2600.f - frac * 1600.f; // 2600 -> 1000
        auto ds = eng.update(make_frame(t, {
            make_cand(kA, aA, "今天天气真热啊。", t, 3000, xA, 650.f),
            make_cand(kB, aB, "是啊，快去买冰水。", t, 3000, xB, 650.f),
        }), cfg);
        check(ds.size() == 2, "case07: two decisions");
        if (t == 0) {
            check(ds[0].route == Route::Head && ds[1].route == Route::Head, "case07: starts with both Head");
            slotA = ds[0].head_slot;
            slotB = ds[1].head_slot;
        }
        if (ds[0].route == Route::Head) {
            check(ds[0].head_slot == slotA && ds[0].actor == aA, "case07: A never swaps slot or actor");
        }
        if (ds[1].route == Route::Head) {
            check(ds[1].head_slot == slotB && ds[1].actor == aB, "case07: B never swaps slot or actor");
        }
        if (ds[0].route == Route::Head && ds[1].route == Route::Head) {
            Rect r0{ds[0].x, ds[0].y, ds[0].box_w, ds[0].box_h};
            Rect r1{ds[1].x, ds[1].y, ds[1].box_w, ds[1].box_h};
            check(!r0.intersects(r1), "case07: head boxes never overlap");
        }
        if (std::fabs(xA - xB) < 100.f) {
            check(!(ds[0].route == Route::Head && ds[1].route == Route::Head), "case07: at least one falls back at crossing");
            saw_fallback_during_cross = true;
        }
    }
    check(saw_fallback_during_cross, "case07: verified crossing fallback");
}

// Case 8: 剧情插入 — 900 剧情开始，1700 结束 -> 当前 NPC 消失，旧句不复活
void test_08_story_preemption() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 401, 1};
    ActorKey aA{42, 3};

    auto d0 = eng.update(make_frame(500, {make_cand(kA, aA, "这边走。", 500, 3000, 1200.f, 700.f)}), cfg);
    check(d0[0].route == Route::Head, "case08: starts Head");

    auto d1 = eng.update(make_frame(900, {make_cand(kA, aA, "这边走。", 900, 3000, 1200.f, 700.f)}, 1, false, true), cfg);
    check(d1[0].route == Route::Hidden && d1[0].reason == Reason::StoryPreempt, "case08: cleared on story start");
    check(eng.active_head_slots() == 0, "case08: no active slots during story");

    auto d2 = eng.update(make_frame(1700, {make_cand(kA, aA, "这边走。", 1700, 3000, 1200.f, 700.f)}, 1, false, false), cfg);
    check(d2[0].route == Route::Hidden && d2[0].reason == Reason::StorySkipped, "case08: skipped cue does not resurrect after story");

    // Brand new cue after story is allowed!
    CueKey kB{1, 402, 1};
    auto d3 = eng.update(make_frame(1800, {make_cand(kB, aA, "刚才那是谁？", 1800, 4500, 1200.f, 700.f)}), cfg);
    check(d3[0].route == Route::Head, "case08: new cue after story enters Head");
}

// Case 9: 旧配置 — 缺新字段、旧关闭开关、非法模式各测一次 -> 分别保持底栏、关闭、底栏
void test_09_legacy_config() {
    // 9a: Missing new fields -> bar
    ViceConfig c1;
    c1.apply_kv("enabled", "1");
    c1.apply_kv("npc_max_lines", "1");
    c1.clamp_all();
    check(c1.npc_placement == 0, "case09a: missing npc_placement defaults to bar");
    check(c1.npc_head_distance_m == 10 && c1.npc_head_scale_pct == 100, "case09a: default distance=10, scale=100");

    // 9b: Legacy npc_enabled=0 -> disabled (max_lines=0) & immediately withdraws active NPC
    ViceConfig c2;
    c2.apply_kv("npc_placement", "hybrid");
    c2.apply_kv("npc_enabled", "0");
    c2.clamp_all();
    check(c2.npc_max_lines == 0, "case09b: npc_enabled=0 disables NPC");

    PlacementEngine eng;
    auto cfg_on = hybrid_cfg(1, 1);
    CueKey kA{1, 501, 1}; ActorKey aA{5, 1};
    auto d0 = eng.update(make_frame(0, {make_cand(kA, aA, "你好。", 0, 3000, 1200.f, 700.f)}), cfg_on);
    check(d0[0].route == Route::Head, "case09b: active before off");
    auto cfg_off = cfg_on; cfg_off.max_lines = c2.npc_max_lines;
    auto d1 = eng.update(make_frame(50, {make_cand(kA, aA, "你好。", 50, 3000, 1200.f, 700.f)}), cfg_off);
    check(d1[0].route == Route::Hidden && eng.active_head_slots() == 0, "case09b: immediately withdraws active NPC");

    // 9c: Illegal placement mode -> bar
    ViceConfig c3;
    c3.apply_kv("npc_placement", "head_only_invalid");
    c3.clamp_all();
    check(c3.npc_placement == 0, "case09c: illegal npc_placement falls back to bar");
}

// Case 10: 分辨率 — 1080p、2160p、非全屏安全区 -> 同一构图相对位置一致，中文不截断
void test_10_resolution_and_safe_area() {
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 601, 1}; ActorKey aA{7, 1};
    const std::string line = "前面的路封了，我们得绕过去。";

    PlacementEngine e4k, e1080, esafe;
    auto d4k = e4k.update(make_frame(0, {make_cand(kA, aA, line, 0, 3000, 3840.f * 0.30f, 2160.f * 0.35f)},
                                     1, false, false, false, StageViewport::preset_2160p()), cfg);
    auto d1080 = e1080.update(make_frame(0, {make_cand(kA, aA, line, 0, 3000, 1920.f * 0.30f, 1080.f * 0.35f)},
                                         1, false, false, false, StageViewport::preset_1080p()), cfg);
    check(d4k[0].route == Route::Head && d1080[0].route == Route::Head, "case10: both 4K and 1080p Head");
    float rx4k = (d4k[0].x + d4k[0].box_w * 0.5f) / 3840.f;
    float ry4k = (d4k[0].y + d4k[0].box_h) / 2160.f;
    float rx10 = (d1080[0].x + d1080[0].box_w * 0.5f) / 1920.f;
    float ry10 = (d1080[0].y + d1080[0].box_h) / 1080.f;
    check(std::fabs(rx4k - rx10) < 0.002f && std::fabs(ry4k - ry10) < 0.002f, "case10: relative placement identical across 1080p/2160p");
    check(d4k[0].wrapped_text == line && d1080[0].wrapped_text == line, "case10: Chinese text not truncated");

    // Tight non-fullscreen safe area where near-edge head cannot fit inside safe_rect -> clean fallback to Bar (no truncation)
    StageViewport tight{3840.f, 2160.f, {600.f, 400.f, 2640.f, 1360.f}};
    auto d_tight = esafe.update(make_frame(0, {make_cand(kA, aA, line, 0, 3000, 500.f, 700.f)},
                                           1, false, false, false, tight), cfg);
    check(d_tight[0].route == Route::Bar && d_tight[0].reason == Reason::LayoutConflictFallback, "case10: outside safe_rect falls back to Bar cleanly");

    // >2-line very long sentence -> whole line goes to Bar without truncation
    auto wlong = wrap_overhead_text("这是一段非常非常长的路人抱怨台词，用来验证超过两行宽度上限时绝不截断而是整体回退到底栏显示，确保玩家能完整读完。", 44.f, 720.f);
    check(!wlong.fits, "case10: >2 lines reports fits=false (no truncation)");
}

// Case 11: 切换与失败 — 读档、暂停恢复、菜单进退、显示端拒绝 -> 无陈旧文字，拒绝时不反复提交
void test_11_transitions_and_rejections() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    CueKey kA{1, 701, 1}; ActorKey aA{9, 1};

    // Start Head -> Pause for 500ms -> Resume into Clear -> grace not falsely expired, still Head!
    auto d0 = eng.update(make_frame(100, {make_cand(kA, aA, "等我一下。", 100, 3000, 1200.f, 700.f)}), cfg);
    check(d0[0].route == Route::Head, "case11: starts Head");
    auto dp = eng.update(make_frame(200, {make_cand(kA, aA, "等我一下。", 200, 3000, 1200.f, 700.f)}, 1, true), cfg);
    check(dp[0].route == Route::Hidden && dp[0].reason == Reason::PausedFreeze, "case11: hidden while paused");
    auto dr = eng.update(make_frame(700, {make_cand(kA, aA, "等我一下。", 700, 3000, 1200.f, 700.f)}, 1, false), cfg);
    check(dr[0].route == Route::Head, "case11: resumes Head when Clear");

    // Menu open -> clears slots
    auto dm = eng.update(make_frame(800, {make_cand(kA, aA, "等我一下。", 800, 3000, 1200.f, 700.f)}, 1, false, false, true), cfg);
    check(dm[0].route == Route::Hidden && eng.active_head_slots() == 0, "case11: menu open clears head");

    // Renderer rejection -> falls back to Bar and NEVER repeatedly resubmits to Head
    CueKey kB{1, 702, 1};
    auto d_ok = eng.update(make_frame(900, {make_cand(kB, aA, "这音乐太吵了。", 900, 4000, 1200.f, 700.f)}), cfg);
    check(d_ok[0].route == Route::Head, "case11: kB enters Head");
    auto d_rej = eng.update(make_frame(950, {make_cand(kB, aA, "这音乐太吵了。", 950, 4000, 1200.f, 700.f, 6.f, Visibility::Clear, true, true, 0, true)}), cfg);
    check(d_rej[0].route == Route::Bar && d_rej[0].reason == Reason::RenderRejected, "case11: render rejection moves to Bar");
    auto d_after = eng.update(make_frame(1000, {make_cand(kB, aA, "这音乐太吵了。", 1000, 4000, 1200.f, 700.f)}), cfg);
    check(d_after[0].route == Route::Bar && d_after[0].reason == Reason::RenderRejected, "case11: rejected cue never resubmitted to Head");

    // Reload save (session_id changes 1 -> 2) -> purges all history/slots
    CueKey kOld{1, 703, 1};
    eng.update(make_frame(1100, {make_cand(kOld, aA, "旧档台词。", 1100, 4000, 1200.f, 700.f)}, 1), cfg);
    check(eng.active_head_slots() == 1, "case11: active in session 1");
    auto d_new = eng.update(make_frame(1200, {}, 2), cfg);
    check(d_new.empty() && eng.active_head_slots() == 0, "case11: session change clears stale slots");
}

// Case 12: 失效数据 — 非有限数、负距离、过期样本(>100ms)、时钟倒退 -> 无越界异常，清理历史按旧规则处理
void test_12_invalid_data_and_clock_regression() {
    PlacementEngine eng;
    auto cfg = hybrid_cfg(1, 1);
    ActorKey aA{9, 1};

    // NaN coordinate
    CueKey k1{1, 801, 1};
    auto d1 = eng.update(make_frame(1000, {make_cand(k1, aA, "测试一。", 1000, 4000,
                                                     std::numeric_limits<float>::quiet_NaN(), 700.f)}), cfg);
    check(d1[0].route == Route::Bar && d1[0].reason == Reason::InvalidData, "case12: NaN falls back to Bar");

    // Negative distance
    CueKey k2{1, 802, 1};
    auto d2 = eng.update(make_frame(1050, {make_cand(k2, aA, "测试二。", 1050, 4000, 1200.f, 700.f, -2.5f)}), cfg);
    check(d2[0].route == Route::Bar && d2[0].reason == Reason::InvalidData, "case12: negative distance falls back to Bar");

    // Stale sample (>100ms old)
    CueKey k3{1, 803, 1};
    auto d3 = eng.update(make_frame(1200, {make_cand(k3, aA, "测试三。", 1200, 4000, 1200.f, 700.f, 5.f, Visibility::Clear, true, true, 150)}), cfg);
    check(d3[0].route == Route::Bar && d3[0].reason == Reason::StaleSample, "case12: stale >100ms falls back to Bar");

    // Clock regression -> clears previous slot history cleanly
    CueKey k4{1, 804, 1};
    auto d4 = eng.update(make_frame(1300, {make_cand(k4, aA, "测试四。", 1300, 4000, 1200.f, 700.f)}), cfg);
    check(d4[0].route == Route::Head, "case12: k4 enters Head");
    auto d5 = eng.update(make_frame(900, {make_cand(k4, aA, "测试四。", 900, 4000, 1200.f, 700.f)}), cfg);
    check(d5[0].route == Route::Head && d5[0].reason == Reason::HeadShown, "case12: clock regression resets history cleanly");
}

// Bonus: Dual-speaker outdoor cafe scenario comparison (Bar mode vs M1 Single-Head Hybrid mode)
void run_cafe_ab_comparison() {
    PlacementEngine eng_bar, eng_hyb;
    PlacementConfig cfg_bar{}; cfg_bar.mode = PlacementMode::Bar; cfg_bar.max_lines = 1;
    PlacementConfig cfg_hyb = hybrid_cfg(1, 1);

    CueKey kSit{1, 901, 1}, kStand{1, 902, 1};
    ActorKey aSit{101, 1}, aStand{102, 2};

    int bar_on_bar = 0, hyb_on_head = 0, hyb_on_bar = 0, hyb_hidden = 0;
    for (uint64_t t = 0; t <= 3400; t += 100) {
        std::vector<NpcCandidate> cands;
        // Sitting NPC speaks [0, 1800), camera pans away at [1100, 1800)
        if (t < 1800) {
            bool off = (t >= 1100);
            cands.push_back(make_cand(kSit, aSit, "这家露天餐厅的风景真不错。", t, 1800,
                                      off ? -300.f : 1200.f, 820.f, 5.2f,
                                      off ? Visibility::Offscreen : Visibility::Clear, true, !off));
        }
        // Standing NPC replies [1900, 3400), back in frame
        if (t >= 1900 && t < 3400) {
            cands.push_back(make_cand(kStand, aStand, "是啊，晚上这里更热闹。", t, 3400,
                                      2520.f, 680.f, 5.8f, Visibility::Clear, true, true));
        }
        auto db = eng_bar.update(make_frame(t, cands), cfg_bar);
        auto dh = eng_hyb.update(make_frame(t, cands), cfg_hyb);
        for (const auto& d : db) if (d.route == Route::Bar) ++bar_on_bar;
        for (const auto& d : dh) {
            if (d.route == Route::Head) ++hyb_on_head;
            else if (d.route == Route::Bar) ++hyb_on_bar;
            else ++hyb_hidden;
        }
    }
    check(bar_on_bar == 33, "cafe A/B: bar mode shows all 33 active ticks on Bar");
    check(hyb_on_head >= 24 && hyb_on_bar >= 4 && hyb_hidden <= 2, "cafe A/B: hybrid routes in-frame to Head, offscreen to Bar cleanly");
    std::cout << "  [Cafe A/B] BarMode(Bar=" << bar_on_bar << ") vs SingleHybrid(Head="
              << hyb_on_head << ", BarFallback=" << hyb_on_bar << ", GraceHidden=" << hyb_hidden << ")\n";
}

// Bonus 2: 3D World-Space Gimbal Stabilizer verification (zero nod/bob jitter, silky walk/sit follow)
void test_13_head_gimbal_3d() {
    HeadGimbal3D g;
    float x = 0, y = 0, z = 0;
    check(g.update(10.0f, 20.0f, 5.0f, 16.0f, x, y, z), "gimbal: init ok");
    check(std::fabs(x - 10.0f) < 1e-4f && std::fabs(z - 5.0f) < 1e-4f, "gimbal: starts at head");

    // 1. Standing & talking: head nods +/-8cm Z and sways +/-10cm XY -> 0.000m anchor movement!
    for (int i = 0; i < 60; ++i) {
        float ang = static_cast<float>(i) * 0.35f;
        float rx = 10.0f + 0.10f * std::cos(ang);
        float ry = 20.0f + 0.09f * std::sin(ang);
        float rz = 5.0f + 0.08f * std::sin(ang * 1.7f);
        g.update(rx, ry, rz, 16.0f, x, y, z);
        check(std::fabs(x - 10.0f) < 1e-5f && std::fabs(y - 20.0f) < 1e-5f && std::fabs(z - 5.0f) < 1e-5f,
              "gimbal: standing head-nod & sway produce zero drift");
    }

    // 2. Walking 1.0m forward with +/-6cm stride bounce -> XY follows smoothly, Z stays 100% locked!
    for (int i = 1; i <= 40; ++i) {
        float rx = 10.0f + 0.025f * static_cast<float>(i);
        float rz = 5.0f + 0.06f * std::sin(static_cast<float>(i) * 0.6f);
        g.update(rx, 20.0f, rz, 16.0f, x, y, z);
        check(std::fabs(z - 5.0f) < 1e-5f, "gimbal: walking stride bounce absorbed on Z");
    }
    check(x > 10.6f && x <= 11.0f, "gimbal: walking XY followed smoothly");

    // 3. Sitting down (-0.55m Z) -> exceeds Z deadzone and smoothly lowers anchor
    for (int i = 0; i < 40; ++i) {
        g.update(11.0f, 20.0f, 4.45f, 16.0f, x, y, z);
    }
    check(std::fabs(z - 4.45f) < 0.06f, "gimbal: sitting down lowers anchor smoothly");

    // 4. 2D Adaptive 1-Euro EIS Stabilizer: attenuates 2Hz walking camera bob while tracking fast pans cleanly
    ScreenStabilizer1Euro eis;
    float sx = 0, sy = 0;
    check(eis.update(1920.0f, 900.0f, 16.0f, 2160.0f, sx, sy), "eis: init ok");
    float max_bob_dev = 0.0f;
    for (int i = 1; i <= 120; ++i) {
        // 2Hz player walking camera bob (+/-24px vertical, +/-10px horizontal)
        float t = static_cast<float>(i) * 0.016f;
        float ry = 900.0f + 24.0f * std::sin(2.0f * 3.1415926f * 2.0f * t);
        float rx = 1920.0f + 10.0f * std::cos(2.0f * 3.1415926f * 1.0f * t);
        eis.update(rx, ry, 16.0f, 2160.0f, sx, sy);
        if (i >= 30) max_bob_dev = std::max(max_bob_dev, std::fabs(sy - 900.0f));
    }
    check(max_bob_dev < 14.0f, "eis: attenuates +/-24px 2Hz walking camera bob significantly");

    // Fast intentional pan (+1200px/s -> +19.2px/frame for 30 frames = +576px) -> responsive low lag
    float pan_x = 1920.0f;
    for (int i = 0; i < 30; ++i) {
        pan_x += 19.2f;
        eis.update(pan_x, 900.0f, 16.0f, 2160.0f, sx, sy);
    }
    check(std::fabs(pan_x - sx) < 40.0f, "eis: fast camera pan tracks responsively with low lag");
}

static void test_14_bilingual_overhead_bbox() {
    PlacementEngine eng_mono, eng_bil;
    PlacementConfig cfg{};
    cfg.mode = PlacementMode::Hybrid;
    cfg.max_lines = 1;
    cfg.max_head_slots = 1;

    FrameInput in{};
    in.now_ms = 1000;
    in.viewport = StageViewport::preset_2160p();
    NpcCandidate nc{};
    nc.key = {1, 42, 1};
    nc.text = "快看那边！";
    nc.remaining_ms = 2500;
    nc.has_head_sample = true;
    nc.sample.key = nc.key;
    nc.sample.actor = {10, 1};
    nc.sample.observed_ms = 1000;
    nc.sample.x = 1200.0f;
    nc.sample.y = 900.0f;
    nc.sample.distance_m = 4.0f;
    nc.sample.verified = true;
    nc.sample.projected = true;
    nc.sample.visibility = Visibility::Clear;
    in.candidates.push_back(nc);

    auto d_mono = eng_mono.update(in, cfg);
    check(d_mono.size() == 1 && d_mono[0].route == Route::Head, "mono overhead fits");

    in.candidates[0].sub_text = "Hey, look right over there near the beach!";
    auto d_bil = eng_bil.update(in, cfg);
    check(d_bil.size() == 1 && d_bil[0].route == Route::Head, "bilingual overhead fits");
    check(d_bil[0].box_h > d_mono[0].box_h + 20.0f, "P1-03: bilingual overhead expands box_h for English line");
    check(d_bil[0].box_w > d_mono[0].box_w, "P1-03: bilingual overhead expands box_w for wider English line");
    check(d_bil[0].y < d_mono[0].y - 15.0f, "P1-03: bilingual overhead lifts box upward so English never covers face");
    check(!d_bil[0].wrapped_sub_text.empty(), "P1-03: Decision carries wrapped_sub_text");
}

static void test_15_story_cooldown_vs_active() {
    PlacementEngine eng;
    PlacementConfig cfg{};
    cfg.mode = PlacementMode::Hybrid;
    cfg.max_lines = 1;
    cfg.max_head_slots = 1;

    auto make_frame = [](uint64_t now, bool story_act, bool story_cd) {
        FrameInput in{};
        in.now_ms = now;
        in.viewport = StageViewport::preset_2160p();
        in.story_active = story_act;
        in.story_cooldown = story_cd;
        NpcCandidate nc{};
        nc.key = {1, 99, 1};
        nc.text = "刚过完剧情马上开讲";
        nc.remaining_ms = 4000;
        nc.has_head_sample = true;
        nc.sample.key = nc.key;
        nc.sample.actor = {77, 1};
        nc.sample.observed_ms = now;
        nc.sample.x = 1400.0f;
        nc.sample.y = 900.0f;
        nc.sample.distance_m = 4.0f;
        nc.sample.verified = true;
        nc.sample.projected = true;
        nc.sample.visibility = Visibility::Clear;
        in.candidates.push_back(nc);
        return in;
    };

    // During 2s story_cooldown (after story ends), NPC cue is temporarily hidden (NOT permanently StorySkipped)
    auto d1 = eng.update(make_frame(1800, false, true), cfg);
    check(d1.size() == 1 && d1[0].route == Route::Hidden && d1[0].reason == Reason::StoryCooldown,
          "R2-P1-03: cue during story_cooldown is hidden with Reason::StoryCooldown");

    // Once cooldown ends at 2050ms, the SAME cue resumes immediately instead of being permanently buried!
    auto d2 = eng.update(make_frame(2050, false, false), cfg);
    check(d2.size() == 1 && d2[0].route == Route::Head,
          "R2-P1-03: cue started during story_cooldown resumes cleanly after cooldown ends");

    // In contrast, real story_active STILL permanently skips the interrupted cue when allow_bar_during_story==false
    auto d3 = eng.update(make_frame(2200, true, false), cfg);
    check(d3.size() == 1 && d3[0].route == Route::Hidden && d3[0].reason == Reason::StoryPreempt,
          "R2-P1-03: real story_active preempts active cue");
    auto d4 = eng.update(make_frame(2500, false, false), cfg);
    check(d4.size() == 1 && d4[0].route == Route::Hidden && d4[0].reason == Reason::StorySkipped,
          "R2-P1-03: real story_active keeps interrupted cue StorySkipped");
}

static void test_16_independent_bar_during_story() {
    PlacementEngine eng;
    PlacementConfig cfg{};
    cfg.mode = PlacementMode::Hybrid;
    cfg.max_lines = 1;
    cfg.max_head_slots = 1;

    auto mk = [](uint64_t now, uint64_t inst, bool story_act, bool story_cd, bool allow_bar) {
        FrameInput in{};
        in.now_ms = now;
        in.viewport = StageViewport::preset_2160p();
        in.story_active = story_act;
        in.story_cooldown = story_cd;
        in.allow_bar_during_story = allow_bar;
        NpcCandidate nc{};
        nc.key = {1, inst, 1};
        nc.text = "独立对话栏在剧情期间继续显示路人台词";
        nc.remaining_ms = 4000;
        nc.has_head_sample = true;
        nc.sample.key = nc.key;
        nc.sample.actor = {88, 1};
        nc.sample.observed_ms = now;
        nc.sample.x = 1400.0f;
        nc.sample.y = 900.0f;
        nc.sample.distance_m = 4.0f;
        nc.sample.verified = true;
        nc.sample.projected = true;
        nc.sample.visibility = Visibility::Clear;
        in.candidates.push_back(nc);
        return in;
    };

    // Normal gameplay: enters Head cleanly (not duplicated to Bar)
    auto d0 = eng.update(mk(1000, 100, false, false, true), cfg);
    check(d0.size() == 1 && d0[0].route == Route::Head && eng.active_head_slots() == 1,
          "case16: normal gameplay routes to Head");

    // Story starts with allow_bar_during_story=true: clears Head, falls back cleanly to Bar!
    auto d1 = eng.update(mk(1200, 100, true, false, true), cfg);
    check(d1.size() == 1 && d1[0].route == Route::Bar && eng.active_head_slots() == 0,
          "case16: story_active + independent hides Head and falls back to Bar");

    // Story cooldown with allow_bar_during_story=true: remains cleanly on Bar
    auto d2 = eng.update(mk(1800, 100, false, true, true), cfg);
    check(d2.size() == 1 && d2[0].route == Route::Bar && eng.active_head_slots() == 0,
          "case16: story_cooldown + independent stays on Bar");

    // Brand new NPC cue after story ends returns cleanly to Head
    auto d3 = eng.update(mk(4200, 101, false, false, true), cfg);
    check(d3.size() == 1 && d3[0].route == Route::Head && eng.active_head_slots() == 1,
          "case16: new NPC cue after story resumes Head placement");

    // Yield mode skips cue during story; clear_story_skipped() unblocks it on live config change
    auto d4 = eng.update(mk(4500, 102, true, false, false), cfg);
    check(d4[0].route == Route::Hidden && d4[0].reason == Reason::StoryPreempt, "case16: yield preempts");
    eng.clear_story_skipped();
    auto d5 = eng.update(mk(4600, 102, false, false, true), cfg);
    check(d5[0].route == Route::Head, "case16: clear_story_skipped resets skipped set cleanly");
}

} // namespace

int main() try {
    test_01_short_occlusion();
    test_02_long_occlusion();
    test_03_tail_occlusion();
    test_04_whip_pan();
    test_05_actor_generation_change();
    test_06_concurrent_identical_dialogue();
    test_07_two_person_crossing();
    test_08_story_preemption();
    test_09_legacy_config();
    test_10_resolution_and_safe_area();
    test_11_transitions_and_rejections();
    test_12_invalid_data_and_clock_regression();
    run_cafe_ab_comparison();
    test_13_head_gimbal_3d();
    test_14_bilingual_overhead_bbox();
    test_15_story_cooldown_vs_active();
    test_16_independent_bar_during_story();
    std::cout << "PASS all 16 npc_placement offline tests + cafe A/B + 3D gimbal + bilingual + cooldown + independent story bar\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
