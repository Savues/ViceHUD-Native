# Multi-Language Subtitle & HUD Localization Guide / 多语言字幕与界面本地化指南

Starting with **ViceHUD Native v0.12.0**, the PS5 payload is fully decoupled from any single display language. Community maintainers can support **Korean (`ko`), Japanese (`ja`), Russian (`ru`), Spanish (`es`), German (`de`), or any UTF-8 language** with **zero C++ recompilation**!

---

## 1. How Automatic HUD Language Resolution Works

When `ui_lang=auto` (default in `/data/vicehud/config.ini`):

1. **Built-in base language** is chosen automatically from your `/data/vicehud/vicehud.vhi` tag:
   - `Veyra-2026.12.7` or `Veyra-2026.12.7:zh-Hans` → **Simplified Chinese (`zh-Hans`)**
   - `Veyra-2026.12.7:zh-Hant` → **Traditional Chinese (`zh-Hant`)**
   - **Any other tag** (e.g., `Veyra-2026.12.7:ko`, `:ja`, `:en`, `:ru`) → **English (`en`, pure ASCII)** — guaranteed to render cleanly without missing-glyph boxes (`□□□`) in every GTA VI locale!
2. **External override (`/data/vicehud/lang.ini`)**:
   - If `/data/vicehud/lang.ini` exists on your PS5, ViceHUD Native automatically loads it on top of the base pack.
   - Any missing key safely falls back to the built-in default.
   - If you ever need an emergency fallback (e.g., testing a Chinese `.vhi` while GTA VI is set to Korean/English), set `ui_lang=en` in the LAN Web UI (`http://<PS5-IP>:10271/`) or `/data/vicehud/config.ini`.

> ⚠️ **Important Font Rule**: GTA VI loads per-locale glyph subsets based on your active PS5 / GTA VI game language. Always set GTA VI to the same language as your `vicehud.vhi` and `lang.ini` (for example: Korean subtitles → Korean game language; Traditional Chinese → Traditional Chinese game language).

---

## 2. Creating a Zero-Recompile `/data/vicehud/lang.ini`

1. Copy [`lang/en.ini`](../lang/en.ini) and edit the values in UTF-8 using any text editor.
2. Save it to your PS5 at:
   ```text
   /data/vicehud/lang.ini
   ```
3. You can customize:
   - Startup toast & touchpad shortcut hints (`toast_started`, `combo_*`)
   - Channel prefix tags (`tag_police`, `tag_dispatch`, `tag_air`, `tag_radio`, `tag_npc`, `tag_npc_gang`, `tag_npc_officer`, `tag_npc_elderly`, `tag_npc_bartender`, `tag_npc_homeless`, `tag_npc_dancer`, `tag_npc_military`, ...)
   - Tactical police status titles & details (`tac_*`)
   - **Custom tactical trigger keywords (`kw_*`)**: prefix with `+` and separate with `|` to append your language's keywords while keeping built-in English/Chinese triggers intact:
     ```ini
     kw_officer_down=+경관 부상|경찰관 쓰러짐|경관 쓰러짐
     kw_roadblock=+바리케이드|도로 봉쇄|스파이크 스트립
     kw_target_lost=+시야 상실|용의자 놓침|목표 상실
     ```
   - All in-game 4K gamepad menu tabs, labels, descriptions, interactive prompts, and live preview text (`tab_*`, `t0_*`..`t3_*`, `sub_0`..`sub_9`, `val_renderer_*`, `val_lang_*`, `val_pos_*`, `val_story_*`, `val_station_keep`, `toast_*`, `prev_*`).
   - Starting in **v0.13.0**, the Dialogue Subtitles submenu uses `sub_0`..`sub_9` (while `t0_0`..`t0_10` remain backward-compatible for older `lang.ini` files), adds dedicated Level-2 header/footer and single-item reset strings (`ascii_nav`, `sub_hdr_active_prefix`, `menu_sub_footer_std`, `menu_reset_item_toast`), and the 3-state Lyrics Banner adds `val_banner_cutin` / `val_station_keep`. Any non-Chinese `lang.ini` automatically uses its own `prev_*` / English preview strings without injecting hardcoded CJK text.
   - Starting in **v0.14.0**, `lang.ini` also supports `t3_7_label`/`t3_7_desc` (NPC speaker colors), `menu_size_label` / `val_menu_compact` / `val_menu_standard` / `val_menu_large`, and `menu_reset_all_*` / `val_reset_all_*` / `toast_reset_all_*`. Additionally, **locale-aware missing-glyph filtering** (`ScriptLocale`) automatically suppresses out-of-locale scripts (such as Japanese kana or Korean Hangul inside a Chinese game font subset) to prevent `□□□` boxes while preserving native scripts on Japanese/Korean/Cyrillic game locales.
   - Set `wide_menu=1` for Latin/wider scripts (uses `960 / 1040 / 1220 px` across `Compact / Standard / Large`) or `wide_menu=0` for compact CJK scripts (`920 / 1000 / 1160 px`). Set `ascii_nav=1` to use pure-ASCII `<` / `>` / `*` / `o` markers instead of `‹` / `›` / `●` / `○` on locales whose font subset omits those symbols.

Community PRs adding verified templates under `lang/<code >.ini` (e.g., `lang/ko.ini`, `lang/ja.ini`) are very welcome!

---

## 3. Building a Custom-Language `vicehud.vhi`

If you have localized SQLite databases (for example from [GTAVI-LocalizationPlus-Translations](https://github.com/liusihang/GTAVI-LocalizationPlus-Translations) or a community translation pack) plus the base Veyra `2026.12.7` catalog directory (for audio alias tables):

```bash
# Auto-discover all 4 localized SQLites in ./translations-ko/ and tag as Veyra-2026.12.7:ko
# (fails fast if any channel is missing or ambiguous; pass --allow-partial-lang to fall back missing channels to zh-Hans,
#  or --text-column <name> if a custom SQLite contains multiple text columns)
python tools/build_index.py \
  --db /path/to/Veyra-2026.12.7 \
  --lang ko \
  --lang-dir ./translations-ko \
  --output ./vicehud_ko.vhi
```

Or specify individual channel overrides explicitly:

```bash
python tools/build_index.py \
  --db /path/to/Veyra-2026.12.7 \
  --lang ko \
  --override-police ./subtitles.police_unified.ko.sqlite \
  --override-npc    ./subtitles.npc_ambient.ko.sqlite \
  --override-radio  ./subtitles.radio_audio.ko.sqlite \
  --override-music  ./subtitles.music.ko.sqlite \
  --output ./vicehud_ko.vhi
```

Then copy the generated file to PS5 as **`/data/vicehud/vicehud.vhi`** (keeping `vicehud_banks.vhb` unchanged — banks are 100% language-independent!).

---

## 中文简要说明

从 **v0.12.0** 起，ViceHUD Native 内置了 **简体中文 / 繁體中文 / English** 三套完整界面与标签，并支持外置纯文本语言包 `/data/vicehud/lang.ini`（免编译覆盖通道前缀、4K 手柄菜单文字及警务战术触发关键词）：

- `ui_lang=auto`（默认）时：简体 `.vhi` 走简体、繁体 `.vhi` 走繁体，**其他任意外语 `.vhi` 自动回退至内置英文（纯 ASCII，任何游戏语言都不会出现方块 `□□□`）**；若存在 `/data/vicehud/lang.ini` 则自动叠加上面覆盖。
- 网页设置面板（`:10271`）右上角支持实时切换 **简体 / 繁體 / EN**，并在顶部展示当前游戏版本、ASLR 基址、索引标签与 `lang.ini` 加载状态。
- 欢迎海外玩家直接复制 `lang/en.ini` 翻译后放到 `/data/vicehud/lang.ini`，或向仓库 `lang/` 目录提交 PR 共享给社区！
