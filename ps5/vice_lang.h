#pragma once
// ViceHUD Native v0.13.0 — Multi-Language UI, Tags & Tactical Keyword Engine
// Built-in packs: Simplified Chinese (zh-Hans), Traditional Chinese (zh-Hant), English (en).
// Supports zero-recompile external overrides via /data/vicehud/lang.ini (UTF-8 key=value).

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>

namespace vicehud_lang {

enum class LangPreset : uint8_t {
    ZhHans = 0,
    ZhHant = 1,
    En = 2,
};

inline bool contains_ci_str(const std::string& hay, const std::string& needle) {
    if (needle.empty() || hay.size() < needle.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        size_t j = 0;
        for (; j < needle.size(); ++j) {
            unsigned char a = static_cast<unsigned char>(hay[i + j]);
            unsigned char b = static_cast<unsigned char>(needle[j]);
            if (std::tolower(a) != std::tolower(b)) break;
        }
        if (j == needle.size()) return true;
    }
    return false;
}

inline bool match_pipe_keywords(const std::string& primary, const std::string& en, const std::string& pipe_list) {
    size_t pos = 0;
    while (pos < pipe_list.size()) {
        size_t sep = pipe_list.find('|', pos);
        if (sep == std::string::npos) sep = pipe_list.size();
        size_t a = pos, b = sep;
        while (a < b && std::isspace(static_cast<unsigned char>(pipe_list[a]))) ++a;
        while (b > a && std::isspace(static_cast<unsigned char>(pipe_list[b - 1]))) --b;
        if (b > a) {
            std::string kw = pipe_list.substr(a, b - a);
            if (primary.find(kw) != std::string::npos || contains_ci_str(primary, kw) || contains_ci_str(en, kw)) {
                return true;
            }
        }
        pos = (sep < pipe_list.size()) ? (sep + 1) : pipe_list.size();
    }
    return false;
}

struct ViceLang {
    std::string active_code = "zh-Hans";
    bool custom_loaded = false;
    bool wide_menu = false;

    // Startup toast & shortcut labels
    std::string toast_started;
    std::string toast_open_suffix;
    std::string combo_left;
    std::string combo_right;
    std::string combo_up;
    std::string combo_down;
    std::string combo_l1r1;
    std::string combo_off;

    // Subtitle channel prefix tags
    std::string tag_police;
    std::string tag_dispatch;
    std::string tag_air;
    std::string tag_military;
    std::string tag_pa;
    std::string tag_tower;
    std::string tag_radio;
    std::string tag_npc;

    // Tactical police alert titles & details
    std::string tac_roadblock_title;
    std::string tac_roadblock_detail;
    std::string tac_officer_down_title;
    std::string tac_officer_down_detail;
    std::string tac_target_lost_title;
    std::string tac_target_lost_detail;
    std::string tac_regained_title;
    std::string tac_regained_detail;
    std::string tac_military_title;
    std::string tac_military_detail;
    std::string tac_backup_title;
    std::string tac_backup_detail;
    std::string tac_air_title;
    std::string tac_air_detail;

    // Pipe-delimited tactical trigger keywords (extensible via lang.ini!)
    std::string kw_stand_down;
    std::string kw_roadblock;
    std::string kw_officer_down;
    std::string kw_target_lost;
    std::string kw_regained;
    std::string kw_military;
    std::string kw_backup;
    std::string kw_air;
    std::string kw_high_alert;

    // 4K Native Gamepad Menu chrome
    std::string menu_title_sub;
    std::string menu_footer;
    std::string menu_sub_footer;
    std::string menu_more_fmt; // must contain one %d
    std::string menu_reset_toast;
    std::string tab_names[4];

    // Interactive submenu guidance toasts (v0.13.0)
    std::string toast_need_single_lang;
    std::string toast_need_standalone;
    std::string toast_switched_standalone;
    std::string toast_bottom_overlap;
    std::string toast_bg_unsupported_002;

    // Common value strings
    std::string val_on;
    std::string val_off;
    std::string val_tactical;
    std::string val_basic;
    std::string val_3row;
    std::string val_2row;
    std::string val_banner_cutin;
    std::string val_station_keep;
    std::string val_story_keep;
    std::string val_story_hide;
    std::string val_npc_bar;
    std::string val_npc_hybrid;
    std::string val_lines_1;
    std::string val_lines_2;
    std::string val_unit_m;

    // v0.13.0 Dialogue bar value strings
    std::string val_renderer_native;
    std::string val_renderer_custom;
    std::string val_renderer_auto;
    std::string val_lang_translated;
    std::string val_lang_original;
    std::string val_lang_bilingual;
    std::string val_pos_bottom;
    std::string val_pos_top;
    std::string val_pos_custom;
    std::string val_story_yield;
    std::string val_story_indep;
    std::string val_inactive_tag;
    std::string val_overlap_tag;
    std::string val_unsupported_002;

    // Menu preview strings
    std::string prev_police_line;
    std::string prev_bil_line;
    std::string prev_bil_line2;
    std::string prev_lyric_station;
    std::string prev_lyric_prev;
    std::string prev_lyric_cur;
    std::string prev_lyric_nxt;

    // Menu items: Tab 0 (11 slots for t0_0..t0_10 backward compat), Dialogue Submenu (10), Tab 1 (10), Tab 2 (5), Tab 3 (7)
    std::string m_t0_label[11], m_t0_desc[11];
    std::string m_sub_label[10], m_sub_desc[10];
    std::string m_t1_label[10], m_t1_desc[10];
    std::string m_t2_label[5], m_t2_desc[5];
    std::string m_t3_label[7], m_t3_desc[7];

    const char* combo_label(int mode) const {
        switch (mode) {
            case 0: return combo_left.c_str();
            case 1: return combo_right.c_str();
            case 2: return combo_up.c_str();
            case 3: return combo_down.c_str();
            case 4: return combo_l1r1.c_str();
            default: return combo_off.c_str();
        }
    }

    static LangPreset resolve_preset(const std::string& ui_lang, const std::string& vhi_tag) {
        if (ui_lang == "zh-Hans") return LangPreset::ZhHans;
        if (ui_lang == "zh-Hant") return LangPreset::ZhHant;
        if (ui_lang == "en") return LangPreset::En;
        // Auto mode: match .vhi tag; any non-Chinese tag (e.g. :ko, :ja, :ru, :en) safely defaults to English (ASCII)
        if (vhi_tag.empty() || vhi_tag == "Veyra-2026.12.7") return LangPreset::ZhHans;
        if (vhi_tag.find(":zh-Hans") != std::string::npos) return LangPreset::ZhHans;
        if (vhi_tag.find(":zh-Hant") != std::string::npos) return LangPreset::ZhHant;
        return LangPreset::En;
    }

    void init_shared_keywords() {
        kw_stand_down =
            "全体撤离|全體撤離|取消追捕|解除警戒|停止搜寻|停止搜尋|"
            "stand down|all clear|call off the pursuit";
        kw_roadblock =
            "路障|刺带|刺帶|钉刺|釘刺|拦截线|攔截線|封锁道路|封鎖道路|"
            "roadblock|spike strip|barricade";
        kw_officer_down =
            "警员倒地|警員倒地|同事倒地|警官倒地|警员中弹|警員中彈|警员倒下|警員倒下|"
            "officer down|unit down";
        kw_target_lost =
            "失去目视|失去目視|丢失目标|丟失目標|失去目标|失去目標|看不见嫌疑人|看不見嫌疑人|"
            "目标消失|目標消失|搜寻周边|搜尋周邊|搜索区域|搜索區域|"
            "lost visual|lost eyes|lost sight|lost the suspect";
        kw_regained =
            "重新目击|重新目擊|重新发现|重新發現|已发现嫌疑人|已發現嫌疑人|已锁定目标|已鎖定目標|"
            "regained visual|visual id|eyes back on";
        kw_military =
            "军方|軍方|国民警卫队|國民警衛隊|national guard|military";
        kw_backup =
            "特警|增援|紧急支援|緊急支援|请求支援|請求支援|重火力|"
            "SWAT|NOOSE|backup|reinforcement|tactical unit";
        kw_air =
            "直升机已到达|直升機已到達|直升机正在|直升機正在|空中单位已到达|空中單位已到達|空中监控|空中監控|"
            "chopper overhead|air unit on scene";
        kw_high_alert =
            "路障|钉刺|釘刺|撞击|撞擊|开枪|開槍|开火|開火|警员倒下|警員倒下|警员倒地|警員倒地|"
            "警员受伤|警員受傷|重武器|霰弹枪|霰彈槍|步枪|步槍|爆炸|SWAT|特警|人质|人質|"
            "shots fired|officer down|roadblock|spike strip|explosion|hostage";
    }

    static ViceLang make_preset(LangPreset preset) {
        ViceLang L{};
        L.init_shared_keywords();
        if (preset == LangPreset::ZhHans) {
            L.active_code = "zh-Hans";
            L.wide_menu = false;
            L.toast_started = "ViceHUD Native v0.13.0 已启动";
            L.toast_open_suffix = "打开设置";
            L.combo_left = "触摸板向左滑";
            L.combo_right = "触摸板向右滑";
            L.combo_up = "触摸板向上滑";
            L.combo_down = "触摸板向下滑";
            L.combo_l1r1 = "L1+R1+下";
            L.combo_off = "关闭";

            L.tag_police = "警频";
            L.tag_dispatch = "调度";
            L.tag_air = "空中单位";
            L.tag_military = "军方";
            L.tag_pa = "扩音";
            L.tag_tower = "塔台";
            L.tag_radio = "电台";
            L.tag_npc = "路人";

            L.tac_roadblock_title = "战术态势";
            L.tac_roadblock_detail = "前方已部署路障";
            L.tac_officer_down_title = "高危警情";
            L.tac_officer_down_detail = "警员倒地 · 火力升级";
            L.tac_target_lost_title = "目标丢失";
            L.tac_target_lost_detail = "警方正在搜寻周边";
            L.tac_regained_title = "追捕态势";
            L.tac_regained_detail = "警方已重新锁定目标";
            L.tac_military_title = "最高警戒";
            L.tac_military_detail = "军方单位已介入";
            L.tac_backup_title = "紧急支援";
            L.tac_backup_detail = "增援单位正在赶往现场";
            L.tac_air_title = "空中单位";
            L.tac_air_detail = "警用直升机正在空中监控";

            L.menu_title_sub = "离线设置";
            L.menu_footer = "[L1/R1] 切页  ·  ↑↓ 选择  ·  ←→ 调节  ·  [三角] 还原  ·  [圆圈] 保存退出";
            L.menu_sub_footer = "↑↓ 选择  ·  ←→ 调节  ·  [方块] 切独立栏  ·  [三角] 还原  ·  [圆圈] 返回";
            L.menu_more_fmt = "(↓ 还有%d项)";
            L.menu_reset_toast = "已还原全部参数为默认值 (按圆圈保存退出)";
            L.tab_names[0] = "通用";
            L.tab_names[1] = "滚动歌词";
            L.tab_names[2] = "警务面板";
            L.tab_names[3] = "NPC与灵敏度";

            L.toast_need_single_lang = "双语模式需使用独立栏，请先将对话语言切为单语";
            L.toast_need_standalone = "当前为原生底栏，按 [方块] 切换独立栏后立即生效";
            L.toast_switched_standalone = "已切换为 ViceHUD 独立字幕栏";
            L.toast_bottom_overlap = "提示：独立显示位于底部可能与剧情字幕重叠，建议改用顶部";
            L.toast_bg_unsupported_002 = "01.002.001 代码洞空间受限(4,832 B)，黑色背景仅 01.003.001 可用";

            L.val_on = "开启";
            L.val_off = "关闭";
            L.val_tactical = "战术模式";
            L.val_basic = "基础模式";
            L.val_3row = "三排 (含上一句)";
            L.val_2row = "双排 (当前+下一句)";
            L.val_banner_cutin = "切歌显示";
            L.val_station_keep = "常驻显示";
            L.val_story_keep = "保持显示";
            L.val_story_hide = "自动避让";
            L.val_npc_bar = "原底栏 (默认)";
            L.val_npc_hybrid = "智能混合 (头顶·实验性)";
            L.val_lines_1 = "1 行 (推荐)";
            L.val_lines_2 = "2 行";
            L.val_unit_m = "米";

            L.val_renderer_native = "游戏原生底栏";
            L.val_renderer_custom = "ViceHUD 独立栏";
            L.val_renderer_auto = "独立栏 (双语自动)";
            L.val_lang_translated = "仅译文 (默认)";
            L.val_lang_original = "仅原文";
            L.val_lang_bilingual = "双语";
            L.val_pos_bottom = "底部 (默认)";
            L.val_pos_top = "顶部 (指南针下)";
            L.val_pos_custom = "自定义 Y";
            L.val_story_yield = "剧情优先 (默认)";
            L.val_story_indep = "独立显示";
            L.val_inactive_tag = " [需独立栏]";
            L.val_overlap_tag = " [底栏防重叠]";
            L.val_unsupported_002 = "不支持 (002)";

            L.prev_police_line = "2-L-4 收到，空中单位已就位，前往华盛顿海滩拦截。";
            L.prev_bil_line = "这辆车酷毙了，回头率绝对拉满！";
            L.prev_bil_line2 = "刚才那辆车开得也太快了，差点撞到我。";
            L.prev_lyric_station = "闪电 FM";
            L.prev_lyric_prev = "我一直在试图联系你";
            L.prev_lyric_cur = "我说哦，我被炫目的灯光照晕了眼";
            L.prev_lyric_nxt = "不，直到感受到你的触碰前我无法入眠";

            L.m_t0_label[0] = "插件总开关";        L.m_t0_desc[0] = "关闭后隐藏所有附加 HUD 面板";
            L.m_t0_label[1] = "对话字幕设置";      L.m_t0_desc[1] = "进入子菜单配置电台/路人独立栏、顶/底位置、剧情独立显示、双语与外观";
            L.m_t0_label[2] = "独立栏字号";        L.m_t0_desc[2] = "ViceHUD 独立字幕栏字号缩放 (0.70x-1.60x)";
            L.m_t0_label[3] = "自定义位置 Y";      L.m_t0_desc[3] = "4K 纵坐标 (120-2145；<1080 顶锚向下，其余底锚向上)";
            L.m_t0_label[4] = "减少动态效果";      L.m_t0_desc[4] = "缩短位移改为轻量渐隐，适合开启 MEMC 的显示器";
            L.m_t0_label[5] = "菜单呼出方式";      L.m_t0_desc[5] = "支持触摸板四向滑动或 L1+R1+下 呼出离线设置面板";
            L.m_t0_label[6] = "独立栏黑色背景";    L.m_t0_desc[6] = "为 4K 独立字幕栏绘制贴合文字的黑色底框 (01.003.001 可用)";
            L.m_t0_label[7] = "背景不透明度";      L.m_t0_desc[7] = "独立字幕栏黑色背景的不透明度 (0%-85%，默认 55%)";
            L.m_t0_label[8] = "入场动画";          L.m_t0_desc[8] = "独立栏出现时的 10px 轻滑 + 淡入；关闭后瞬间显示";
            L.m_t0_label[9] = "对话字幕设置";      L.m_t0_desc[9] = "显示方式、语言、位置、剧情策略与独立栏外观";
            L.m_t0_label[10] = "两行间距";         L.m_t0_desc[10] = "独立字幕栏两行之间的基准间距 (0-25，随字号同比缩放)";

            L.m_sub_label[0] = "显示方式";         L.m_sub_desc[0] = "游戏原生底栏(默认) 或 ViceHUD 4K 独立字幕栏(单语也可移至顶部)";
            L.m_sub_label[1] = "对话语言";         L.m_sub_desc[1] = "仅译文 / 仅原文(缺失回退译文) / 双语(自动启用独立栏)";
            L.m_sub_label[2] = "独立栏位置";       L.m_sub_desc[2] = "底部(Y=2100 向上) / 顶部(指南针下 Y=150 向下) / 自定义 Y";
            L.m_sub_label[3] = "剧情时行为";       L.m_sub_desc[3] = "剧情优先(避让主线+2s冷却) 或 独立显示(主线期间仍读完电台/路人)";
            L.m_sub_label[4] = L.m_t0_label[2];    L.m_sub_desc[4] = L.m_t0_desc[2];
            L.m_sub_label[5] = L.m_t0_label[3];    L.m_sub_desc[5] = L.m_t0_desc[3];
            L.m_sub_label[6] = L.m_t0_label[10];   L.m_sub_desc[6] = L.m_t0_desc[10];
            L.m_sub_label[7] = L.m_t0_label[6];    L.m_sub_desc[7] = L.m_t0_desc[6];
            L.m_sub_label[8] = L.m_t0_label[7];    L.m_sub_desc[8] = L.m_t0_desc[7];
            L.m_sub_label[9] = L.m_t0_label[8];    L.m_sub_desc[9] = L.m_t0_desc[8];

            L.m_t1_label[0] = "启用右侧歌词";      L.m_t1_desc[0] = "支持车载电台、耳机电台与副驾驶听歌";
            L.m_t1_label[1] = "歌词双语显示";      L.m_t1_desc[1] = "关闭后仅显示译文歌词";
            L.m_t1_label[2] = "连续滚动动画";      L.m_t1_desc[2] = "开启为平滑缓动滚动，关闭为柔和切句";
            L.m_t1_label[3] = "歌词排数模式";      L.m_t1_desc[3] = "三排显示上/当前/下一句；双排仅显示当前与下一句";
            L.m_t1_label[4] = "切歌信息横幅";      L.m_t1_desc[4] = "关闭 / 切歌短暂显示 / 播放期间常驻显示歌名与电台";
            L.m_t1_label[5] = "剧情对白时歌词";    L.m_t1_desc[5] = "保持显示可避免接电话/车内聊天时歌词闪烁；自动避让带 2.5s 防抖";
            L.m_t1_label[6] = "歌词与横幅字号";    L.m_t1_desc[6] = "右侧歌词与歌曲横幅同比联动缩放";
            L.m_t1_label[7] = "滚动动画时长";      L.m_t1_desc[7] = "切句平滑缓动耗时 (毫秒)";
            L.m_t1_label[8] = "歌词区域 X 坐标";   L.m_t1_desc[8] = "4K 舞台横向坐标，右侧预览同步移动";
            L.m_t1_label[9] = "歌词区域 Y 坐标";   L.m_t1_desc[9] = "4K 舞台纵向坐标，右侧预览同步移动";

            L.m_t2_label[0] = "警务面板模式";      L.m_t2_desc[0] = "战术模式含滑入与态势提醒；基础模式为极简贴条";
            L.m_t2_label[1] = "警务卡字号与宽度";  L.m_t2_desc[1] = "字号、卡片宽度与行距同比联动防出框";
            L.m_t2_label[2] = "烟熏黑底透明度";    L.m_t2_desc[2] = "左侧警务卡背景底框透明度";
            L.m_t2_label[3] = "警务卡 X 坐标";     L.m_t2_desc[3] = "4K 舞台横向坐标，左侧预览同步移动";
            L.m_t2_label[4] = "警务卡 Y 坐标";     L.m_t2_desc[4] = "4K 舞台纵向坐标，左侧预览同步移动";

            L.m_t3_label[0] = "路人字幕位置";      L.m_t3_desc[0] = "实验性功能：主角近处可见路人头顶显示(最多2人)，其余回落对话栏";
            L.m_t3_label[1] = "路人最大行数";      L.m_t3_desc[1] = "关闭可屏蔽路人字幕；选 2 行可在混合模式下同时显示 2 个头顶字幕";
            L.m_t3_label[2] = "头顶触发距离";      L.m_t3_desc[2] = "实验性：主角到路人进入头顶显示的距离上限 (5-15m，退出 D+1m)";
            L.m_t3_label[3] = "头顶字号缩放";      L.m_t3_desc[3] = "混合模式下路人头顶字幕的字号比例 (80%-140%)";
            L.m_t3_label[4] = "路人拾取门槛";      L.m_t3_desc[4] = "越低越能收录远处路人(0.015)；越高仅收近处清晰对话(默认 0.045)";
            L.m_t3_label[5] = "警务语音门槛";      L.m_t3_desc[5] = "越低越灵敏，越高越过滤远处警声 (默认 0.016)";
            L.m_t3_label[6] = "语音保持迟滞";      L.m_t3_desc[6] = "防止短暂音量波动导致字幕闪烁 (默认 650 ms)";
            return L;
        }

        if (preset == LangPreset::ZhHant) {
            L.active_code = "zh-Hant";
            L.wide_menu = false;
            L.toast_started = "ViceHUD Native v0.13.0 已啟動";
            L.toast_open_suffix = "開啟設定";
            L.combo_left = "觸控板向左滑";
            L.combo_right = "觸控板向右滑";
            L.combo_up = "觸控板向上滑";
            L.combo_down = "觸控板向下滑";
            L.combo_l1r1 = "L1+R1+下";
            L.combo_off = "關閉";

            L.tag_police = "警頻";
            L.tag_dispatch = "調度";
            L.tag_air = "空中單位";
            L.tag_military = "軍方";
            L.tag_pa = "擴音";
            L.tag_tower = "塔台";
            L.tag_radio = "電台";
            L.tag_npc = "路人";

            L.tac_roadblock_title = "戰術態勢";
            L.tac_roadblock_detail = "前方已部署路障";
            L.tac_officer_down_title = "高危警情";
            L.tac_officer_down_detail = "警員倒地 · 火力升級";
            L.tac_target_lost_title = "目標丟失";
            L.tac_target_lost_detail = "警方正在搜尋周邊";
            L.tac_regained_title = "追捕態勢";
            L.tac_regained_detail = "警方已重新鎖定目標";
            L.tac_military_title = "最高警戒";
            L.tac_military_detail = "軍方單位已介入";
            L.tac_backup_title = "緊急支援";
            L.tac_backup_detail = "增援單位正在趕往現場";
            L.tac_air_title = "空中單位";
            L.tac_air_detail = "警用直升機正在空中監控";

            L.menu_title_sub = "離線設定";
            L.menu_footer = "[L1/R1] 切頁  ·  ↑↓ 選擇  ·  ←→ 調整  ·  [三角] 還原  ·  [圓圈] 儲存退出";
            L.menu_sub_footer = "↑↓ 選擇  ·  ←→ 調整  ·  [方塊] 切獨立欄  ·  [三角] 還原  ·  [圓圈] 返回";
            L.menu_more_fmt = "(↓ 還有%d項)";
            L.menu_reset_toast = "已還原全部參數為預設值 (按圓圈儲存退出)";
            L.tab_names[0] = "通用";
            L.tab_names[1] = "滾動歌詞";
            L.tab_names[2] = "警務面板";
            L.tab_names[3] = "NPC與靈敏度";

            L.toast_need_single_lang = "雙語模式需使用獨立欄，請先將對話語言切為單語";
            L.toast_need_standalone = "目前為原生底欄，按 [方塊] 切換獨立欄後立即生效";
            L.toast_switched_standalone = "已切換為 ViceHUD 獨立字幕欄";
            L.toast_bottom_overlap = "提示：獨立顯示位於底部可能與劇情字幕重疊，建議改用頂部";
            L.toast_bg_unsupported_002 = "01.002.001 程式碼洞空間受限(4,832 B)，黑色背景僅 01.003.001 可用";

            L.val_on = "開啟";
            L.val_off = "關閉";
            L.val_tactical = "戰術模式";
            L.val_basic = "基礎模式";
            L.val_3row = "三排 (含上一句)";
            L.val_2row = "雙排 (目前+下一句)";
            L.val_banner_cutin = "切歌顯示";
            L.val_station_keep = "常駐顯示";
            L.val_story_keep = "保持顯示";
            L.val_story_hide = "自動避讓";
            L.val_npc_bar = "原底欄 (預設)";
            L.val_npc_hybrid = "智慧混合 (頭頂·實驗性)";
            L.val_lines_1 = "1 行 (推薦)";
            L.val_lines_2 = "2 行";
            L.val_unit_m = "公尺";

            L.val_renderer_native = "遊戲原生底欄";
            L.val_renderer_custom = "ViceHUD 獨立欄";
            L.val_renderer_auto = "獨立欄 (雙語自動)";
            L.val_lang_translated = "僅譯文 (預設)";
            L.val_lang_original = "僅原文";
            L.val_lang_bilingual = "雙語";
            L.val_pos_bottom = "底部 (預設)";
            L.val_pos_top = "頂部 (指南針下)";
            L.val_pos_custom = "自訂 Y";
            L.val_story_yield = "劇情優先 (預設)";
            L.val_story_indep = "獨立顯示";
            L.val_inactive_tag = " [需獨立欄]";
            L.val_overlap_tag = " [底欄防重疊]";
            L.val_unsupported_002 = "不支援 (002)";

            L.prev_police_line = "2-L-4 收到，空中單位已就位，前往華盛頓海灘攔截。";
            L.prev_bil_line = "這輛車酷斃了，回頭率絕對拉滿！";
            L.prev_bil_line2 = "剛才那輛車開得也太快了，差點撞到我。";
            L.prev_lyric_station = "閃電 FM";
            L.prev_lyric_prev = "我一直在試圖聯繫你";
            L.prev_lyric_cur = "我說哦，我被炫目的燈光照暈了眼";
            L.prev_lyric_nxt = "不，直到感受到你的觸碰前我無法入眠";

            L.m_t0_label[0] = "外掛總開關";        L.m_t0_desc[0] = "關閉後隱藏所有附加 HUD 面板";
            L.m_t0_label[1] = "對話字幕設定";      L.m_t0_desc[1] = "進入子選單配置電台/路人獨立欄、頂/底位置、劇情獨立顯示、雙語與外觀";
            L.m_t0_label[2] = "獨立欄字號";        L.m_t0_desc[2] = "ViceHUD 獨立字幕欄字號縮放 (0.70x-1.60x)";
            L.m_t0_label[3] = "自訂位置 Y";        L.m_t0_desc[3] = "4K 縱座標 (120-2145；<1080 頂錨向下，其餘底錨向上)";
            L.m_t0_label[4] = "減少動態效果";      L.m_t0_desc[4] = "縮短位移改為輕量漸隱，適合開啟 MEMC 的顯示器";
            L.m_t0_label[5] = "選單呼出方式";      L.m_t0_desc[5] = "支援觸控板四向滑動或 L1+R1+下 開啟離線設定面板";
            L.m_t0_label[6] = "獨立欄黑色背景";    L.m_t0_desc[6] = "為 4K 獨立字幕欄繪製貼合文字的黑色底框 (01.003.001 可用)";
            L.m_t0_label[7] = "背景不透明度";      L.m_t0_desc[7] = "獨立字幕欄黑色背景的不透明度 (0%-85%，預設 55%)";
            L.m_t0_label[8] = "入場動畫";          L.m_t0_desc[8] = "獨立欄出現時的 10px 輕滑 + 淡入；關閉後瞬間顯示";
            L.m_t0_label[9] = "對話字幕設定";      L.m_t0_desc[9] = "顯示方式、語言、位置、劇情策略與獨立欄外觀";
            L.m_t0_label[10] = "兩行間距";         L.m_t0_desc[10] = "獨立字幕欄兩行之間的基準間距 (0-25，隨字號同比縮放)";

            L.m_sub_label[0] = "顯示方式";         L.m_sub_desc[0] = "遊戲原生底欄(預設) 或 ViceHUD 4K 獨立字幕欄(單語也可移至頂部)";
            L.m_sub_label[1] = "對話語言";         L.m_sub_desc[1] = "僅譯文 / 僅原文(缺失回退譯文) / 雙語(自動啟用獨立欄)";
            L.m_sub_label[2] = "獨立欄位置";       L.m_sub_desc[2] = "底部(Y=2100 向上) / 頂部(指南針下 Y=150 向下) / 自訂 Y";
            L.m_sub_label[3] = "劇情時行為";       L.m_sub_desc[3] = "劇情優先(避讓主線+2s冷卻) 或 獨立顯示(主線期間仍讀完電台/路人)";
            L.m_sub_label[4] = L.m_t0_label[2];    L.m_sub_desc[4] = L.m_t0_desc[2];
            L.m_sub_label[5] = L.m_t0_label[3];    L.m_sub_desc[5] = L.m_t0_desc[3];
            L.m_sub_label[6] = L.m_t0_label[10];   L.m_sub_desc[6] = L.m_t0_desc[10];
            L.m_sub_label[7] = L.m_t0_label[6];    L.m_sub_desc[7] = L.m_t0_desc[6];
            L.m_sub_label[8] = L.m_t0_label[7];    L.m_sub_desc[8] = L.m_t0_desc[7];
            L.m_sub_label[9] = L.m_t0_label[8];    L.m_sub_desc[9] = L.m_t0_desc[8];

            L.m_t1_label[0] = "啟用右側歌詞";      L.m_t1_desc[0] = "支援車載電台、耳機電台與副駕駛聽歌";
            L.m_t1_label[1] = "歌詞雙語顯示";      L.m_t1_desc[1] = "關閉後僅顯示譯文歌詞";
            L.m_t1_label[2] = "連續滾動動畫";      L.m_t1_desc[2] = "開啟為平滑緩動滾動，關閉為柔和切句";
            L.m_t1_label[3] = "歌詞排數模式";      L.m_t1_desc[3] = "三排顯示上/目前/下一句；雙排僅顯示目前與下一句";
            L.m_t1_label[4] = "切歌資訊橫幅";      L.m_t1_desc[4] = "關閉 / 切歌短暫顯示 / 播放期間常駐顯示歌名與電台";
            L.m_t1_label[5] = "劇情對白時歌詞";    L.m_t1_desc[5] = "保持顯示可避免接電話/車內聊天時歌詞閃爍；自動避讓帶 2.5s 防抖";
            L.m_t1_label[6] = "歌詞與橫幅字號";    L.m_t1_desc[6] = "右側歌詞與歌曲橫幅同比聯動縮放";
            L.m_t1_label[7] = "滾動動畫時長";      L.m_t1_desc[7] = "切句平滑緩動耗時 (毫秒)";
            L.m_t1_label[8] = "歌詞區域 X 座標";   L.m_t1_desc[8] = "4K 舞台橫向座標，右側預覽同步移動";
            L.m_t1_label[9] = "歌詞區域 Y 座標";   L.m_t1_desc[9] = "4K 舞台縱向座標，右側預覽同步移動";

            L.m_t2_label[0] = "警務面板模式";      L.m_t2_desc[0] = "戰術模式含滑入與態勢提醒；基礎模式為極簡貼條";
            L.m_t2_label[1] = "警務卡字號與寬度";  L.m_t2_desc[1] = "字號、卡片寬度與行距同比聯動防出框";
            L.m_t2_label[2] = "煙燻黑底透明度";    L.m_t2_desc[2] = "左側警務卡背景底框透明度";
            L.m_t2_label[3] = "警務卡 X 座標";     L.m_t2_desc[3] = "4K 舞台橫向座標，左側預覽同步移動";
            L.m_t2_label[4] = "警務卡 Y 座標";     L.m_t2_desc[4] = "4K 舞台縱向座標，左側預覽同步移動";

            L.m_t3_label[0] = "路人字幕位置";      L.m_t3_desc[0] = "實驗性功能：主角近處可見路人頭頂顯示(最多2人)，其餘回落對話欄";
            L.m_t3_label[1] = "路人最大行數";      L.m_t3_desc[1] = "關閉可屏蔽路人字幕；選 2 行可在混合模式下同時顯示 2 個頭頂字幕";
            L.m_t3_label[2] = "頭頂觸發距離";      L.m_t3_desc[2] = "實驗性：主角到路人進入頭頂顯示的距離上限 (5-15m，退出 D+1m)";
            L.m_t3_label[3] = "頭頂字號縮放";      L.m_t3_desc[3] = "混合模式下路人頭頂字幕的字號比例 (80%-140%)";
            L.m_t3_label[4] = "路人拾取門檻";      L.m_t3_desc[4] = "越低越能收錄遠處路人(0.015)；越高僅收近處清晰對話(預設 0.045)";
            L.m_t3_label[5] = "警務語音門檻";      L.m_t3_desc[5] = "越低越靈敏，越高越過濾遠處警聲 (預設 0.016)";
            L.m_t3_label[6] = "語音保持遲滯";      L.m_t3_desc[6] = "防止短暫音量波動導致字幕閃爍 (預設 650 ms)";
            return L;
        }

        // Default English (100% ASCII-safe in every GTA VI game language!)
        L.active_code = "en";
        L.wide_menu = true;
        L.toast_started = "ViceHUD Native v0.13.0 Active";
        L.toast_open_suffix = "to open settings";
        L.combo_left = "Touchpad Left Swipe";
        L.combo_right = "Touchpad Right Swipe";
        L.combo_up = "Touchpad Up Swipe";
        L.combo_down = "Touchpad Down Swipe";
        L.combo_l1r1 = "L1+R1+Down";
        L.combo_off = "Off";

        L.tag_police = "Police";
        L.tag_dispatch = "Dispatch";
        L.tag_air = "Air Unit";
        L.tag_military = "Military";
        L.tag_pa = "PA";
        L.tag_tower = "Tower";
        L.tag_radio = "Radio";
        L.tag_npc = "NPC";

        L.tac_roadblock_title = "TACTICAL";
        L.tac_roadblock_detail = "Roadblock deployed ahead";
        L.tac_officer_down_title = "HIGH ALERT";
        L.tac_officer_down_detail = "Officer down - lethal force";
        L.tac_target_lost_title = "TARGET LOST";
        L.tac_target_lost_detail = "Units searching perimeter";
        L.tac_regained_title = "PURSUIT";
        L.tac_regained_detail = "Visual regained on suspect";
        L.tac_military_title = "MAX ALERT";
        L.tac_military_detail = "Military units engaged";
        L.tac_backup_title = "BACKUP";
        L.tac_backup_detail = "Reinforcements en route";
        L.tac_air_title = "AIR UNIT";
        L.tac_air_detail = "Police chopper overhead";

        L.menu_title_sub = "Offline Settings";
        L.menu_footer = "[L1/R1] Tab  |  D-Pad Nav/Adjust  |  [Triangle] Reset  |  [Circle] Save";
        L.menu_sub_footer = "D-Pad Nav/Adjust  |  [Square] Standalone  |  [Triangle] Reset  |  [Circle] Back";
        L.menu_more_fmt = "(+%d more)";
        L.menu_reset_toast = "Defaults restored (press Circle to save & exit)";
        L.tab_names[0] = "General";
        L.tab_names[1] = "Lyrics";
        L.tab_names[2] = "Police HUD";
        L.tab_names[3] = "NPC & Gain";

        L.toast_need_single_lang = "Bilingual needs Standalone Bar - choose single language first";
        L.toast_need_standalone = "Native bar active - press [Square] to switch to Standalone Bar";
        L.toast_switched_standalone = "Switched to ViceHUD Standalone Subtitle Bar";
        L.toast_bottom_overlap = "Note: Independent bar at bottom may overlap story subtitles - Top recommended";
        L.toast_bg_unsupported_002 = "Standalone backdrop unavailable on 01.002.001 (4,832 B cave limit; 01.003.001+)";

        L.val_on = "On";
        L.val_off = "Off";
        L.val_tactical = "Tactical";
        L.val_basic = "Basic";
        L.val_3row = "3 Rows (Prev+Cur+Next)";
        L.val_2row = "2 Rows (Cur+Next)";
        L.val_banner_cutin = "On Song Change";
        L.val_station_keep = "Always On";
        L.val_story_keep = "Keep Visible";
        L.val_story_hide = "Auto-Hide";
        L.val_npc_bar = "Dialogue Bar (Default)";
        L.val_npc_hybrid = "Hybrid (Overhead Exp.)";
        L.val_lines_1 = "1 Line (Rec.)";
        L.val_lines_2 = "2 Lines";
        L.val_unit_m = "m";

        L.val_renderer_native = "Native Bar";
        L.val_renderer_custom = "Standalone Bar";
        L.val_renderer_auto = "Standalone (Auto)";
        L.val_lang_translated = "Translation Only";
        L.val_lang_original = "Original Only";
        L.val_lang_bilingual = "Bilingual";
        L.val_pos_bottom = "Bottom (Default)";
        L.val_pos_top = "Top (Below Compass)";
        L.val_pos_custom = "Custom Y";
        L.val_story_yield = "Story Priority";
        L.val_story_indep = "Independent";
        L.val_inactive_tag = " [Standalone Only]";
        L.val_overlap_tag = " [Overlap Risk]";
        L.val_unsupported_002 = "N/A (002)";

        L.prev_police_line = "2-L-4 copy, Air Unit on station heading to Washington Beach.";
        L.prev_bil_line = "That ride is clean, turning heads all down the strip!";
        L.prev_bil_line2 = "That car was flying, almost ran right into me.";
        L.prev_lyric_station = "Flash FM";
        L.prev_lyric_prev = "I've been tryna call";
        L.prev_lyric_cur = "I said, ooh, I'm blinded by the lights";
        L.prev_lyric_nxt = "No, I can't sleep until I feel your touch";

        L.m_t0_label[0] = "Master Enable";        L.m_t0_desc[0] = "Hide all supplementary HUD overlays when Off";
        L.m_t0_label[1] = "Dialogue Subtitles";   L.m_t0_desc[1] = "Configure standalone Radio/NPC bar, top/bottom position, story policy, language & style";
        L.m_t0_label[2] = "Bar Font Scale";       L.m_t0_desc[2] = "Font scale for standalone 4K dialogue bar (0.70x-1.60x)";
        L.m_t0_label[3] = "Custom Pos Y";         L.m_t0_desc[3] = "4K stage Y (120-2145; <1080 top-anchored downward, else upward)";
        L.m_t0_label[4] = "Reduced Motion";       L.m_t0_desc[4] = "Gentle fade-only transitions (friendly for TV MEMC)";
        L.m_t0_label[5] = "Menu Trigger";         L.m_t0_desc[5] = "Touchpad 4-way swipe or L1+R1+Down to open offline menu";
        L.m_t0_label[6] = "Bar Backdrop";         L.m_t0_desc[6] = "Draw a dark backdrop hugging standalone dialogue lines (01.003.001+)";
        L.m_t0_label[7] = "Backdrop Opacity";     L.m_t0_desc[7] = "Standalone dialogue bar backdrop opacity (0%-85%, default 55%)";
        L.m_t0_label[8] = "Entrance Animation";   L.m_t0_desc[8] = "10 px slide + fade on reveal; off = appear instantly like native bar";
        L.m_t0_label[9] = "Dialogue Subtitles";   L.m_t0_desc[9] = "Display mode, language, position, story policy & standalone bar look";
        L.m_t0_label[10] = "Line Gap";            L.m_t0_desc[10] = "Gap between two stacked dialogue lines (0-25, scaled once by font scale)";

        L.m_sub_label[0] = "Display Mode";        L.m_sub_desc[0] = "Native bottom bar (default) or ViceHUD 4K standalone bar (top/bottom/custom)";
        L.m_sub_label[1] = "Dialogue Language";   L.m_sub_desc[1] = "Translation only / Original only (fallback to trans.) / Bilingual (auto standalone)";
        L.m_sub_label[2] = "Bar Position";        L.m_sub_desc[2] = "Bottom (Y=2100 upward) / Top (Y=150 below compass) / Custom Y";
        L.m_sub_label[3] = "During Story";        L.m_sub_desc[3] = "Story Priority (yield + 2s cooldown) or Independent (keep Radio/NPC visible)";
        L.m_sub_label[4] = L.m_t0_label[2];       L.m_sub_desc[4] = L.m_t0_desc[2];
        L.m_sub_label[5] = L.m_t0_label[3];       L.m_sub_desc[5] = L.m_t0_desc[3];
        L.m_sub_label[6] = L.m_t0_label[10];      L.m_sub_desc[6] = L.m_t0_desc[10];
        L.m_sub_label[7] = L.m_t0_label[6];       L.m_sub_desc[7] = L.m_t0_desc[6];
        L.m_sub_label[8] = L.m_t0_label[7];       L.m_sub_desc[8] = L.m_t0_desc[7];
        L.m_sub_label[9] = L.m_t0_label[8];       L.m_sub_desc[9] = L.m_t0_desc[8];

        L.m_t1_label[0] = "Right Lyrics";         L.m_t1_desc[0] = "Works in driver seat, passenger seat & in-game headphones";
        L.m_t1_label[1] = "Bilingual Lyrics";     L.m_t1_desc[1] = "Show original English lyric line below translation";
        L.m_t1_label[2] = "Smooth Scrolling";     L.m_t1_desc[2] = "EaseOutCubic scrolling vs soft crossfade";
        L.m_t1_label[3] = "Lyric Row Layout";     L.m_t1_desc[3] = "3 rows (prev/cur/next) or 2 rows (cur/next)";
        L.m_t1_label[4] = "Song Info Banner";     L.m_t1_desc[4] = "Off / On Song Change / Always On while song plays";
        L.m_t1_label[5] = "Lyrics During Story";  L.m_t1_desc[5] = "Keep visible during calls/story or auto-hide (2.5s debounce)";
        L.m_t1_label[6] = "Lyrics Font Scale";    L.m_t1_desc[6] = "Proportional scale for lyrics & song banner";
        L.m_t1_label[7] = "Scroll Anim Time";     L.m_t1_desc[7] = "Line transition duration in milliseconds";
        L.m_t1_label[8] = "Lyrics Pos X";         L.m_t1_desc[8] = "4K stage X coordinate (live right preview)";
        L.m_t1_label[9] = "Lyrics Pos Y";         L.m_t1_desc[9] = "4K stage Y coordinate (live right preview)";

        L.m_t2_label[0] = "Police Panel Mode";    L.m_t2_desc[0] = "Tactical (animations + alerts) vs Basic smoke strips";
        L.m_t2_label[1] = "Police Font Scale";    L.m_t2_desc[1] = "Proportional scale for font, card width & spacing";
        L.m_t2_label[2] = "Card Bg Opacity";      L.m_t2_desc[2] = "Left police card background opacity";
        L.m_t2_label[3] = "Police Pos X";         L.m_t2_desc[3] = "4K stage X coordinate (live left preview)";
        L.m_t2_label[4] = "Police Pos Y";         L.m_t2_desc[4] = "4K stage Y coordinate (live left preview)";

        L.m_t3_label[0] = "NPC Placement";        L.m_t3_desc[0] = "Experimental: up to 2 nearby visible speakers overhead";
        L.m_t3_label[1] = "NPC Max Lines";        L.m_t3_desc[1] = "Off disables NPC lines; 2 allows 2 overhead speakers";
        L.m_t3_label[2] = "Overhead Distance";    L.m_t3_desc[2] = "Player-to-NPC max overhead distance (5-15m, exit D+1m)";
        L.m_t3_label[3] = "Overhead Scale";       L.m_t3_desc[3] = "Base font scale for overhead NPC bubbles (80%-140%)";
        L.m_t3_label[4] = "NPC Gain Threshold";   L.m_t3_desc[4] = "Lower (0.015) hears distant NPCs; higher = closer only (0.045)";
        L.m_t3_label[5] = "Police Gain Thresh.";  L.m_t3_desc[5] = "Minimum audio gain for police speech (default 0.016)";
        L.m_t3_label[6] = "Audio Hold Window";    L.m_t3_desc[6] = "Hysteresis hold to prevent flicker on dips (default 650 ms)";
        return L;
    }

    static std::string trim(const std::string& s) {
        size_t a = 0, b = s.size();
        while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
        return s.substr(a, b - a);
    }

    static std::string sanitize_code(const std::string& raw) {
        std::string out;
        out.reserve(std::min<size_t>(raw.size(), 24));
        for (char c : raw) {
            unsigned char uc = static_cast<unsigned char>(c);
            if ((uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') ||
                (uc >= '0' && uc <= '9') || c == '-' || c == '_' || c == '.') {
                out.push_back(c);
                if (out.size() >= 24) break;
            }
        }
        return out;
    }

    bool apply_kv(const std::string& k, const std::string& v) {
        if (k == "code") {
            std::string sc = sanitize_code(v);
            if (!sc.empty()) active_code = sc;
            return true;
        }
        if (k == "wide_menu") { wide_menu = (v == "1" || v == "true"); return true; }
        if (k == "toast_started") { toast_started = v; return true; }
        if (k == "toast_open_suffix") { toast_open_suffix = v; return true; }
        if (k == "combo_left") { combo_left = v; return true; }
        if (k == "combo_right") { combo_right = v; return true; }
        if (k == "combo_up") { combo_up = v; return true; }
        if (k == "combo_down") { combo_down = v; return true; }
        if (k == "combo_l1r1") { combo_l1r1 = v; return true; }
        if (k == "combo_off") { combo_off = v; return true; }

        if (k == "tag_police") { tag_police = v; return true; }
        if (k == "tag_dispatch") { tag_dispatch = v; return true; }
        if (k == "tag_air") { tag_air = v; return true; }
        if (k == "tag_military") { tag_military = v; return true; }
        if (k == "tag_pa") { tag_pa = v; return true; }
        if (k == "tag_tower") { tag_tower = v; return true; }
        if (k == "tag_radio") { tag_radio = v; return true; }
        if (k == "tag_npc") { tag_npc = v; return true; }

        if (k == "tac_roadblock_title") { tac_roadblock_title = v; return true; }
        if (k == "tac_roadblock_detail") { tac_roadblock_detail = v; return true; }
        if (k == "tac_officer_down_title") { tac_officer_down_title = v; return true; }
        if (k == "tac_officer_down_detail") { tac_officer_down_detail = v; return true; }
        if (k == "tac_target_lost_title") { tac_target_lost_title = v; return true; }
        if (k == "tac_target_lost_detail") { tac_target_lost_detail = v; return true; }
        if (k == "tac_regained_title") { tac_regained_title = v; return true; }
        if (k == "tac_regained_detail") { tac_regained_detail = v; return true; }
        if (k == "tac_military_title") { tac_military_title = v; return true; }
        if (k == "tac_military_detail") { tac_military_detail = v; return true; }
        if (k == "tac_backup_title") { tac_backup_title = v; return true; }
        if (k == "tac_backup_detail") { tac_backup_detail = v; return true; }
        if (k == "tac_air_title") { tac_air_title = v; return true; }
        if (k == "tac_air_detail") { tac_air_detail = v; return true; }

        // Keyword overrides append to built-ins when prefixed with '+', or replace if not
        auto set_kw = [&](std::string& dst) {
            if (!v.empty() && v[0] == '+') {
                if (!dst.empty()) dst += "|";
                dst += v.substr(1);
            } else if (!v.empty()) {
                dst = v;
            }
        };
        if (k == "kw_stand_down") { set_kw(kw_stand_down); return true; }
        if (k == "kw_roadblock") { set_kw(kw_roadblock); return true; }
        if (k == "kw_officer_down") { set_kw(kw_officer_down); return true; }
        if (k == "kw_target_lost") { set_kw(kw_target_lost); return true; }
        if (k == "kw_regained") { set_kw(kw_regained); return true; }
        if (k == "kw_military") { set_kw(kw_military); return true; }
        if (k == "kw_backup") { set_kw(kw_backup); return true; }
        if (k == "kw_air") { set_kw(kw_air); return true; }
        if (k == "kw_high_alert") { set_kw(kw_high_alert); return true; }

        if (k == "menu_title_sub") { menu_title_sub = v; return true; }
        if (k == "menu_footer") { menu_footer = v; return true; }
        if (k == "menu_sub_footer") { menu_sub_footer = v; return true; }
        if (k == "menu_more_fmt") { if (!v.empty()) menu_more_fmt = v; return true; }
        if (k == "menu_reset_toast") { menu_reset_toast = v; return true; }
        if (k == "toast_need_single_lang") { toast_need_single_lang = v; return true; }
        if (k == "toast_need_standalone") { toast_need_standalone = v; return true; }
        if (k == "toast_switched_standalone") { toast_switched_standalone = v; return true; }
        if (k == "toast_bottom_overlap") { toast_bottom_overlap = v; return true; }
        if (k == "toast_bg_unsupported_002") { toast_bg_unsupported_002 = v; return true; }
        if (k == "tab_0") { tab_names[0] = v; return true; }
        if (k == "tab_1") { tab_names[1] = v; return true; }
        if (k == "tab_2") { tab_names[2] = v; return true; }
        if (k == "tab_3") { tab_names[3] = v; return true; }

        if (k == "val_on") { val_on = v; return true; }
        if (k == "val_off") { val_off = v; return true; }
        if (k == "val_tactical") { val_tactical = v; return true; }
        if (k == "val_basic") { val_basic = v; return true; }
        if (k == "val_3row") { val_3row = v; return true; }
        if (k == "val_2row") { val_2row = v; return true; }
        if (k == "val_banner_cutin") { val_banner_cutin = v; return true; }
        if (k == "val_station_keep") { val_station_keep = v; return true; }
        if (k == "val_story_keep") { val_story_keep = v; return true; }
        if (k == "val_story_hide") { val_story_hide = v; return true; }
        if (k == "val_npc_bar") { val_npc_bar = v; return true; }
        if (k == "val_npc_hybrid") { val_npc_hybrid = v; return true; }
        if (k == "val_lines_1") { val_lines_1 = v; return true; }
        if (k == "val_lines_2") { val_lines_2 = v; return true; }
        if (k == "val_unit_m") { val_unit_m = v; return true; }

        if (k == "val_renderer_native") { val_renderer_native = v; return true; }
        if (k == "val_renderer_custom") { val_renderer_custom = v; return true; }
        if (k == "val_renderer_auto") { val_renderer_auto = v; return true; }
        if (k == "val_lang_translated") { val_lang_translated = v; return true; }
        if (k == "val_lang_original") { val_lang_original = v; return true; }
        if (k == "val_lang_bilingual") { val_lang_bilingual = v; return true; }
        if (k == "val_pos_bottom") { val_pos_bottom = v; return true; }
        if (k == "val_pos_top") { val_pos_top = v; return true; }
        if (k == "val_pos_custom") { val_pos_custom = v; return true; }
        if (k == "val_story_yield") { val_story_yield = v; return true; }
        if (k == "val_story_indep") { val_story_indep = v; return true; }
        if (k == "val_inactive_tag") { val_inactive_tag = v; return true; }
        if (k == "val_overlap_tag") { val_overlap_tag = v; return true; }
        if (k == "val_unsupported_002") { val_unsupported_002 = v; return true; }

        if (k == "prev_police_line") { prev_police_line = v; return true; }
        if (k == "prev_bil_line") { prev_bil_line = v; return true; }
        if (k == "prev_bil_line2") { prev_bil_line2 = v; return true; }
        if (k == "prev_lyric_station") { prev_lyric_station = v; return true; }
        if (k == "prev_lyric_prev") { prev_lyric_prev = v; return true; }
        if (k == "prev_lyric_cur") { prev_lyric_cur = v; return true; }
        if (k == "prev_lyric_nxt") { prev_lyric_nxt = v; return true; }

        auto parse_item = [&](const char* pfx, std::string* labels, std::string* descs, int max_n, int* out_idx = nullptr, bool* out_is_label = nullptr) -> bool {
            size_t plen = std::strlen(pfx);
            if (k.compare(0, plen, pfx) != 0) return false;
            size_t us = k.find('_', plen);
            if (us == std::string::npos || us == plen) return false;
            int idx = -1;
            const char* num_beg = k.data() + plen;
            const char* num_end = k.data() + us;
            auto fc = std::from_chars(num_beg, num_end, idx);
            if (fc.ec != std::errc() || fc.ptr != num_end || idx < 0 || idx >= max_n) return false;
            std::string suf = k.substr(us + 1);
            if (suf == "label") {
                labels[idx] = v;
                if (out_idx) *out_idx = idx;
                if (out_is_label) *out_is_label = true;
                return true;
            }
            if (suf == "desc") {
                descs[idx] = v;
                if (out_idx) *out_idx = idx;
                if (out_is_label) *out_is_label = false;
                return true;
            }
            return false;
        };

        int t0_idx = -1;
        bool t0_is_lbl = false;
        if (parse_item("t0_", m_t0_label, m_t0_desc, 11, &t0_idx, &t0_is_lbl)) {
            // Mirror legacy t0_* overrides into the corresponding Dialogue Submenu entries
            auto sync_to_sub = [&](int sub_i) {
                if (t0_is_lbl) m_sub_label[sub_i] = v;
                else m_sub_desc[sub_i] = v;
            };
            if (t0_idx == 2) sync_to_sub(4);
            else if (t0_idx == 3) sync_to_sub(5);
            else if (t0_idx == 10) sync_to_sub(6);
            else if (t0_idx == 6) sync_to_sub(7);
            else if (t0_idx == 7) sync_to_sub(8);
            else if (t0_idx == 8) sync_to_sub(9);
            else if (t0_idx == 9) {
                if (t0_is_lbl) m_t0_label[1] = v;
                else m_t0_desc[1] = v;
            }
            return true;
        }
        if (parse_item("sub_", m_sub_label, m_sub_desc, 10)) return true;
        if (parse_item("t1_", m_t1_label, m_t1_desc, 10)) return true;
        if (parse_item("t2_", m_t2_label, m_t2_desc, 5)) return true;
        if (parse_item("t3_", m_t3_label, m_t3_desc, 7)) return true;
        return false;
    }

    bool load_override_file(const char* path) {
        std::ifstream f(path);
        if (!f) return false;
        std::string line;
        int applied = 0;
        bool first = true;
        while (std::getline(f, line)) {
            if (first) {
                first = false;
                if (line.size() >= 3 &&
                    static_cast<unsigned char>(line[0]) == 0xEF &&
                    static_cast<unsigned char>(line[1]) == 0xBB &&
                    static_cast<unsigned char>(line[2]) == 0xBF) {
                    line.erase(0, 3);
                }
            }
            std::string t = trim(line);
            if (t.empty() || t[0] == '#' || t[0] == ';') continue;
            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;
            std::string key = trim(t.substr(0, eq));
            std::string val = trim(t.substr(eq + 1));
            if (apply_kv(key, val)) ++applied;
        }
        if (applied > 0) {
            custom_loaded = true;
            return true;
        }
        return false;
    }

    static ViceLang load_resolved(const std::string& ui_lang, const std::string& vhi_tag,
                                  const char* lang_ini_path = "/data/vicehud/lang.ini") {
        LangPreset preset = resolve_preset(ui_lang, vhi_tag);
        ViceLang L = make_preset(preset);
        // External /data/vicehud/lang.ini overlays auto mode (forcing ui_lang=zh-Hans/zh-Hant/en bypasses lang.ini as a safe fallback)
        if ((ui_lang.empty() || ui_lang == "auto") && lang_ini_path && lang_ini_path[0]) {
            L.load_override_file(lang_ini_path);
        }
        return L;
    }
};

} // namespace vicehud_lang
