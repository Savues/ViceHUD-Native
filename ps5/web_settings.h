#pragma once
// Built-in lightweight LAN HTTP Settings UI for ViceHUD Native v0.13.0 (port 10271)
// Zero external dependencies, single background pthread, 100% optional (offline play unaffected).
// Supports live zh-Hans / zh-Hant / English Web UI switching, unified Dialogue Subtitle Bar controls,
// 01.002.001/01.003.001 capability gating, and live ASLR/VHI/lang.ini status.

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "vice_config.h"
#include "web_proto.h"

namespace vicehud_web {

static constexpr uint16_t kWebPort = 10271u;

static constexpr const char kSettingsHtml[] = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8"/>
<meta name="viewport" content="width=device-width,initial-scale=1"/>
<title>ViceHUD Native v0.13.0</title>
<style>
:root{--bg:#090d16;--card:#111827;--line:#1f2937;--fg:#f3f4f6;--mut:#9ca3af;--cyan:#38bdf8;--pink:#f472b6;--red:#ef4444;--amber:#f59e0b;--ok:#34d399}
*{box-sizing:border-box}
body{margin:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"PingFang SC","Microsoft YaHei",sans-serif;background:radial-gradient(circle at top right,#172554 0%,var(--bg) 52%);color:var(--fg);min-height:100vh;padding:18px}
.wrap{max-width:820px;margin:0 auto}
header{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:10px;margin-bottom:10px;padding-bottom:12px;border-bottom:1px solid var(--line)}
.brand{font-size:22px;font-weight:800;letter-spacing:.4px;background:linear-gradient(90deg,var(--cyan),var(--pink));-webkit-background-clip:text;-webkit-text-fill-color:transparent}
.hdr-r{display:flex;align-items:center;gap:8px;flex-wrap:wrap}
.badge{font-size:12px;color:var(--cyan);background:#0c4a6e55;border:1px solid #38bdf855;padding:3px 10px;border-radius:999px}
.lang-sw{display:flex;gap:4px}
.lang-btn{background:var(--card);border:1px solid var(--line);color:var(--mut);padding:3px 9px;border-radius:8px;cursor:pointer;font-size:12px;font-weight:600}
.lang-btn.active{color:#fff;border-color:var(--cyan);background:#0c4a6e66}
.status-bar{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:14px;font-size:12px;color:var(--mut)}
.pill{background:#0f172a;border:1px solid #1e293b;padding:3px 9px;border-radius:8px;font-family:ui-monospace,monospace}
.pill-warn{background:#451a03;border-color:#f59e0b88;color:#fde68a}
.tabs{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:14px}
.tab{background:var(--card);border:1px solid var(--line);color:var(--mut);padding:8px 14px;border-radius:10px;cursor:pointer;font-size:14px;font-weight:600}
.tab.active{color:#fff;border-color:var(--cyan);background:#0c4a6e44}
.panel{display:none;background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px 18px;margin-bottom:14px}
.panel.active{display:block}
.sec-hd{font-size:12px;font-weight:700;letter-spacing:.6px;text-transform:uppercase;color:var(--cyan);margin:14px 0 6px;padding-top:10px;border-top:1px solid #1f2937}
.sec-hd:first-child{margin-top:0;padding-top:0;border-top:none}
.row{display:flex;align-items:center;justify-content:space-between;gap:14px;padding:11px 0;border-bottom:1px solid #1f293788}
.row:last-child{border-bottom:none}
.row.dim{opacity:.58}
.lbl{font-size:14px;font-weight:600}
.sub{font-size:12px;color:var(--mut);margin-top:2px}
.ctl{display:flex;align-items:center;gap:10px;min-width:205px;justify-content:flex-end}
input[type=range]{width:140px;accent-color:var(--cyan)}
input[type=checkbox]{width:20px;height:20px;accent-color:var(--cyan);cursor:pointer}
select{background:#0f172a;color:#fff;border:1px solid #334155;border-radius:8px;padding:6px 10px;font-size:13px;max-width:220px}
.val{font-family:ui-monospace,monospace;font-size:13px;color:var(--cyan);min-width:54px;text-align:right}
.hint-box{display:none;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap;margin:8px 0 4px;padding:10px 12px;border-radius:10px;font-size:12px;background:#1e293b;border:1px solid #38bdf866;color:#e0f2fe}
.hint-box.warn{background:#451a0366;border-color:#f59e0b88;color:#fde68a}
.hint-box.show{display:flex}
.btn-mini{border:none;border-radius:8px;padding:6px 11px;font-size:12px;font-weight:700;cursor:pointer;background:#0284c7;color:#fff}
.bar{display:flex;gap:10px;flex-wrap:wrap;justify-content:space-between;align-items:center;margin-top:8px}
button.btn{border:none;border-radius:10px;padding:10px 16px;font-size:14px;font-weight:700;cursor:pointer}
.btn-save{background:linear-gradient(90deg,#0284c7,#db2777);color:#fff}
.btn-reset{background:#1f2937;color:#e5e7eb;border:1px solid #374151}
.btn-stop{background:#7f1d1d;color:#fecaca;border:1px solid #ef444466}
#toast{font-size:13px;color:var(--ok);min-height:20px}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div>
      <div class="brand">ViceHUD Native</div>
      <div class="sub" data-i="subtitle">PS5 GTA VI 独立离线字幕与 HUD 增强 · 实时热重载</div>
    </div>
    <div class="hdr-r">
      <div class="lang-sw">
        <button class="lang-btn" id="lb-zh-Hans" onclick="setWebLang('zh-Hans')">简体</button>
        <button class="lang-btn" id="lb-zh-Hant" onclick="setWebLang('zh-Hant')">繁體</button>
        <button class="lang-btn" id="lb-en" onclick="setWebLang('en')">EN</button>
      </div>
      <span class="badge" id="ver">v0.13.0</span>
    </div>
  </header>

  <div class="status-bar" id="sbar"></div>

  <div class="tabs">
    <button class="tab active" onclick="showTab('gen',this)" data-i="tab_gen">通用与对话栏</button>
    <button class="tab" onclick="showTab('lyr',this)" data-i="tab_lyr">滚动歌词</button>
    <button class="tab" onclick="showTab('pol',this)" data-i="tab_pol">警务面板</button>
    <button class="tab" onclick="showTab('aud',this)" data-i="tab_aud">NPC 与灵敏度</button>
  </div>

  <div id="tab-gen" class="panel active">
    <div class="sec-hd" data-i="sec_core">基础设置</div>
    <div class="row"><div><div class="lbl" data-i="l_enabled">总开关</div><div class="sub" data-i="d_enabled">关闭后隐藏所有附加 HUD 面板</div></div><div class="ctl"><input type="checkbox" id="enabled"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_ui_lang">游戏内 HUD / 菜单语言</div><div class="sub" data-i="d_ui_lang">默认自动跟随字幕库及 /data/vicehud/lang.ini（非中文库自动回退英文防方块）；强制指定可跳过 lang.ini</div></div><div class="ctl"><select id="ui_lang"><option value="auto" data-i="o_lang_auto">自动 (推荐)</option><option value="zh-Hans">简体中文</option><option value="zh-Hant">繁體中文</option><option value="en">English (ASCII)</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_reduced_motion">减少动态效果（MEMC 友好）</div><div class="sub" data-i="d_reduced_motion">缩短位移改为轻量渐隐，适合开启运动补偿的显示器</div></div><div class="ctl"><input type="checkbox" id="reduced_motion"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_menu_combo">游戏内手柄设置菜单呼出方式</div><div class="sub" data-i="d_menu_combo">纯离线在游戏画面内滑动触摸板或按组合键呼出原生设置面板</div></div><div class="ctl"><select id="menu_combo"><option value="0" data-i="o_c0">触摸板向左滑 (默认)</option><option value="1" data-i="o_c1">触摸板向右滑</option><option value="2" data-i="o_c2">触摸板向上滑</option><option value="3" data-i="o_c3">触摸板向下滑</option><option value="4" data-i="o_c4">L1 + R1 + 十字键下</option><option value="5" data-i="o_c5">关闭快捷键</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_menu_size">游戏内菜单显示大小</div><div class="sub" data-i="d_menu_size">紧凑（桌面显示器）/ 标准（默认）/ 大字（客厅 4K 电视）</div></div><div class="ctl"><select id="menu_size"><option value="compact" data-i="o_ms_com">紧凑</option><option value="standard" data-i="o_ms_std">标准 (默认)</option><option value="large" data-i="o_ms_lrg">大字 (客厅电视)</option></select></div></div>

    <div class="sec-hd" data-i="sec_dlg">对话字幕栏（电台 DJ + 路人 NPC 共用）</div>
    <div class="hint-box" id="dlg_hint"><span id="dlg_hint_txt"></span><button class="btn-mini" id="btn_switch_custom" style="display:none" onclick="switchToStandalone()" data-i="b_switch_custom">切换为独立栏</button></div>
    <div class="row"><div><div class="lbl" data-i="l_dlg_renderer">显示方式</div><div class="sub" data-i="d_dlg_renderer">游戏原生底栏（默认，固定底部且避让主线）或 ViceHUD 4K 独立字幕栏（单语也可移至顶部）</div></div><div class="ctl"><select id="dialogue_renderer"><option value="native" data-i="o_ren_native">游戏原生底栏 (默认)</option><option value="custom" data-i="o_ren_custom">ViceHUD 独立字幕栏</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_dlg_lang">对话语言</div><div class="sub" data-i="d_dlg_lang">仅译文 / 仅原文（缺失时自动回退译文）/ 双语（自动启用独立栏并同步作用于警务与路人）</div></div><div class="ctl"><select id="dialogue_lang_mode"><option value="translated" data-i="o_dl_trans">仅译文 (默认)</option><option value="original" data-i="o_dl_orig">仅原文</option><option value="bilingual" data-i="o_dl_bil">双语 (译文+原文)</option></select></div></div>
    <div class="row" id="row_pos"><div><div class="lbl" data-i="l_dlg_pos">独立栏位置</div><div class="sub" data-i="d_dlg_pos">底部（Y=2100 向上堆叠）/ 顶部（指南针正下方 Y=150 向下堆叠）/ 自定义 Y</div></div><div class="ctl"><select id="dialogue_pos_preset"><option value="bottom" data-i="o_pos_bot">底部 (默认)</option><option value="top" data-i="o_pos_top">顶部 (指南针下)</option><option value="custom" data-i="o_pos_cus">自定义 Y</option></select></div></div>
    <div class="row" id="row_story"><div><div class="lbl" data-i="l_dlg_story">剧情时行为</div><div class="sub" data-i="d_dlg_story">剧情优先（主线对话+2秒冷却期间避让）或 独立显示（主线对话期间顶部/独立栏仍可读完电台与路人）</div></div><div class="ctl"><select id="dialogue_story_policy"><option value="yield" data-i="o_st_yield">剧情优先 (默认)</option><option value="independent" data-i="o_st_indep">独立显示</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_scale">独立栏字号缩放</div><div class="sub" data-i="d_bil_scale">ViceHUD 4K 独立字幕栏字号比例（0.70x-1.60x）</div></div><div class="ctl"><input type="range" id="bilingual_font_scale" min="0.70" max="1.60" step="0.05"/><span class="val" id="v_bilingual_font_scale"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_dlg_y">自定义位置 Y</div><div class="sub" data-i="d_dlg_y">4K 逻辑纵坐标（120-2145；小于 1080 顶锚向下堆叠，其余底锚向上堆叠）</div></div><div class="ctl"><input type="range" id="dialogue_bar_y" min="120" max="2145" step="5"/><span class="val" id="v_dialogue_bar_y"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_gap">独立栏两行间距</div><div class="sub" data-i="d_bil_gap">两行独立字幕之间的基准间距（0-25，随字号同比缩放一次）</div></div><div class="ctl"><input type="range" id="bilingual_line_gap" min="0" max="25" step="1"/><span class="val" id="v_bilingual_line_gap"></span></div></div>
    <div class="row" id="row_bg"><div><div class="lbl" data-i="l_bil_bg_on">独立栏黑色背景</div><div class="sub" id="d_bil_bg_on_el" data-i="d_bil_bg_on">在 4K 独立字幕栏文字后绘制黑色背景底框（仅 01.003.001+ 支持）</div></div><div class="ctl"><input type="checkbox" id="bilingual_bg"/></div></div>
    <div class="row" id="row_bg_a"><div><div class="lbl" data-i="l_bil_bg">背景不透明度</div><div class="sub" data-i="d_bil_bg">独立字幕栏黑色背景不透明度（0%-85%，默认 55%）</div></div><div class="ctl"><input type="range" id="bilingual_bg_alpha" min="0" max="0.85" step="0.05"/><span class="val" id="v_bilingual_bg_alpha"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_anim">独立栏入场动画</div><div class="sub" data-i="d_bil_anim">默认开启（10px 轻滑+淡入）；关闭后瞬间出现（同游戏原生字幕）</div></div><div class="ctl"><input type="checkbox" id="bilingual_anim"/></div></div>
  </div>

  <div id="tab-lyr" class="panel">
    <div class="row"><div><div class="lbl" data-i="l_lyrics_enabled">启用右侧歌词</div><div class="sub" data-i="d_lyrics_enabled">支持车载电台、耳机电台与副驾驶听歌</div></div><div class="ctl"><input type="checkbox" id="lyrics_enabled"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_bilingual">歌词双语显示</div><div class="sub" data-i="d_lyrics_bilingual">关闭后仅显示译文歌词</div></div><div class="ctl"><input type="checkbox" id="lyrics_bilingual"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_scroll">连续滚动动画</div><div class="sub" data-i="d_lyrics_scroll">开启为 280ms 缓动滚动，关闭为柔和切句</div></div><div class="ctl"><input type="checkbox" id="lyrics_scroll"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_show_prev">歌词排数模式</div><div class="sub" data-i="d_lyrics_show_prev">三排为“上一句+当前+下一句”；双排为清爽“当前+下一句”</div></div><div class="ctl"><select id="lyrics_show_prev"><option value="true" data-i="o_3row">三排（含上一句）</option><option value="false" data-i="o_2row">双排（当前+下一句）</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_banner">切歌信息横幅</div><div class="sub" data-i="d_lyrics_banner">关闭 / 切歌短暂显示 / 播放期间常驻显示歌名、歌手与电台</div></div><div class="ctl"><select id="lyrics_banner_mode"><option value="off" data-i="o_ban_off">关闭</option><option value="cutin" data-i="o_ban_cutin">切歌短暂显示 (默认)</option><option value="keep" data-i="o_ban_keep">常驻显示</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_story">剧情对白时歌词</div><div class="sub" data-i="d_lyrics_story">保持显示可避免接电话/车内剧情聊天时歌词闪烁；自动避让带 2.5s 防抖</div></div><div class="ctl"><select id="lyrics_hide_on_story"><option value="false" data-i="o_keep">保持显示（默认）</option><option value="true" data-i="o_hide">自动避让</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_scale">歌词与横幅字号缩放</div><div class="sub" data-i="d_lyrics_scale">歌词与歌曲横幅同比联动缩放</div></div><div class="ctl"><input type="range" id="lyrics_font_scale" min="0.80" max="2.50" step="0.05"/><span class="val" id="v_lyrics_font_scale"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_anim">滚动动画时长 (ms)</div></div><div class="ctl"><input type="range" id="lyrics_anim_ms" min="0" max="600" step="20"/><span class="val" id="v_lyrics_anim_ms"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_x">歌词区域 X 坐标</div></div><div class="ctl"><input type="range" id="lyrics_x" min="1400" max="2900" step="10"/><span class="val" id="v_lyrics_x"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_y">歌词区域 Y 坐标</div></div><div class="ctl"><input type="range" id="lyrics_y" min="200" max="1500" step="10"/><span class="val" id="v_lyrics_y"></span></div></div>
  </div>

  <div id="tab-pol" class="panel">
    <div class="row"><div><div class="lbl" data-i="l_pol_mode">警务面板模式</div><div class="sub" data-i="d_pol_mode">战术模式含滑入/呼吸态势条；基础模式为极简贴条</div></div><div class="ctl"><select id="police_tactical"><option value="true" data-i="o_tac">战术模式</option><option value="false" data-i="o_bas">基础模式</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_pol_scale">警务卡字号与宽度缩放</div><div class="sub" data-i="d_pol_scale">字号、卡片宽度、行距同比联动防出框</div></div><div class="ctl"><input type="range" id="police_font_scale" min="0.80" max="2.50" step="0.05"/><span class="val" id="v_police_font_scale"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_pol_alpha">烟熏黑底透明度</div></div><div class="ctl"><input type="range" id="police_bg_alpha" min="0.10" max="0.85" step="0.02"/><span class="val" id="v_police_bg_alpha"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_pol_x">警务卡 X 坐标</div></div><div class="ctl"><input type="range" id="police_x" min="20" max="1600" step="10"/><span class="val" id="v_police_x"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_pol_y">警务卡 Y 坐标</div></div><div class="ctl"><input type="range" id="police_y" min="120" max="1500" step="10"/><span class="val" id="v_police_y"></span></div></div>
  </div>

  <div id="tab-aud" class="panel">
    <div class="row"><div><div class="lbl" data-i="l_npc_place">路人字幕位置</div><div class="sub" data-i="d_npc_place">实验性功能：智能混合在主角近处可见路人头顶显示（最多 2 人），离屏/剧情时自动回落对话栏</div></div><div class="ctl"><select id="npc_placement"><option value="bar" data-i="o_bar">对话栏（默认）</option><option value="hybrid" data-i="o_hyb">智能混合（头顶+对话栏·实验性）</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_lines">路人 NPC 最大行数</div><div class="sub" data-i="d_npc_lines">选“关闭”可屏蔽路人字幕；选 2 行可在混合模式下同时显示 2 个头顶字幕</div></div><div class="ctl"><select id="npc_max_lines"><option value="0" data-i="o_l0">关闭（不显示路人）</option><option value="1" data-i="o_l1">1 行（推荐）</option><option value="2" data-i="o_l2">2 行</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_colors">多路人说话人配色</div><div class="sub" data-i="d_npc_colors">多名路人同时或交替说话时，使用不同颜色标签区分说话人</div></div><div class="ctl"><input type="checkbox" id="npc_speaker_colors"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_dist">头顶字幕触发距离 (米)</div><div class="sub" data-i="d_npc_dist">实验性：主角到路人进入头顶显示的距离上限（5-15m，退出为 D+1m）</div></div><div class="ctl"><input type="range" id="npc_head_distance_m" min="5" max="15" step="1"/><span class="val" id="v_npc_head_distance_m"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_scale">头顶字幕字号比例</div><div class="sub" data-i="d_npc_scale">混合模式下路人头顶字幕的字号比例（80%-140%）</div></div><div class="ctl"><input type="range" id="npc_head_scale_pct" min="80" max="140" step="5"/><span class="val" id="v_npc_head_scale_pct"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_gain">路人 NPC 拾取门槛</div><div class="sub" data-i="d_npc_gain">调低（如 0.015）可收录更远的环境路人；调高仅收近处清晰对话（默认 0.045）</div></div><div class="ctl"><input type="range" id="npc_min_gain" min="0.010" max="0.300" step="0.001"/><span class="val" id="v_npc_min_gain"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_pol_gain">警务语音拾取门槛</div><div class="sub" data-i="d_pol_gain">默认 0.016</div></div><div class="ctl"><input type="range" id="pol_min_gain" min="0.005" max="0.250" step="0.001"/><span class="val" id="v_pol_gain_v"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_hyst">语音保持迟滞 (ms)</div><div class="sub" data-i="d_hyst">防止声音短暂波动导致字幕闪烁</div></div><div class="ctl"><input type="range" id="hysteresis_ms" min="100" max="1500" step="50"/><span class="val" id="v_hysteresis_ms"></span></div></div>
  </div>

  <div class="bar">
    <div id="toast"></div>
    <div style="display:flex;gap:8px;flex-wrap:wrap">
      <button class="btn btn-reset" onclick="resetCfg()" data-i="b_reset">还原默认</button>
      <button class="btn btn-stop" onclick="stopPlugin()" data-i="b_stop">安全退出插件</button>
      <button class="btn btn-save" onclick="saveCfg()" data-i="b_save">保存并立即生效</button>
    </div>
  </div>
</div>
<script>
const I18N={
'zh-Hans':{
  subtitle:'PS5 GTA VI 独立离线字幕与 HUD 增强 · 实时热重载',
  tab_gen:'通用与对话栏',tab_lyr:'滚动歌词',tab_pol:'警务面板',tab_aud:'NPC 与灵敏度',
  sec_core:'基础设置',sec_dlg:'对话字幕栏（电台 DJ + 路人 NPC 共用）',
  l_enabled:'总开关',d_enabled:'关闭后隐藏所有附加 HUD 面板',
  l_ui_lang:'游戏内 HUD / 菜单语言',d_ui_lang:'默认自动跟随字幕库及 /data/vicehud/lang.ini（非中文库自动回退英文防方块）；强制指定可跳过 lang.ini',
  o_lang_auto:'自动 (推荐)',
  l_reduced_motion:'减少动态效果（MEMC 友好）',d_reduced_motion:'缩短位移改为轻量渐隐，适合开启运动补偿的显示器',
  l_menu_combo:'游戏内手柄设置菜单呼出方式',d_menu_combo:'纯离线在游戏画面内滑动触摸板或按组合键呼出原生设置面板',
  o_c0:'触摸板向左滑 (默认)',o_c1:'触摸板向右滑',o_c2:'触摸板向上滑',o_c3:'触摸板向下滑',o_c4:'L1 + R1 + 十字键下',o_c5:'关闭快捷键',
  l_menu_size:'游戏内菜单显示大小',d_menu_size:'紧凑（桌面显示器）/ 标准（默认）/ 大字（客厅 4K 电视）',
  o_ms_com:'紧凑',o_ms_std:'标准 (默认)',o_ms_lrg:'大字 (客厅电视)',
  l_dlg_renderer:'显示方式',d_dlg_renderer:'游戏原生底栏（默认，固定底部且避让主线）或 ViceHUD 4K 独立字幕栏（单语也可移至顶部）',
  o_ren_native:'游戏原生底栏 (默认)',o_ren_custom:'ViceHUD 独立字幕栏',
  l_dlg_lang:'对话语言',d_dlg_lang:'仅译文 / 仅原文（缺失时自动回退译文）/ 双语（自动启用独立栏并同步作用于警务与路人）',
  o_dl_trans:'仅译文 (默认)',o_dl_orig:'仅原文',o_dl_bil:'双语 (译文+原文)',
  l_dlg_pos:'独立栏位置',d_dlg_pos:'底部（Y=2100 向上堆叠）/ 顶部（指南针正下方 Y=150 向下堆叠）/ 自定义 Y',
  o_pos_bot:'底部 (默认)',o_pos_top:'顶部 (指南针下)',o_pos_cus:'自定义 Y',
  l_dlg_story:'剧情时行为',d_dlg_story:'剧情优先（主线对话+2秒冷却期间避让）或 独立显示（主线对话期间顶部/独立栏仍可读完电台与路人）',
  o_st_yield:'剧情优先 (默认)',o_st_indep:'独立显示',
  l_bil_scale:'独立栏字号缩放',d_bil_scale:'ViceHUD 4K 独立字幕栏字号比例（0.70x-1.60x）',
  l_dlg_y:'自定义位置 Y',d_dlg_y:'4K 逻辑纵坐标（120-2145；小于 1080 顶锚向下堆叠，其余底锚向上堆叠）',
  l_bil_gap:'独立栏两行间距',d_bil_gap:'两行独立字幕之间的基准间距（0-25，随字号同比缩放一次）',
  l_bil_bg_on:'独立栏黑色背景',d_bil_bg_on:'在 4K 独立字幕栏文字后绘制黑色背景底框（仅 01.003.001+ 支持）',
  d_bil_bg_002:'当前 01.002.001 代码洞仅 4,832 B，不支持独立栏黑色背景（配置已保留，01.003.001 可用）',
  l_bil_bg:'背景不透明度',d_bil_bg:'独立字幕栏黑色背景不透明度（0%-85%，默认 55%）',
  l_bil_anim:'独立栏入场动画',d_bil_anim:'默认开启（10px 轻滑+淡入）；关闭后瞬间出现（同游戏原生字幕）',
  b_switch_custom:'切换为独立栏',
  h_native_inactive:'当前选择“游戏原生底栏”：原生栏固定在底部且剧情时避让。如需顶部/自定义位置或独立显示，请切换为 ViceHUD 独立字幕栏。',
  h_bil_auto:'双语模式运行时将自动使用 ViceHUD 独立字幕栏；如需切回游戏原生底栏，请先将对话语言改为单语。',
  h_overlap:'提示：独立显示且位于底部时，电台/路人字幕可能与主线剧情字幕重叠，建议将独立栏位置改为“顶部”。',
  l_lyrics_enabled:'启用右侧歌词',d_lyrics_enabled:'支持车载电台、耳机电台与副驾驶听歌',
  l_lyrics_bilingual:'歌词双语显示',d_lyrics_bilingual:'关闭后仅显示译文歌词',
  l_lyrics_scroll:'连续滚动动画',d_lyrics_scroll:'开启为 280ms 缓动滚动，关闭为柔和切句',
  l_lyrics_show_prev:'歌词排数模式',d_lyrics_show_prev:'三排为“上一句+当前+下一句”；双排为清爽“当前+下一句”',
  o_3row:'三排（含上一句）',o_2row:'双排（当前+下一句）',
  l_lyrics_banner:'切歌信息横幅',d_lyrics_banner:'关闭 / 切歌短暂显示 / 播放期间常驻显示歌名、歌手与电台',
  o_ban_off:'关闭',o_ban_cutin:'切歌短暂显示 (默认)',o_ban_keep:'常驻显示',
  l_lyrics_story:'剧情对白时歌词',d_lyrics_story:'保持显示可避免接电话/车内剧情聊天时歌词闪烁；自动避让带 2.5s 防抖',
  o_keep:'保持显示（默认）',o_hide:'自动避让',
  l_lyrics_scale:'歌词与横幅字号缩放',d_lyrics_scale:'歌词与歌曲横幅同比联动缩放',
  l_lyrics_anim:'滚动动画时长 (ms)',l_lyrics_x:'歌词区域 X 坐标',l_lyrics_y:'歌词区域 Y 坐标',
  l_pol_mode:'警务面板模式',d_pol_mode:'战术模式含滑入/呼吸态势条；基础模式为极简贴条',
  o_tac:'战术模式',o_bas:'基础模式',
  l_pol_scale:'警务卡字号与宽度缩放',d_pol_scale:'字号、卡片宽度、行距同比联动防出框',
  l_pol_alpha:'烟熏黑底透明度',l_pol_x:'警务卡 X 坐标',l_pol_y:'警务卡 Y 坐标',
  l_npc_place:'路人字幕位置',d_npc_place:'实验性功能：智能混合在主角近处可见路人头顶显示（最多 2 人），离屏/剧情时自动回落对话栏',
  o_bar:'对话栏（默认）',o_hyb:'智能混合（头顶+对话栏·实验性）',
  l_npc_lines:'路人 NPC 最大行数',d_npc_lines:'选“关闭”可屏蔽路人字幕；选 2 行可在混合模式下同时显示 2 个头顶字幕',
  o_l0:'关闭（不显示路人）',o_l1:'1 行（推荐）',o_l2:'2 行',
  l_npc_colors:'多路人说话人配色',d_npc_colors:'多名路人同时或交替说话时，使用不同颜色标签区分说话人',
  l_npc_dist:'头顶字幕触发距离 (米)',d_npc_dist:'实验性：主角到路人进入头顶显示的距离上限（5-15m，退出为 D+1m）',
  l_npc_scale:'头顶字幕字号比例',d_npc_scale:'混合模式下路人头顶字幕的字号比例（80%-140%）',
  l_npc_gain:'路人 NPC 拾取门槛',d_npc_gain:'调低（如 0.015）可收录更远的环境路人；调高仅收近处清晰对话（默认 0.045）',
  l_pol_gain:'警务语音拾取门槛',d_pol_gain:'默认 0.016',
  l_hyst:'语音保持迟滞 (ms)',d_hyst:'防止声音短暂波动导致字幕闪烁',
  b_reset:'还原默认',b_stop:'安全退出插件',b_save:'保存并立即生效',
  m_saved:'已保存并实时热重载生效',m_fail:'保存失败',m_reset_q:'确定还原全部参数为默认值？',m_reset_ok:'已还原默认值并立即生效',
  m_stop_q:'确定安全退出 ViceHUD Native 并卸载所有画面控件？',m_stop_ok:'已发送安全退出指令，插件将在 1 秒内清理并关闭',m_conn:'无法连接 PS5 设置服务'
},
'zh-Hant':{
  subtitle:'PS5 GTA VI 獨立離線字幕與 HUD 增強 · 即時熱重載',
  tab_gen:'通用與對話欄',tab_lyr:'滾動歌詞',tab_pol:'警務面板',tab_aud:'NPC 與靈敏度',
  sec_core:'基礎設定',sec_dlg:'對話字幕欄（電台 DJ + 路人 NPC 共用）',
  l_enabled:'總開關',d_enabled:'關閉後隱藏所有附加 HUD 面板',
  l_ui_lang:'遊戲內 HUD / 選單語言',d_ui_lang:'預設自動跟隨字幕庫與 /data/vicehud/lang.ini（非中文庫自動回退英文防方框）；強制指定可略過 lang.ini',
  o_lang_auto:'自動 (推薦)',
  l_reduced_motion:'減少動態效果（MEMC 友善）',d_reduced_motion:'縮短位移改為輕量漸隱，適合開啟運動補償的顯示器',
  l_menu_combo:'遊戲內手把設定選單呼出方式',d_menu_combo:'純離線於遊戲畫面內滑動觸控板或按組合鍵開啟原生設定面板',
  o_c0:'觸控板向左滑 (預設)',o_c1:'觸控板向右滑',o_c2:'觸控板向上滑',o_c3:'觸控板向下滑',o_c4:'L1 + R1 + 十字鍵下',o_c5:'關閉快捷鍵',
  l_menu_size:'遊戲內選單顯示大小',d_menu_size:'緊湊（桌面顯示器）/ 標準（預設）/ 大字（客廳 4K 電視）',
  o_ms_com:'緊湊',o_ms_std:'標準 (預設)',o_ms_lrg:'大字 (客廳電視)',
  l_dlg_renderer:'顯示方式',d_dlg_renderer:'遊戲原生底欄（預設，固定底部且避讓主線）或 ViceHUD 4K 獨立字幕欄（單語也可移至頂部）',
  o_ren_native:'遊戲原生底欄 (預設)',o_ren_custom:'ViceHUD 獨立字幕欄',
  l_dlg_lang:'對話語言',d_dlg_lang:'僅譯文 / 僅原文（缺失時自動回退譯文）/ 雙語（自動啟用獨立欄並同步作用於警務與路人）',
  o_dl_trans:'僅譯文 (預設)',o_dl_orig:'僅原文',o_dl_bil:'雙語 (譯文+原文)',
  l_dlg_pos:'獨立欄位置',d_dlg_pos:'底部（Y=2100 向上堆疊）/ 頂部（指南針正下方 Y=150 向下堆疊）/ 自訂 Y',
  o_pos_bot:'底部 (預設)',o_pos_top:'頂部 (指南針下)',o_pos_cus:'自訂 Y',
  l_dlg_story:'劇情時行為',d_dlg_story:'劇情優先（主線對話+2秒冷卻期間避讓）或 獨立顯示（主線對話期間頂部/獨立欄仍可讀完電台與路人）',
  o_st_yield:'劇情優先 (預設)',o_st_indep:'獨立顯示',
  l_bil_scale:'獨立欄字號縮放',d_bil_scale:'ViceHUD 4K 獨立字幕欄字號比例（0.70x-1.60x）',
  l_dlg_y:'自訂位置 Y',d_dlg_y:'4K 邏輯縱座標（120-2145；小於 1080 頂錨向下堆疊，其餘底錨向上堆疊）',
  l_bil_gap:'獨立欄兩行間距',d_bil_gap:'兩行獨立字幕之間的基準間距（0-25，隨字號同比縮放一次）',
  l_bil_bg_on:'獨立欄黑色背景',d_bil_bg_on:'於 4K 獨立字幕欄文字後繪製黑色背景底框（僅 01.003.001+ 支援）',
  d_bil_bg_002:'目前 01.002.001 程式碼洞僅 4,832 B，不支援獨立欄黑色背景（設定已保留，01.003.001 可用）',
  l_bil_bg:'背景不透明度',d_bil_bg:'獨立字幕欄黑色背景不透明度（0%-85%，預設 55%）',
  l_bil_anim:'獨立欄入場動畫',d_bil_anim:'預設開啟（10px 輕滑+淡入）；關閉後瞬間出現（同遊戲原生字幕）',
  b_switch_custom:'切換為獨立欄',
  h_native_inactive:'目前選擇「遊戲原生底欄」：原生欄固定於底部且劇情時避讓。如需頂部/自訂位置或獨立顯示，請切換為 ViceHUD 獨立字幕欄。',
  h_bil_auto:'雙語模式執行時將自動使用 ViceHUD 獨立字幕欄；如需切回遊戲原生底欄，請先將對話語言改為單語。',
  h_overlap:'提示：獨立顯示且位於底部時，電台/路人字幕可能與主線劇情字幕重疊，建議將獨立欄位置改為「頂部」。',
  l_lyrics_enabled:'啟用右側歌詞',d_lyrics_enabled:'支援車載電台、耳機電台與副駕駛聽歌',
  l_lyrics_bilingual:'歌詞雙語顯示',d_lyrics_bilingual:'關閉後僅顯示譯文歌詞',
  l_lyrics_scroll:'連續滾動動畫',d_lyrics_scroll:'開啟為 280ms 緩動滾動，關閉為柔和切句',
  l_lyrics_show_prev:'歌詞排數模式',d_lyrics_show_prev:'三排為「上一句+目前+下一句」；雙排為清爽「目前+下一句」',
  o_3row:'三排（含上一句）',o_2row:'雙排（目前+下一句）',
  l_lyrics_banner:'切歌資訊橫幅',d_lyrics_banner:'關閉 / 切歌短暫顯示 / 播放期間常駐顯示歌名、歌手與電台',
  o_ban_off:'關閉',o_ban_cutin:'切歌短暫顯示 (預設)',o_ban_keep:'常駐顯示',
  l_lyrics_story:'劇情對白時歌詞',d_lyrics_story:'保持顯示可避免接電話/車內聊天時歌詞閃爍；自動避讓帶 2.5s 防抖',
  o_keep:'保持顯示（預設）',o_hide:'自動避讓',
  l_lyrics_scale:'歌詞與橫幅字號縮放',d_lyrics_scale:'歌詞與歌曲橫幅同比聯動縮放',
  l_lyrics_anim:'滾動動畫時長 (ms)',l_lyrics_x:'歌詞區域 X 座標',l_lyrics_y:'歌詞區域 Y 座標',
  l_pol_mode:'警務面板模式',d_pol_mode:'戰術模式含滑入/呼吸態勢條；基礎模式為極簡貼條',
  o_tac:'戰術模式',o_bas:'基礎模式',
  l_pol_scale:'警務卡字號與寬度縮放',d_pol_scale:'字號、卡片寬度、行距同比聯動防出框',
  l_pol_alpha:'煙燻黑底透明度',l_pol_x:'警務卡 X 座標',l_pol_y:'警務卡 Y 座標',
  l_npc_place:'路人字幕位置',d_npc_place:'實驗性功能：智慧混合於主角近處可見路人頭頂顯示（最多 2 人），離屏/劇情時自動回落對話欄',
  o_bar:'對話欄（預設）',o_hyb:'智慧混合（頭頂+對話欄·實驗性）',
  l_npc_lines:'路人 NPC 最大行數',d_npc_lines:'選「關閉」可屏蔽路人字幕；選 2 行可在混合模式下同時顯示 2 個頭頂字幕',
  o_l0:'關閉（不顯示路人）',o_l1:'1 行（推薦）',o_l2:'2 行',
  l_npc_colors:'多路人說話人配色',d_npc_colors:'多名路人同時或交替說話時，使用不同顏色標籤區分說話人',
  l_npc_dist:'頭頂字幕觸發距離 (公尺)',d_npc_dist:'實驗性：主角到路人進入頭頂顯示的距離上限（5-15m，退出為 D+1m）',
  l_npc_scale:'頭頂字幕字號比例',d_npc_scale:'混合模式下路人頭頂字幕的字號比例（80%-140%）',
  l_npc_gain:'路人 NPC 拾取門檻',d_npc_gain:'調低（如 0.015）可收錄更遠的環境路人；調高僅收近處清晰對話（預設 0.045）',
  l_pol_gain:'警務語音拾取門檻',d_pol_gain:'預設 0.016',
  l_hyst:'語音保持遲滯 (ms)',d_hyst:'防止聲音短暫波動導致字幕閃爍',
  b_reset:'還原預設',b_stop:'安全退出外掛',b_save:'儲存並立即生效',
  m_saved:'已儲存並即時熱重載生效',m_fail:'儲存失敗',m_reset_q:'確定還原全部參數為預設值？',m_reset_ok:'已還原預設值並立即生效',
  m_stop_q:'確定安全退出 ViceHUD Native 並卸載所有畫面控制項？',m_stop_ok:'已送出安全退出指令，外掛將於 1 秒內清理並關閉',m_conn:'無法連線 PS5 設定服務'
},
'en':{
  subtitle:'PS5 GTA VI Offline Subtitles & Native 4K HUD · Live Hot-Reload',
  tab_gen:'General & Dialogue',tab_lyr:'Lyrics',tab_pol:'Police HUD',tab_aud:'NPC & Gain',
  sec_core:'Core Settings',sec_dlg:'Dialogue Subtitle Bar (Shared by Radio DJ & NPC)',
  l_enabled:'Master Enable',d_enabled:'Hide all supplementary HUD overlays when unchecked',
  l_ui_lang:'In-Game HUD / Menu Language',d_ui_lang:'Auto follows .vhi tag & /data/vicehud/lang.ini (non-Chinese DBs default to safe English ASCII)',
  o_lang_auto:'Auto (Recommended)',
  l_reduced_motion:'Reduced Motion (MEMC Friendly)',d_reduced_motion:'Gentle fade-only transitions without slides',
  l_menu_combo:'In-Game Gamepad Menu Trigger',d_menu_combo:'Open the pure-offline 4K settings overlay in-game',
  o_c0:'Touchpad Left Swipe (Default)',o_c1:'Touchpad Right Swipe',o_c2:'Touchpad Up Swipe',o_c3:'Touchpad Down Swipe',o_c4:'L1 + R1 + D-Pad Down',o_c5:'Disabled',
  l_menu_size:'In-Game Menu Display Size',d_menu_size:'Compact (desktop monitor) / Standard (default) / Large (4K TV)',
  o_ms_com:'Compact',o_ms_std:'Standard (Default)',o_ms_lrg:'Large (4K TV)',
  l_dlg_renderer:'Display Mode',d_dlg_renderer:'Native bottom bar (default, yields to story) or ViceHUD 4K standalone bar (top/bottom/custom)',
  o_ren_native:'Native Bottom Bar (Default)',o_ren_custom:'ViceHUD Standalone Bar',
  l_dlg_lang:'Dialogue Language',d_dlg_lang:'Translation only / Original only (falls back to translation if missing) / Bilingual (auto standalone)',
  o_dl_trans:'Translation Only (Default)',o_dl_orig:'Original Only',o_dl_bil:'Bilingual (Trans + Orig)',
  l_dlg_pos:'Standalone Bar Position',d_dlg_pos:'Bottom (Y=2100 upward) / Top (below compass Y=150 downward) / Custom Y',
  o_pos_bot:'Bottom (Default)',o_pos_top:'Top (Below Compass)',o_pos_cus:'Custom Y',
  l_dlg_story:'Behavior During Story',d_dlg_story:'Story Priority (yield + 2s cooldown) or Independent (keep reading Radio/NPC while story subtitles run)',
  o_st_yield:'Story Priority (Default)',o_st_indep:'Independent Display',
  l_bil_scale:'Standalone Bar Font Scale',d_bil_scale:'Font scale for ViceHUD 4K standalone dialogue bar (0.70x-1.60x)',
  l_dlg_y:'Custom Position Y',d_dlg_y:'4K logical Y (120-2145; <1080 top-anchored downward, else bottom-anchored upward)',
  l_bil_gap:'Standalone Bar Line Gap',d_bil_gap:'Gap between two stacked dialogue lines (0-25, scaled once by font scale)',
  l_bil_bg_on:'Standalone Bar Backdrop',d_bil_bg_on:'Draw a dark backdrop hugging standalone 4K dialogue lines (01.003.001+ only)',
  d_bil_bg_002:'Unavailable on 01.002.001 (4,832 B code-cave limit; preference preserved for 01.003.001)',
  l_bil_bg:'Backdrop Opacity',d_bil_bg:'Opacity of standalone dialogue backdrop (0%-85%, default 55%)',
  l_bil_anim:'Entrance Animation',d_bil_anim:'Default on (10 px slide + fade); off = appear instantly like native subtitles',
  b_switch_custom:'Switch to Standalone Bar',
  h_native_inactive:'Native Bottom Bar is active: it stays at bottom and yields during story. Switch to ViceHUD Standalone Bar to use Top/Custom position or Independent display.',
  h_bil_auto:'Bilingual mode automatically uses the ViceHUD Standalone Bar. Choose a single-language mode first to return to the Native Bottom Bar.',
  h_overlap:'Note: Independent display at Bottom may overlap main story subtitles. Top (below compass) is recommended.',
  l_lyrics_enabled:'Enable Right Lyrics',d_lyrics_enabled:'Works in driver seat, passenger seat & in-game headphones',
  l_lyrics_bilingual:'Bilingual Lyrics',d_lyrics_bilingual:'Show English original below translated lyric line',
  l_lyrics_scroll:'Continuous Scrolling',d_lyrics_scroll:'Smooth EaseOutCubic scrolling vs soft crossfade',
  l_lyrics_show_prev:'Lyric Row Layout',d_lyrics_show_prev:'3 rows (Prev+Cur+Next) or 2 rows (Cur+Next)',
  o_3row:'3 Rows (with Previous)',o_2row:'2 Rows (Cur + Next)',
  l_lyrics_banner:'Song Info Banner',d_lyrics_banner:'Off / Brief fade-in on song change / Always visible while song plays',
  o_ban_off:'Off',o_ban_cutin:'On Song Change (Default)',o_ban_keep:'Always On',
  l_lyrics_story:'Lyrics During Story Dialogue',d_lyrics_story:'Keep visible during calls/story or auto-hide with 2.5s debounce',
  o_keep:'Keep Visible (Default)',o_hide:'Auto-Hide',
  l_lyrics_scale:'Lyrics & Banner Font Scale',d_lyrics_scale:'Proportional scale for lyrics and song banner',
  l_lyrics_anim:'Scroll Animation (ms)',l_lyrics_x:'Lyrics Pos X',l_lyrics_y:'Lyrics Pos Y',
  l_pol_mode:'Police Panel Mode',d_pol_mode:'Tactical (slide-in + breathing alerts) vs Basic smoke strips',
  o_tac:'Tactical Mode',o_bas:'Basic Mode',
  l_pol_scale:'Police Card Scale',d_pol_scale:'Proportional scale for font, width & spacing',
  l_pol_alpha:'Card Background Opacity',l_pol_x:'Police Pos X',l_pol_y:'Police Pos Y',
  l_npc_place:'NPC Subtitle Placement',d_npc_place:'Experimental: up to 2 nearby visible speakers overhead, others fall back to dialogue bar',
  o_bar:'Dialogue Bar (Default)',o_hyb:'Hybrid (Overhead + Bar, Exp.)',
  l_npc_lines:'NPC Max Lines',d_npc_lines:'Off disables NPC subtitles; 2 enables 2 simultaneous overhead speakers',
  o_l0:'Off (Hide NPCs)',o_l1:'1 Line (Recommended)',o_l2:'2 Lines',
  l_npc_colors:'NPC Speaker Colors',d_npc_colors:'Distinguish concurrent or alternating NPC speakers with distinct tag colors',
  l_npc_dist:'Overhead Trigger Distance (m)',d_npc_dist:'Experimental: player-to-NPC distance cap (5-15m, exit D+1m)',
  l_npc_scale:'Overhead Font Scale',d_npc_scale:'Base font scale for overhead NPC bubbles (80%-140%)',
  l_npc_gain:'NPC Audio Gain Threshold',d_npc_gain:'Lower (e.g. 0.015) captures distant ambient NPCs; higher = nearby only (default 0.045)',
  l_pol_gain:'Police Speech Gain Threshold',d_pol_gain:'Default 0.016',
  l_hyst:'Audio Hold Hysteresis (ms)',d_hyst:'Prevents flicker on brief audio dips',
  b_reset:'Reset Defaults',b_stop:'Safe Exit Payload',b_save:'Save & Hot-Reload',
  m_saved:'Saved & hot-reloaded live',m_fail:'Save failed',m_reset_q:'Reset all settings to defaults?',m_reset_ok:'Defaults restored & applied',
  m_stop_q:'Cleanly stop ViceHUD Native and remove all HUD overlays?',m_stop_ok:'Safe exit requested; payload will unload within 1 second',m_conn:'Cannot connect to PS5 settings server'
}};
let curLang='zh-Hans';
let supportsBackdrop=true;
function setWebLang(l){
  if(!I18N[l])l='en';
  curLang=l;try{localStorage.setItem('vh_lang',l);}catch(e){}
  const d=I18N[l];
  document.querySelectorAll('[data-i]').forEach(el=>{const k=el.getAttribute('data-i');if(d[k])el.textContent=d[k];});
  ['zh-Hans','zh-Hant','en'].forEach(k=>document.getElementById('lb-'+k).classList.toggle('active',k===l));
  refreshDialogueHints();
}
function t(k){return (I18N[curLang]&&I18N[curLang][k])||k;}
const checks=['enabled','bilingual_bg','bilingual_anim','reduced_motion','lyrics_enabled','lyrics_bilingual','lyrics_scroll','npc_speaker_colors'];
const ranges=['bilingual_font_scale','dialogue_bar_y','bilingual_line_gap','bilingual_bg_alpha','lyrics_font_scale','lyrics_anim_ms','lyrics_x','lyrics_y','police_font_scale','police_bg_alpha','police_x','police_y','npc_head_distance_m','npc_head_scale_pct','npc_min_gain','pol_min_gain','hysteresis_ms'];
function showTab(id,el){document.querySelectorAll('.panel').forEach(p=>p.classList.remove('active'));document.querySelectorAll('.tab').forEach(x=>x.classList.remove('active'));document.getElementById('tab-'+id).classList.add('active');el.classList.add('active');}
function fmt(id,v){if(id.endsWith('_scale'))return Number(v).toFixed(2)+'x';if(id.endsWith('_gain'))return Number(v).toFixed(3);if(id==='police_bg_alpha'||id==='bilingual_bg_alpha')return Math.round(Number(v)*100)+'%';if(id==='npc_head_distance_m')return v+'m';if(id==='npc_head_scale_pct')return v+'%';return v;}
function valEl(id){return document.getElementById(id==='pol_min_gain'?'v_pol_gain_v':'v_'+id);}
ranges.forEach(id=>{const el=document.getElementById(id);el.oninput=()=>{valEl(id).textContent=fmt(id,el.value);if(id==='dialogue_bar_y'){document.getElementById('dialogue_pos_preset').value='custom';refreshDialogueHints();}};});
['dialogue_renderer','dialogue_lang_mode','dialogue_pos_preset','dialogue_story_policy'].forEach(id=>{
  document.getElementById(id).onchange=()=>refreshDialogueHints();
});
function switchToStandalone(){
  document.getElementById('dialogue_renderer').value='custom';
  refreshDialogueHints();
}
function refreshDialogueHints(){
  const rawRen=document.getElementById('dialogue_renderer').value;
  const langM=document.getElementById('dialogue_lang_mode').value;
  const pos=document.getElementById('dialogue_pos_preset').value;
  const story=document.getElementById('dialogue_story_policy').value;
  const barY=Number(document.getElementById('dialogue_bar_y').value||2100);
  const effCustom=(rawRen==='custom'||langM==='bilingual');
  const hb=document.getElementById('dlg_hint');
  const ht=document.getElementById('dlg_hint_txt');
  const btn=document.getElementById('btn_switch_custom');
  hb.className='hint-box';btn.style.display='none';
  if(langM==='bilingual'&&rawRen==='native'){
    hb.classList.add('show');ht.textContent=t('h_bil_auto');
  }else if(!effCustom&&(pos!=='bottom'||story==='independent')){
    hb.classList.add('show','warn');ht.textContent=t('h_native_inactive');btn.style.display='inline-block';
  }else if(effCustom&&story==='independent'&&(pos==='bottom'||(pos==='custom'&&barY>=1650))){
    hb.classList.add('show','warn');ht.textContent=t('h_overlap');
  }
  document.getElementById('row_pos').classList.toggle('dim',!effCustom);
  document.getElementById('row_story').classList.toggle('dim',!effCustom);
  document.getElementById('bilingual_bg').disabled=!supportsBackdrop;
  document.getElementById('bilingual_bg_alpha').disabled=!supportsBackdrop;
  document.getElementById('row_bg').classList.toggle('dim',!supportsBackdrop);
  document.getElementById('row_bg_a').classList.toggle('dim',!supportsBackdrop);
  document.getElementById('d_bil_bg_on_el').textContent=supportsBackdrop?t('d_bil_bg_on'):t('d_bil_bg_002');
}
function msg(txt,err){const el=document.getElementById('toast');el.style.color=err?'#f87171':'#34d399';el.textContent=txt;}
let loadedGains={npc_min:null,npc_keep:null,pol_min:null,pol_keep:null};
function addPill(parent,txt,warn){const el=document.createElement('span');el.className=warn?'pill pill-warn':'pill';el.textContent=txt;parent.appendChild(el);}
async function loadStatus(){
  try{
    const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)return null;
    const s=await r.json();
    supportsBackdrop=(s.supports_dialogue_backdrop!==false);
    const sb=document.getElementById('sbar');
    sb.textContent='';
    addPill(sb,'Build: '+(s.build||'waiting')+(s.aslr?' (ASLR '+(s.mapbase||'')+')':' ('+(s.mapbase||'')+')'));
    addPill(sb,'DB: '+(s.vhi_tag||'N/A'));
    addPill(sb,'HUD: '+(s.active_lang||'zh-Hans')+(s.lang_ini?' + lang.ini':''));
    if(!supportsBackdrop)addPill(sb,'01.002.001: Backdrop N/A',true);
    if(s.card_warning)addPill(sb,'WARN: '+s.card_warning,true);
    refreshDialogueHints();
    return s;
  }catch(e){return null;}
}
async function loadCfg(){
  const [rc,st]=await Promise.all([fetch('/api/config',{cache:'no-store'}).then(r=>r.json()),loadStatus()]);
  const c=rc;
  document.getElementById('ver').textContent=c.version||'v0.13.0';
  checks.forEach(id=>document.getElementById(id).checked=!!c[id]);
  document.getElementById('dialogue_renderer').value=c.dialogue_renderer||'native';
  document.getElementById('dialogue_lang_mode').value=c.dialogue_lang_mode||'translated';
  document.getElementById('dialogue_pos_preset').value=c.dialogue_pos_preset||'bottom';
  document.getElementById('dialogue_story_policy').value=c.dialogue_story_policy||'yield';
  document.getElementById('lyrics_banner_mode').value=!c.lyrics_banner?'off':(c.lyrics_station_keep?'keep':'cutin');
  document.getElementById('ui_lang').value=c.ui_lang||'auto';
  document.getElementById('police_tactical').value=c.police_tactical?'true':'false';
  document.getElementById('lyrics_show_prev').value=c.lyrics_show_prev?'true':'false';
  document.getElementById('lyrics_hide_on_story').value=c.lyrics_hide_on_story?'true':'false';
  document.getElementById('npc_placement').value=(c.npc_placement==='hybrid')?'hybrid':'bar';
  document.getElementById('npc_max_lines').value=String(c.npc_max_lines===undefined?1:c.npc_max_lines);
  document.getElementById('menu_combo').value=String(c.menu_combo===undefined?0:c.menu_combo);
  document.getElementById('menu_size').value=c.menu_size||'standard';
  ranges.forEach(id=>{const el=document.getElementById(id);if(c[id]!==undefined)el.value=c[id];valEl(id).textContent=fmt(id,el.value);});
  loadedGains={npc_min:Number(c.npc_min_gain),npc_keep:Number(c.npc_keep_gain),pol_min:Number(c.pol_min_gain),pol_keep:Number(c.pol_keep_gain)};
  let savedLang=null;try{savedLang=localStorage.getItem('vh_lang');}catch(e){}
  if(savedLang&&I18N[savedLang])setWebLang(savedLang);
  else if(st&&I18N[st.active_lang])setWebLang(st.active_lang);
  else{const nl=(navigator.language||'').toLowerCase();setWebLang(nl.includes('tw')||nl.includes('hk')||nl.includes('hant')?'zh-Hant':(nl.startsWith('zh')?'zh-Hans':'en'));}
  refreshDialogueHints();
}
async function saveCfg(){
  const bm=document.getElementById('lyrics_banner_mode').value;
  const body={
    dialogue_renderer:document.getElementById('dialogue_renderer').value,
    dialogue_lang_mode:document.getElementById('dialogue_lang_mode').value,
    dialogue_pos_preset:document.getElementById('dialogue_pos_preset').value,
    dialogue_story_policy:document.getElementById('dialogue_story_policy').value,
    lyrics_banner:(bm!=='off'),
    lyrics_station_keep:(bm==='keep'),
    ui_lang:document.getElementById('ui_lang').value,
    police_tactical:document.getElementById('police_tactical').value==='true',
    lyrics_show_prev:document.getElementById('lyrics_show_prev').value==='true',
    lyrics_hide_on_story:document.getElementById('lyrics_hide_on_story').value==='true',
    npc_placement:document.getElementById('npc_placement').value,
    npc_max_lines:Number(document.getElementById('npc_max_lines').value),
    menu_combo:Number(document.getElementById('menu_combo').value),
    menu_size:document.getElementById('menu_size').value
  };
  checks.forEach(id=>body[id]=document.getElementById(id).checked);
  ranges.forEach(id=>body[id]=Number(document.getElementById(id).value));
  body.npc_keep_gain=(loadedGains.npc_min!==null&&Math.abs(body.npc_min_gain-loadedGains.npc_min)<1e-6&&loadedGains.npc_keep!==null)?loadedGains.npc_keep:Number((body.npc_min_gain*0.5).toFixed(3));
  body.pol_keep_gain=(loadedGains.pol_min!==null&&Math.abs(body.pol_min_gain-loadedGains.pol_min)<1e-6&&loadedGains.pol_keep!==null)?loadedGains.pol_keep:Number((body.pol_min_gain*0.45).toFixed(3));
  const r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  if(r.ok){const saved=await r.json();loadedGains={npc_min:Number(saved.npc_min_gain),npc_keep:Number(saved.npc_keep_gain),pol_min:Number(saved.pol_min_gain),pol_keep:Number(saved.pol_keep_gain)};msg(t('m_saved'));setTimeout(loadStatus,350);}else msg(t('m_fail'),true);
}
async function resetCfg(){
  if(!confirm(t('m_reset_q')))return;
  const r=await fetch('/api/reset',{method:'POST'});
  if(r.ok){msg(t('m_reset_ok'));loadCfg();}
}
async function stopPlugin(){
  if(!confirm(t('m_stop_q')))return;
  await fetch('/api/stop',{method:'POST'});
  msg(t('m_stop_ok'));
}
loadCfg().catch(()=>msg(t('m_conn'),true));
</script>
</body>
</html>)HTML";

class WebSettingsServer {
    ViceConfig* shared_cfg_ = nullptr;
    RuntimeStatus* rt_status_ = nullptr;
    pthread_mutex_t* cfg_mtx_ = nullptr;
    std::atomic<uint32_t>* cfg_gen_ = nullptr;
    volatile sig_atomic_t* stop_flag_ = nullptr;
    const char* cfg_path_ = nullptr;

    pthread_t th_{};
    bool started_ = false;
    int srv_fd_ = -1;

    static void send_resp(int fd, const char* status, const char* ctype, const char* body, size_t len) {
        char hdr[320];
        int hlen = std::snprintf(hdr, sizeof(hdr),
            "HTTP/1.1 %s\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %zu\r\n"
            "Cache-Control: no-store, no-cache, must-revalidate\r\n"
            "Connection: close\r\n\r\n",
            status, ctype, len);
        if (hlen > 0) (void)::send(fd, hdr, static_cast<size_t>(hlen), 0);
        if (body && len > 0) (void)::send(fd, body, len, 0);
    }

    void handle_client(int cfd) {
        timeval tv{};
        tv.tv_sec = 2;
        tv.tv_usec = 0;
        setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        std::string s;
        s.reserve(2048);
        size_t hdr_end = std::string::npos;
        char chunk[2048];
        while (hdr_end == std::string::npos) {
            ssize_t n = ::recv(cfd, chunk, sizeof(chunk), 0);
            if (n <= 0) {
                ::close(cfd);
                return;
            }
            s.append(chunk, static_cast<size_t>(n));
            hdr_end = s.find("\r\n\r\n");
            if (hdr_end == std::string::npos && s.size() > kMaxHttpHeaderBytes) {
                const char* err = "Header Too Large";
                send_resp(cfd, "431 Request Header Fields Too Large", "text/plain", err, std::strlen(err));
                ::close(cfd);
                return;
            }
        }
        if (hdr_end + 4 > kMaxHttpHeaderBytes) {
            const char* err = "Header Too Large";
            send_resp(cfd, "431 Request Header Fields Too Large", "text/plain", err, std::strlen(err));
            ::close(cfd);
            return;
        }

        std::string headers = s.substr(0, hdr_end);
        std::string body = s.substr(hdr_end + 4);
        ParsedHttpHeaders ph = parse_http_headers(headers);
        if (!ph.ok) {
            const char* err = "Invalid Headers";
            send_resp(cfd, "400 Bad Request", "text/plain", err, std::strlen(err));
            ::close(cfd);
            return;
        }
        if (ph.has_transfer_encoding) {
            const char* err = "Transfer-Encoding Not Supported";
            send_resp(cfd, "501 Not Implemented", "text/plain", err, std::strlen(err));
            ::close(cfd);
            return;
        }

        const bool is_post_config = (s.rfind("POST /api/config", 0) == 0);
        if (s.rfind("POST ", 0) == 0) {
            if (is_post_config && !ph.has_content_length) {
                const char* err = "{\"error\":\"length_required\"}";
                send_resp(cfd, "411 Length Required", "application/json; charset=utf-8", err, std::strlen(err));
                ::close(cfd);
                return;
            }
            if (ph.content_length > kMaxHttpBodyBytes) {
                const char* err = "Payload Too Large";
                send_resp(cfd, "413 Payload Too Large", "text/plain", err, std::strlen(err));
                ::close(cfd);
                return;
            }
            while (ph.has_content_length && body.size() < ph.content_length) {
                size_t want = std::min(sizeof(chunk), ph.content_length - body.size());
                ssize_t n2 = ::recv(cfd, chunk, want, 0);
                if (n2 <= 0) {
                    const char* err = "Incomplete Request Body";
                    send_resp(cfd, "400 Bad Request", "text/plain", err, std::strlen(err));
                    ::close(cfd);
                    return;
                }
                body.append(chunk, static_cast<size_t>(n2));
            }
            if (ph.has_content_length && body.size() > ph.content_length) {
                body.resize(ph.content_length);
            }
        }

        if (s.rfind("GET /api/status", 0) == 0) {
            pthread_mutex_lock(cfg_mtx_);
            std::string js = rt_status_ ? rt_status_->to_json() : std::string("{\"version\":\"v0.13.0\"}");
            pthread_mutex_unlock(cfg_mtx_);
            send_resp(cfd, "200 OK", "application/json; charset=utf-8", js.data(), js.size());
        } else if (s.rfind("GET /api/config", 0) == 0) {
            pthread_mutex_lock(cfg_mtx_);
            std::string js = shared_cfg_->to_json();
            pthread_mutex_unlock(cfg_mtx_);
            send_resp(cfd, "200 OK", "application/json; charset=utf-8", js.data(), js.size());
        } else if (is_post_config) {
            pthread_mutex_lock(cfg_mtx_);
            ViceConfig candidate = *shared_cfg_;
            bool parsed_ok = candidate.apply_json(body);
            bool saved_ok = false;
            std::string js;
            if (parsed_ok) {
                saved_ok = candidate.save(cfg_path_);
                if (saved_ok) {
                    *shared_cfg_ = std::move(candidate);
                    js = shared_cfg_->to_json();
                    cfg_gen_->fetch_add(1u, std::memory_order_release);
                }
            }
            pthread_mutex_unlock(cfg_mtx_);
            if (!parsed_ok) {
                const char* err = "{\"error\":\"invalid_json\"}";
                send_resp(cfd, "400 Bad Request", "application/json; charset=utf-8", err, std::strlen(err));
            } else if (!saved_ok) {
                const char* err = "{\"error\":\"save_failed\"}";
                send_resp(cfd, "500 Internal Server Error", "application/json; charset=utf-8", err, std::strlen(err));
            } else {
                send_resp(cfd, "200 OK", "application/json; charset=utf-8", js.data(), js.size());
            }
        } else if (s.rfind("POST /api/reset", 0) == 0) {
            pthread_mutex_lock(cfg_mtx_);
            ViceConfig def_cfg{};
            bool saved_ok = def_cfg.save(cfg_path_);
            std::string js;
            if (saved_ok) {
                *shared_cfg_ = std::move(def_cfg);
                js = shared_cfg_->to_json();
                cfg_gen_->fetch_add(1u, std::memory_order_release);
            }
            pthread_mutex_unlock(cfg_mtx_);
            if (!saved_ok) {
                const char* err = "{\"error\":\"save_failed\"}";
                send_resp(cfd, "500 Internal Server Error", "application/json; charset=utf-8", err, std::strlen(err));
            } else {
                send_resp(cfd, "200 OK", "application/json; charset=utf-8", js.data(), js.size());
            }
        } else if (s.rfind("POST /api/stop", 0) == 0) {
            const char* ok = "{\"stopping\":true}";
            send_resp(cfd, "200 OK", "application/json; charset=utf-8", ok, std::strlen(ok));
            *stop_flag_ = 1;
        } else if (s.rfind("GET / ", 0) == 0 || s.rfind("GET /index", 0) == 0) {
            send_resp(cfd, "200 OK", "text/html; charset=utf-8", kSettingsHtml, sizeof(kSettingsHtml) - 1);
        } else {
            const char* nf = "Not Found";
            send_resp(cfd, "404 Not Found", "text/plain", nf, std::strlen(nf));
        }
        ::close(cfd);
    }

    static void* thread_main(void* arg) {
        auto* self = static_cast<WebSettingsServer*>(arg);
        while (!(*self->stop_flag_)) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(self->srv_fd_, &rfds);
            timeval tv{};
            tv.tv_sec = 0;
            tv.tv_usec = 200000;
            int r = ::select(self->srv_fd_ + 1, &rfds, nullptr, nullptr, &tv);
            if (r > 0 && FD_ISSET(self->srv_fd_, &rfds)) {
                sockaddr_in cli{};
                socklen_t clen = sizeof(cli);
                int cfd = ::accept(self->srv_fd_, reinterpret_cast<sockaddr*>(&cli), &clen);
                if (cfd >= 0) self->handle_client(cfd);
            }
        }
        return nullptr;
    }

public:
    bool start(ViceConfig* cfg, RuntimeStatus* status, pthread_mutex_t* mtx, std::atomic<uint32_t>* gen,
               volatile sig_atomic_t* stop_flag, const char* cfg_path) {
        shared_cfg_ = cfg;
        rt_status_ = status;
        cfg_mtx_ = mtx;
        cfg_gen_ = gen;
        stop_flag_ = stop_flag;
        cfg_path_ = cfg_path;

        srv_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (srv_fd_ < 0) return false;
        int opt = 1;
        setsockopt(srv_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(kWebPort);
        if (::bind(srv_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
            ::listen(srv_fd_, 4) != 0) {
            ::close(srv_fd_);
            srv_fd_ = -1;
            return false;
        }
        if (pthread_create(&th_, nullptr, thread_main, this) != 0) {
            ::close(srv_fd_);
            srv_fd_ = -1;
            return false;
        }
        started_ = true;
        return true;
    }

    void stop() {
        if (started_) {
            pthread_join(th_, nullptr);
            started_ = false;
        }
        if (srv_fd_ >= 0) {
            ::close(srv_fd_);
            srv_fd_ = -1;
        }
    }
};

} // namespace vicehud_web
