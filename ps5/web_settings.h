#pragma once
// Built-in lightweight LAN HTTP Settings UI for ViceHUD Native v0.12.1 (port 10271)
// Zero external dependencies, single background pthread, 100% optional (offline play unaffected).
// Supports live zh-Hans / zh-Hant / English Web UI switching + live ASLR/VHI/lang.ini status.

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
<title>ViceHUD Native v0.12.1</title>
<style>
:root{--bg:#090d16;--card:#111827;--line:#1f2937;--fg:#f3f4f6;--mut:#9ca3af;--cyan:#38bdf8;--pink:#f472b6;--red:#ef4444;--ok:#34d399}
*{box-sizing:border-box}
body{margin:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"PingFang SC","Microsoft YaHei",sans-serif;background:radial-gradient(circle at top right,#172554 0%,var(--bg) 52%);color:var(--fg);min-height:100vh;padding:18px}
.wrap{max-width:800px;margin:0 auto}
header{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:10px;margin-bottom:10px;padding-bottom:12px;border-bottom:1px solid var(--line)}
.brand{font-size:22px;font-weight:800;letter-spacing:.4px;background:linear-gradient(90deg,var(--cyan),var(--pink));-webkit-background-clip:text;-webkit-text-fill-color:transparent}
.hdr-r{display:flex;align-items:center;gap:8px;flex-wrap:wrap}
.badge{font-size:12px;color:var(--cyan);background:#0c4a6e55;border:1px solid #38bdf855;padding:3px 10px;border-radius:999px}
.lang-sw{display:flex;gap:4px}
.lang-btn{background:var(--card);border:1px solid var(--line);color:var(--mut);padding:3px 9px;border-radius:8px;cursor:pointer;font-size:12px;font-weight:600}
.lang-btn.active{color:#fff;border-color:var(--cyan);background:#0c4a6e66}
.status-bar{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:14px;font-size:12px;color:var(--mut)}
.pill{background:#0f172a;border:1px solid #1e293b;padding:3px 9px;border-radius:8px;font-family:ui-monospace,monospace}
.tabs{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:14px}
.tab{background:var(--card);border:1px solid var(--line);color:var(--mut);padding:8px 14px;border-radius:10px;cursor:pointer;font-size:14px;font-weight:600}
.tab.active{color:#fff;border-color:var(--cyan);background:#0c4a6e44}
.panel{display:none;background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px 18px;margin-bottom:14px}
.panel.active{display:block}
.row{display:flex;align-items:center;justify-content:space-between;gap:14px;padding:11px 0;border-bottom:1px solid #1f293788}
.row:last-child{border-bottom:none}
.lbl{font-size:14px;font-weight:600}
.sub{font-size:12px;color:var(--mut);margin-top:2px}
.ctl{display:flex;align-items:center;gap:10px;min-width:190px;justify-content:flex-end}
input[type=range]{width:140px;accent-color:var(--cyan)}
input[type=checkbox]{width:20px;height:20px;accent-color:var(--cyan);cursor:pointer}
select{background:#0f172a;color:#fff;border:1px solid #334155;border-radius:8px;padding:6px 10px;font-size:13px}
.val{font-family:ui-monospace,monospace;font-size:13px;color:var(--cyan);min-width:48px;text-align:right}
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
      <span class="badge" id="ver">v0.12.1</span>
    </div>
  </header>

  <div class="status-bar" id="sbar"></div>

  <div class="tabs">
    <button class="tab active" onclick="showTab('gen',this)" data-i="tab_gen">通用</button>
    <button class="tab" onclick="showTab('lyr',this)" data-i="tab_lyr">滚动歌词</button>
    <button class="tab" onclick="showTab('pol',this)" data-i="tab_pol">警务面板</button>
    <button class="tab" onclick="showTab('aud',this)" data-i="tab_aud">NPC 与灵敏度</button>
  </div>

  <div id="tab-gen" class="panel active">
    <div class="row"><div><div class="lbl" data-i="l_enabled">总开关</div><div class="sub" data-i="d_enabled">关闭后隐藏所有附加 HUD 面板</div></div><div class="ctl"><input type="checkbox" id="enabled"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bilingual_dialogue">对话双语字幕（学习模式）</div><div class="sub" data-i="d_bilingual_dialogue">开启后底部对话将改用自绘 4K 双语底栏（不再使用游戏原生字幕栏），支持 2 行向上堆叠与字号/位置自定义；警务与路人(含头顶)同步附英文</div></div><div class="ctl"><input type="checkbox" id="bilingual_dialogue"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_scale">双语底栏字号缩放</div><div class="sub" data-i="d_bil_scale">自绘 4K 双语底栏字号比例（0.70x-1.60x）</div></div><div class="ctl"><input type="range" id="bilingual_font_scale" min="0.70" max="1.60" step="0.05"/><span class="val" id="v_bilingual_font_scale"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_y">双语底栏贴边位置 Y</div><div class="sub" data-i="d_bil_y">4K 画面底边基准高度（1650-2145，默认 2100 贴近下沿，多行自动向上堆叠）</div></div><div class="ctl"><input type="range" id="bilingual_bottom_y" min="1650" max="2145" step="5"/><span class="val" id="v_bilingual_bottom_y"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_gap">双语底栏两行间距</div><div class="sub" data-i="d_bil_gap">自绘 4K 双语底栏上下两行之间的距离（0-25，实际值随字号缩放）</div></div><div class="ctl"><input type="range" id="bilingual_line_gap" min="0" max="25" step="1"/><span class="val" id="v_bilingual_line_gap"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_anim">双语底栏入场动画</div><div class="sub" data-i="d_bil_anim">关闭后字幕瞬间出现（和游戏原生字幕一致），不再有 10px 上滑 + 淡入</div></div><div class="ctl"><input type="checkbox" id="bilingual_anim"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_bg_on">双语底栏背景</div><div class="sub" data-i="d_bil_bg_on">在自绘 4K 双语底栏后绘制黑色背景（不透明度见下一项）</div></div><div class="ctl"><input type="checkbox" id="bilingual_bg"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_bil_bg">双语底栏背景不透明度</div><div class="sub" data-i="d_bil_bg">自绘 4K 双语底栏的黑色背景（0% = 关闭，默认 55%，最高 85%）</div></div><div class="ctl"><input type="range" id="bilingual_bg_alpha" min="0" max="0.85" step="0.05"/><span class="val" id="v_bilingual_bg_alpha"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_ui_lang">游戏内 HUD / 菜单语言</div><div class="sub" data-i="d_ui_lang">默认自动跟随字幕库及 /data/vicehud/lang.ini（非中文库自动回退英文防方块）；强制指定可跳过 lang.ini</div></div><div class="ctl"><select id="ui_lang"><option value="auto" data-i="o_lang_auto">自动 (推荐)</option><option value="zh-Hans">简体中文</option><option value="zh-Hant">繁體中文</option><option value="en">English (ASCII)</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_reduced_motion">减少动态效果（MEMC 友好）</div><div class="sub" data-i="d_reduced_motion">缩短位移改为轻量渐隐，适合开启运动补偿的显示器</div></div><div class="ctl"><input type="checkbox" id="reduced_motion"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_menu_combo">游戏内手柄设置菜单呼出方式</div><div class="sub" data-i="d_menu_combo">纯离线在游戏画面内滑动触摸板或按组合键呼出原生设置面板</div></div><div class="ctl"><select id="menu_combo"><option value="0" data-i="o_c0">触摸板向左滑 (默认)</option><option value="1" data-i="o_c1">触摸板向右滑</option><option value="2" data-i="o_c2">触摸板向上滑</option><option value="3" data-i="o_c3">触摸板向下滑</option><option value="4" data-i="o_c4">L1 + R1 + 十字键下</option><option value="5" data-i="o_c5">关闭快捷键</option></select></div></div>
  </div>

  <div id="tab-lyr" class="panel">
    <div class="row"><div><div class="lbl" data-i="l_lyrics_enabled">启用右侧歌词</div><div class="sub" data-i="d_lyrics_enabled">支持车载电台、耳机电台与副驾驶听歌</div></div><div class="ctl"><input type="checkbox" id="lyrics_enabled"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_bilingual">歌词双语显示</div><div class="sub" data-i="d_lyrics_bilingual">关闭后仅显示译文歌词</div></div><div class="ctl"><input type="checkbox" id="lyrics_bilingual"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_scroll">连续滚动动画</div><div class="sub" data-i="d_lyrics_scroll">开启为 280ms 缓动滚动，关闭为柔和切句</div></div><div class="ctl"><input type="checkbox" id="lyrics_scroll"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_show_prev">歌词排数模式</div><div class="sub" data-i="d_lyrics_show_prev">三排为“上一句+当前+下一句”；双排为清爽“当前+下一句”</div></div><div class="ctl"><select id="lyrics_show_prev"><option value="true" data-i="o_3row">三排（含上一句）</option><option value="false" data-i="o_2row">双排（当前+下一句）</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_banner">切歌信息横幅</div><div class="sub" data-i="d_lyrics_banner">切歌时渐入显示歌名、歌手与原生电台名</div></div><div class="ctl"><input type="checkbox" id="lyrics_banner"/></div></div>
    <div class="row"><div><div class="lbl" data-i="l_lyrics_station_keep">常驻电台名横幅</div><div class="sub" data-i="d_lyrics_station_keep">歌词播放期间保持显示电台名横幅（默认关闭）</div></div><div class="ctl"><input type="checkbox" id="lyrics_station_keep"/></div></div>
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
    <div class="row"><div><div class="lbl" data-i="l_npc_place">路人字幕位置</div><div class="sub" data-i="d_npc_place">实验性功能：智能混合在主角近处可见路人头顶显示（最多 2 人），离屏或超出距离自动回退底栏</div></div><div class="ctl"><select id="npc_placement"><option value="bar" data-i="o_bar">原底栏（默认）</option><option value="hybrid" data-i="o_hyb">智能混合（头顶+底栏·实验性）</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_lines">路人 NPC 最大行数</div><div class="sub" data-i="d_npc_lines">选“关闭”可屏蔽路人字幕；选 2 行可在混合模式下同时显示 2 个头顶字幕</div></div><div class="ctl"><select id="npc_max_lines"><option value="0" data-i="o_l0">关闭（不显示路人）</option><option value="1" data-i="o_l1">1 行（推荐）</option><option value="2" data-i="o_l2">2 行</option></select></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_dist">头顶字幕触发距离 (米)</div><div class="sub" data-i="d_npc_dist">实验性：主角到路人进入头顶显示的距离上限（5-15m，退出为 D+1m）</div></div><div class="ctl"><input type="range" id="npc_head_distance_m" min="5" max="15" step="1"/><span class="val" id="v_npc_head_distance_m"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_scale">头顶字幕字号比例</div><div class="sub" data-i="d_npc_scale">混合模式下路人头顶字幕的字号比例（80%-140%）</div></div><div class="ctl"><input type="range" id="npc_head_scale_pct" min="80" max="140" step="5"/><span class="val" id="v_npc_head_scale_pct"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_npc_gain">路人 NPC 拾取门槛</div><div class="sub" data-i="d_npc_gain">调低（如 0.015）可收录更远的环境路人；调高仅收近处清晰对话（默认 0.045）</div></div><div class="ctl"><input type="range" id="npc_min_gain" min="0.010" max="0.300" step="0.001"/><span class="val" id="v_npc_min_gain"></span></div></div>
    <div class="row"><div><div class="lbl" data-i="l_pol_gain">警务语音拾取门槛</div><div class="sub" data-i="d_pol_gain">默认 0.016</div></div><div class="ctl"><input type="range" id="pol_min_gain" min="0.005" max="0.250" step="0.001"/><span class="val" id="v_pol_min_gain"></span></div></div>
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
  tab_gen:'通用',tab_lyr:'滚动歌词',tab_pol:'警务面板',tab_aud:'NPC 与灵敏度',
  l_enabled:'总开关',d_enabled:'关闭后隐藏所有附加 HUD 面板',
  l_bil_gap:'双语底栏两行间距',d_bil_gap:'自绘 4K 双语底栏上下两行之间的距离（0-25，实际值随字号缩放）',l_bil_anim:'双语底栏入场动画',d_bil_anim:'关闭后字幕瞬间出现（和游戏原生字幕一致），不再有 10px 上滑 + 淡入',l_bil_bg_on:'双语底栏背景',d_bil_bg_on:'在自绘 4K 双语底栏后绘制黑色背景',l_bil_bg:'双语底栏背景不透明度',d_bil_bg:'自绘 4K 双语底栏的黑色背景（0% = 关闭，默认 55%）',l_bilingual_dialogue:'对话双语字幕（学习模式）',d_bilingual_dialogue:'开启后底部对话将改用自绘 4K 双语底栏（不再使用游戏原生字幕栏），支持 2 行向上堆叠与字号/位置自定义；警务与路人(含头顶)同步附英文',
  l_bil_scale:'双语底栏字号缩放',d_bil_scale:'自绘 4K 双语底栏字号比例（0.70x-1.60x）',
  l_bil_y:'双语底栏贴边位置 Y',d_bil_y:'4K 画面底边基准高度（1650-2145，默认 2100 贴近下沿，多行自动向上堆叠）',
  l_ui_lang:'游戏内 HUD / 菜单语言',d_ui_lang:'默认自动跟随字幕库及 /data/vicehud/lang.ini（非中文库自动回退英文防方块）；强制指定可跳过 lang.ini',
  o_lang_auto:'自动 (推荐)',
  l_reduced_motion:'减少动态效果（MEMC 友好）',d_reduced_motion:'缩短位移改为轻量渐隐，适合开启运动补偿的显示器',
  l_menu_combo:'游戏内手柄设置菜单呼出方式',d_menu_combo:'纯离线在游戏画面内滑动触摸板或按组合键呼出原生设置面板',
  o_c0:'触摸板向左滑 (默认)',o_c1:'触摸板向右滑',o_c2:'触摸板向上滑',o_c3:'触摸板向下滑',o_c4:'L1 + R1 + 十字键下',o_c5:'关闭快捷键',
  l_lyrics_enabled:'启用右侧歌词',d_lyrics_enabled:'支持车载电台、耳机电台与副驾驶听歌',
  l_lyrics_bilingual:'歌词双语显示',d_lyrics_bilingual:'关闭后仅显示译文歌词',
  l_lyrics_scroll:'连续滚动动画',d_lyrics_scroll:'开启为 280ms 缓动滚动，关闭为柔和切句',
  l_lyrics_show_prev:'歌词排数模式',d_lyrics_show_prev:'三排为“上一句+当前+下一句”；双排为清爽“当前+下一句”',
  o_3row:'三排（含上一句）',o_2row:'双排（当前+下一句）',
  l_lyrics_banner:'切歌信息横幅',d_lyrics_banner:'切歌时渐入显示歌名、歌手与原生电台名',
  l_lyrics_station_keep:'常驻电台名横幅',d_lyrics_station_keep:'歌词播放期间保持显示电台名横幅（默认关闭）',
  l_lyrics_story:'剧情对白时歌词',d_lyrics_story:'保持显示可避免接电话/车内剧情聊天时歌词闪烁；自动避让带 2.5s 防抖',
  o_keep:'保持显示（默认）',o_hide:'自动避让',
  l_lyrics_scale:'歌词与横幅字号缩放',d_lyrics_scale:'歌词与歌曲横幅同比联动缩放',
  l_lyrics_anim:'滚动动画时长 (ms)',l_lyrics_x:'歌词区域 X 坐标',l_lyrics_y:'歌词区域 Y 坐标',
  l_pol_mode:'警务面板模式',d_pol_mode:'战术模式含滑入/呼吸态势条；基础模式为极简贴条',
  o_tac:'战术模式',o_bas:'基础模式',
  l_pol_scale:'警务卡字号与宽度缩放',d_pol_scale:'字号、卡片宽度、行距同比联动防出框',
  l_pol_alpha:'烟熏黑底透明度',l_pol_x:'警务卡 X 坐标',l_pol_y:'警务卡 Y 坐标',
  l_npc_place:'路人字幕位置',d_npc_place:'实验性功能：智能混合在主角近处可见路人头顶显示（最多 2 人），离屏或超出距离自动回退底栏',
  o_bar:'原底栏（默认）',o_hyb:'智能混合（头顶+底栏·实验性）',
  l_npc_lines:'路人 NPC 最大行数',d_npc_lines:'选“关闭”可屏蔽路人字幕；选 2 行可在混合模式下同时显示 2 个头顶字幕',
  o_l0:'关闭（不显示路人）',o_l1:'1 行（推荐）',o_l2:'2 行',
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
  tab_gen:'通用',tab_lyr:'滾動歌詞',tab_pol:'警務面板',tab_aud:'NPC 與靈敏度',
  l_enabled:'總開關',d_enabled:'關閉後隱藏所有附加 HUD 面板',
  l_bil_gap:'雙語底欄兩行間距',d_bil_gap:'自繪 4K 雙語底欄上下兩行之間的距離（0-25，實際值隨字號縮放）',l_bil_anim:'雙語底欄入場動畫',d_bil_anim:'關閉後字幕瞬間出現（和遊戲原生字幕一致），不再有 10px 上滑 + 淡入',l_bil_bg_on:'雙語底欄背景',d_bil_bg_on:'在自繪 4K 雙語底欄後繪製黑色背景',l_bil_bg:'雙語底欄背景不透明度',d_bil_bg:'自繪 4K 雙語底欄的黑色背景（0% = 關閉，預設 55%）',l_bilingual_dialogue:'對話雙語字幕（學習模式）',d_bilingual_dialogue:'開啟後底部對話將改用自繪 4K 雙語底欄（不再使用遊戲原生字幕欄），支援 2 行向上堆疊與字號/位置自訂；警務與路人(含頭頂)同步附英文',
  l_bil_scale:'雙語底欄字號縮放',d_bil_scale:'自繪 4K 雙語底欄字號比例（0.70x-1.60x）',
  l_bil_y:'雙語底欄貼邊位置 Y',d_bil_y:'4K 畫面底邊基準高度（1650-2145，預設 2100 貼近下沿，多行自動向上堆疊）',
  l_ui_lang:'遊戲內 HUD / 選單語言',d_ui_lang:'預設自動跟隨字幕庫與 /data/vicehud/lang.ini（非中文庫自動回退英文防方框）；強制指定可略過 lang.ini',
  o_lang_auto:'自動 (推薦)',
  l_reduced_motion:'減少動態效果（MEMC 友善）',d_reduced_motion:'縮短位移改為輕量漸隱，適合開啟運動補償的顯示器',
  l_menu_combo:'遊戲內手把設定選單呼出方式',d_menu_combo:'純離線於遊戲畫面內滑動觸控板或按組合鍵開啟原生設定面板',
  o_c0:'觸控板向左滑 (預設)',o_c1:'觸控板向右滑',o_c2:'觸控板向上滑',o_c3:'觸控板向下滑',o_c4:'L1 + R1 + 十字鍵下',o_c5:'關閉快捷鍵',
  l_lyrics_enabled:'啟用右側歌詞',d_lyrics_enabled:'支援車載電台、耳機電台與副駕駛聽歌',
  l_lyrics_bilingual:'歌詞雙語顯示',d_lyrics_bilingual:'關閉後僅顯示譯文歌詞',
  l_lyrics_scroll:'連續滾動動畫',d_lyrics_scroll:'開啟為 280ms 緩動滾動，關閉為柔和切句',
  l_lyrics_show_prev:'歌詞排數模式',d_lyrics_show_prev:'三排為「上一句+目前+下一句」；雙排為清爽「目前+下一句」',
  o_3row:'三排（含上一句）',o_2row:'雙排（目前+下一句）',
  l_lyrics_banner:'切歌資訊橫幅',d_lyrics_banner:'切歌時漸入顯示歌名、歌手與原生電台名',
  l_lyrics_station_keep:'常駐電台名橫幅',d_lyrics_station_keep:'歌詞播放期間保持顯示電台名橫幅（預設關閉）',
  l_lyrics_story:'劇情對白時歌詞',d_lyrics_story:'保持顯示可避免接電話/車內聊天時歌詞閃爍；自動避讓帶 2.5s 防抖',
  o_keep:'保持顯示（預設）',o_hide:'自動避讓',
  l_lyrics_scale:'歌詞與橫幅字號縮放',d_lyrics_scale:'歌詞與歌曲橫幅同比聯動縮放',
  l_lyrics_anim:'滾動動畫時長 (ms)',l_lyrics_x:'歌詞區域 X 座標',l_lyrics_y:'歌詞區域 Y 座標',
  l_pol_mode:'警務面板模式',d_pol_mode:'戰術模式含滑入/呼吸態勢條；基礎模式為極簡貼條',
  o_tac:'戰術模式',o_bas:'基礎模式',
  l_pol_scale:'警務卡字號與寬度縮放',d_pol_scale:'字號、卡片寬度、行距同比聯動防出框',
  l_pol_alpha:'煙燻黑底透明度',l_pol_x:'警務卡 X 座標',l_pol_y:'警務卡 Y 座標',
  l_npc_place:'路人字幕位置',d_npc_place:'實驗性功能：智慧混合於主角近處可見路人頭頂顯示（最多 2 人），離屏或超出距離自動回退底欄',
  o_bar:'原底欄（預設）',o_hyb:'智慧混合（頭頂+底欄·實驗性）',
  l_npc_lines:'路人 NPC 最大行數',d_npc_lines:'選「關閉」可屏蔽路人字幕；選 2 行可在混合模式下同時顯示 2 個頭頂字幕',
  o_l0:'關閉（不顯示路人）',o_l1:'1 行（推薦）',o_l2:'2 行',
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
  tab_gen:'General',tab_lyr:'Lyrics',tab_pol:'Police HUD',tab_aud:'NPC & Gain',
  l_enabled:'Master Enable',d_enabled:'Hide all supplementary HUD overlays when unchecked',
  l_bil_gap:'Bilingual Bar Line Gap',d_bil_gap:'Distance between the two stacked lines of the custom 4K bilingual bar (0-25, scaled by the font scale)',l_bil_anim:'Bilingual Bar Entrance Animation',d_bil_anim:'Off = subtitles appear instantly like the native bar (no 10 px slide-up + fade)',l_bil_bg_on:'Bilingual Bar Backdrop',d_bil_bg_on:'Draw a black backdrop behind the custom 4K bilingual bar (opacity below)',l_bil_bg:'Bilingual Bar Backdrop Opacity',d_bil_bg:'Black backdrop behind the custom 4K bilingual bottom bar (0% = off, default 55%)',l_bilingual_dialogue:'Bilingual Dialogue (Language Learning)',d_bilingual_dialogue:'Replaces the native bottom bar with a custom 4K bilingual bar (up to 2 lines growing upward, customizable scale & Y) and adds English under Police/NPC/Radio',
  l_bil_scale:'Bilingual Bar Font Scale',d_bil_scale:'Font scale for custom 4K bottom bilingual bar (0.70x-1.60x)',
  l_bil_y:'Bilingual Bar Bottom Y',d_bil_y:'Bottom baseline Y on 4K stage (1650-2145, default 2100 near edge; extra lines grow upward)',
  l_ui_lang:'In-Game HUD / Menu Language',d_ui_lang:'Auto follows .vhi tag & /data/vicehud/lang.ini (non-Chinese DBs default to safe English ASCII)',
  o_lang_auto:'Auto (Recommended)',
  l_reduced_motion:'Reduced Motion (MEMC Friendly)',d_reduced_motion:'Gentle fade-only transitions without slides',
  l_menu_combo:'In-Game Gamepad Menu Trigger',d_menu_combo:'Open the pure-offline 4K settings overlay in-game',
  o_c0:'Touchpad Left Swipe (Default)',o_c1:'Touchpad Right Swipe',o_c2:'Touchpad Up Swipe',o_c3:'Touchpad Down Swipe',o_c4:'L1 + R1 + D-Pad Down',o_c5:'Disabled',
  l_lyrics_enabled:'Enable Right Lyrics',d_lyrics_enabled:'Works in driver seat, passenger seat & in-game headphones',
  l_lyrics_bilingual:'Bilingual Lyrics',d_lyrics_bilingual:'Show English original below translated lyric line',
  l_lyrics_scroll:'Continuous Scrolling',d_lyrics_scroll:'Smooth EaseOutCubic scrolling vs soft crossfade',
  l_lyrics_show_prev:'Lyric Row Layout',d_lyrics_show_prev:'3 rows (Prev+Cur+Next) or 2 rows (Cur+Next)',
  o_3row:'3 Rows (with Previous)',o_2row:'2 Rows (Cur + Next)',
  l_lyrics_banner:'Song Info Banner',d_lyrics_banner:'Fade-in song title, artist & native radio station name',
  l_lyrics_station_keep:'Always Show Station Banner',d_lyrics_station_keep:'Keep the station name banner visible while lyrics play (off by default)',
  l_lyrics_story:'Lyrics During Story Dialogue',d_lyrics_story:'Keep visible during calls/story or auto-hide with 2.5s debounce',
  o_keep:'Keep Visible (Default)',o_hide:'Auto-Hide',
  l_lyrics_scale:'Lyrics & Banner Font Scale',d_lyrics_scale:'Proportional scale for lyrics and song banner',
  l_lyrics_anim:'Scroll Animation (ms)',l_lyrics_x:'Lyrics Pos X',l_lyrics_y:'Lyrics Pos Y',
  l_pol_mode:'Police Panel Mode',d_pol_mode:'Tactical (slide-in + breathing alerts) vs Basic smoke strips',
  o_tac:'Tactical Mode',o_bas:'Basic Mode',
  l_pol_scale:'Police Card Scale',d_pol_scale:'Proportional scale for font, width & spacing',
  l_pol_alpha:'Card Background Opacity',l_pol_x:'Police Pos X',l_pol_y:'Police Pos Y',
  l_npc_place:'NPC Subtitle Placement',d_npc_place:'Experimental: up to 2 nearby visible speakers overhead, others fall back to bottom bar',
  o_bar:'Bottom Bar (Default)',o_hyb:'Hybrid (Overhead + Bar, Exp.)',
  l_npc_lines:'NPC Max Lines',d_npc_lines:'Off disables NPC subtitles; 2 enables 2 simultaneous overhead speakers',
  o_l0:'Off (Hide NPCs)',o_l1:'1 Line (Recommended)',o_l2:'2 Lines',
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
function setWebLang(l){
  if(!I18N[l])l='en';
  curLang=l;try{localStorage.setItem('vh_lang',l);}catch(e){}
  const d=I18N[l];
  document.querySelectorAll('[data-i]').forEach(el=>{const k=el.getAttribute('data-i');if(d[k])el.textContent=d[k];});
  ['zh-Hans','zh-Hant','en'].forEach(k=>document.getElementById('lb-'+k).classList.toggle('active',k===l));
}
function t(k){return (I18N[curLang]&&I18N[curLang][k])||k;}
const checks=['enabled','bilingual_dialogue','bilingual_bg','bilingual_anim','reduced_motion','lyrics_enabled','lyrics_bilingual','lyrics_scroll','lyrics_banner','lyrics_station_keep'];
const ranges=['bilingual_font_scale','bilingual_bottom_y','bilingual_line_gap','bilingual_bg_alpha','lyrics_font_scale','lyrics_anim_ms','lyrics_x','lyrics_y','police_font_scale','police_bg_alpha','police_x','police_y','npc_head_distance_m','npc_head_scale_pct','npc_min_gain','pol_min_gain','hysteresis_ms'];
function showTab(id,el){document.querySelectorAll('.panel').forEach(p=>p.classList.remove('active'));document.querySelectorAll('.tab').forEach(x=>x.classList.remove('active'));document.getElementById('tab-'+id).classList.add('active');el.classList.add('active');}
function fmt(id,v){if(id.endsWith('_scale'))return Number(v).toFixed(2)+'x';if(id.endsWith('_gain'))return Number(v).toFixed(3);if(id==='police_bg_alpha'||id==='bilingual_bg_alpha')return Math.round(Number(v)*100)+'%';if(id==='npc_head_distance_m')return v+'m';if(id==='npc_head_scale_pct')return v+'%';return v;}
ranges.forEach(id=>{const el=document.getElementById(id);el.oninput=()=>{document.getElementById('v_'+id).textContent=fmt(id,el.value);};});
function msg(txt,err){const el=document.getElementById('toast');el.style.color=err?'#f87171':'#34d399';el.textContent=txt;}
let loadedGains={npc_min:null,npc_keep:null,pol_min:null,pol_keep:null};
function addPill(parent,txt){const el=document.createElement('span');el.className='pill';el.textContent=txt;parent.appendChild(el);}
async function loadStatus(){
  try{
    const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)return null;
    const s=await r.json();
    const sb=document.getElementById('sbar');
    sb.textContent='';
    addPill(sb,'Build: '+(s.build||'waiting')+(s.aslr?' (ASLR '+(s.mapbase||'')+')':' ('+(s.mapbase||'')+')'));
    addPill(sb,'DB: '+(s.vhi_tag||'N/A'));
    addPill(sb,'HUD: '+(s.active_lang||'zh-Hans')+(s.lang_ini?' + lang.ini':''));
    return s;
  }catch(e){return null;}
}
async function loadCfg(){
  const [rc,st]=await Promise.all([fetch('/api/config',{cache:'no-store'}).then(r=>r.json()),loadStatus()]);
  const c=rc;
  document.getElementById('ver').textContent=c.version||'v0.12.1';
  checks.forEach(id=>document.getElementById(id).checked=!!c[id]);
  document.getElementById('ui_lang').value=c.ui_lang||'auto';
  document.getElementById('police_tactical').value=c.police_tactical?'true':'false';
  document.getElementById('lyrics_show_prev').value=c.lyrics_show_prev?'true':'false';
  document.getElementById('lyrics_hide_on_story').value=c.lyrics_hide_on_story?'true':'false';
  document.getElementById('npc_placement').value=(c.npc_placement==='hybrid')?'hybrid':'bar';
  document.getElementById('npc_max_lines').value=String(c.npc_max_lines===undefined?1:c.npc_max_lines);
  document.getElementById('menu_combo').value=String(c.menu_combo===undefined?0:c.menu_combo);
  ranges.forEach(id=>{const el=document.getElementById(id);el.value=c[id];document.getElementById('v_'+id).textContent=fmt(id,el.value);});
  loadedGains={npc_min:Number(c.npc_min_gain),npc_keep:Number(c.npc_keep_gain),pol_min:Number(c.pol_min_gain),pol_keep:Number(c.pol_keep_gain)};
  let savedLang=null;try{savedLang=localStorage.getItem('vh_lang');}catch(e){}
  if(savedLang&&I18N[savedLang])setWebLang(savedLang);
  else if(st&&I18N[st.active_lang])setWebLang(st.active_lang);
  else{const nl=(navigator.language||'').toLowerCase();setWebLang(nl.includes('tw')||nl.includes('hk')||nl.includes('hant')?'zh-Hant':(nl.startsWith('zh')?'zh-Hans':'en'));}
}
async function saveCfg(){
  const body={ui_lang:document.getElementById('ui_lang').value,police_tactical:document.getElementById('police_tactical').value==='true',lyrics_show_prev:document.getElementById('lyrics_show_prev').value==='true',lyrics_hide_on_story:document.getElementById('lyrics_hide_on_story').value==='true',npc_placement:document.getElementById('npc_placement').value,npc_max_lines:Number(document.getElementById('npc_max_lines').value),menu_combo:Number(document.getElementById('menu_combo').value)};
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
            std::string js = rt_status_ ? rt_status_->to_json() : std::string("{\"version\":\"v0.12.1\"}");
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
