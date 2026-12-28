# Changelog

All notable changes to **ViceHUD Native** are documented in this file.

> **Database Compatibility**: Releases `v0.5.3` through `v0.12.0` share the `VHUD01LE` / `VHB1` compressed index schema. **`v0.12.0`** introduces **zero database changes** compared to `v0.11.0` (`v1.4.0` `zh-Hans` & `zh-Hant` indexes remain unchanged, and all `1,265,428` cues already store English originals for the new bilingual dialogue mode). Existing `v0.11.0` users only need to replace `ViceHUD-Native.elf`.

---

## [v0.12.0] - 2026-12-28

### Added
- **Full ASLR/PIE Support + PS5 FW 14.42 + Safe Self-Escalation** (fixes Issues [#1](https://github.com/vyouweiyou/ViceHUD-Native/issues/1) & [#2](https://github.com/vyouweiyou/ViceHUD-Native/issues/2); huge thanks to `@abendale89` and `@Savues` for live diagnostic testing!):
  - Converted all three in-process stubs (`ps5/sub_stub.c`, `ps5/card_stub.c`, `ps5/pad_stub.c`) to 100% position-independent `-fPIE` (`gen_card_stub.py` enforces exclusively RIP-relative relocations and zero `.got`/`.plt`/`.rela`).
  - Added runtime `get_eboot_mapbase()` + `relocate_game_profile()` (`ps5/game_profile.h`) to automatically relocate all 44 `eboot.bin` addresses for fPKG/repackaged builds loaded at arbitrary ASLR bases (live-verified on FW `14.22` `PPSA38500` at `0x61fc8000` and FW `14.42` `PPSA01547` at `0x5a8e0000`).
  - Rebuilt payload startup against latest upstream `ps5-payload-sdk` `crt1.o` (adding FW `14.42` support) with safe optional self-escalation when `getuid() != 0`.
- **Full-Channel Bilingual Dialogue Mode (`bilingual_dialogue`, Opt-In, Default `false`)**:
  - Expanded Scaleform GFx protocol to **14 text slots** (`VH_BILINGUAL_SLOT = 12`, `VH_BILINGUAL_SLOT2 = 13`, bumped `VH_STATE_MAGIC` to `VHSTAT08` for seamless live hot-upgrade; `0 B` added to `card_stub.c`, `sizeof(VhMailbox) = 7,960 B <= 8,192 B`).
  - When enabled, replaces the native bottom subtitle bar with a **custom bottom-anchored 4K bilingual bar** (up to **2 simultaneous bilingual lines** honoring `npc_max_lines = 1 / 2`, stacking cleanly **upward** from the bottom baseline using exact Scaleform `measured_h`), while also appending smaller `#CBD5E1` English originals below left police cards and experimental NPC overhead bubbles (with bilingual bounding-box layout & collision checks in `PlacementEngine`).
  - Added customizable **`bilingual_font_scale`** (`0.70x–1.60x`, default `1.00x`) and **`bilingual_bottom_y`** (`1650–2145`, default `2100` near the screen edge to stay clear of native subtitles) in both the 4K gamepad menu (with live bottom preview!) and LAN Web UI.
- **2-Second Story Inter-Line Cooldown (`story_hold` + `Reason::StoryCooldown`)**:
  - Prevents radio DJ and NPC chatter from jumping into brief 0.3–1.2 s gaps between consecutive main-story lines, while keeping `story_cooldown` separate from `story_active` in `PlacementEngine` so NPC lines started during cooldown resume immediately after cooldown ends.
- **Multi-Language Engine (`ViceLang`) + Zero-Recompile `/data/vicehud/lang.ini`**:
  - Added `ps5/vice_lang.h` with built-in **Simplified Chinese (`zh-Hans`)**, **Traditional Chinese (`zh-Hant`, now including the full 4K gamepad menu)**, and **English (`en`, pure-ASCII safe default for any non-Chinese `.vhi` such as `:ko`/`:ja`/`:ru`, with wider 1460 px 4K menu)**.
  - Supports external UTF-8 `/data/vicehud/lang.ini` overrides for every HUD label, 4K menu item/description, tactical alert, and `+kw1|kw2` custom tactical keyword append; added `lang/en.ini`, `lang/zh-Hans.ini`, `lang/zh-Hant.ini` templates and [`docs/MULTILANG.md`](docs/MULTILANG.md).
  - Upgraded LAN Web UI (`ps5/web_settings.h`) with live `简体 / 繁體 / EN` switching, runtime status banner (`/api/status`: build, ASLR mapbase, DB tag, active HUD language, `lang.ini` status), `ui_lang` override, and clearer `npc_min_gain` guidance.
  - Upgraded `tools/build_index.py` with `--lang`, `--lang-dir` auto-discovery (enforcing unique 1-to-1 channel mapping and strict missing-channel checks unless `--allow-partial-lang`), case-insensitive SQLite column resolution, and `--text-column`.

### Fixed & Hardened
- **Strict 447-Byte Scaleform HTML Budgeting (`ps5/gfx_html.h`)**: All 9 GFx HTML builders (bilingual bottom slots, police cards, overhead NPCs, lyrics, song/station banner, tactical pill, and 4K menu header/rows/footer) strictly enforce `<= 447 B` with balanced closing `</font></p>` tags and bidirectional space recycling; eliminated external format-string `snprintf` risk on `menu_more_fmt`.
- **Native Menu & Concurrency Hardening**: Eliminated null-pointer risk on default `MenuItemView` / `MenuRenderState`, added monotonic generation counters (`gen`) to guard 60 Hz `HeadTrackerThread` commits/hides against stale snapshots, unified bottom-subtitle state resets (`clear_bottom_state`) across hot-reload / pause / menu / story transitions, and updated `StationNameCache` to accept all native BMP scripts (including Korean Hangul and Russian Cyrillic).
- **Web HTTP & Atomic Config Persistence (`ps5/web_proto.h`, `ps5/vice_config.h`)**: Implemented full HTTP header + `Content-Length` loop reading (rejecting duplicate `Content-Length`, `Transfer-Encoding`, and oversized payloads), strict typed JSON validation (rejecting `NaN`/`Infinity`, leading-zero integers, malformed values, and partial bodies), atomic `.tmp` write-and-rename config saves serialized under `g_cfg_mtx`, UTF-8 safe `RuntimeStatus` truncation, and aligned Web gain sliders (`step=0.001`) so default `0.016` is never silently altered.

---

## [v0.11.0] - 2026-12-27

### Added
- **Upgraded `v1.4.0` 4-Library Subtitle Databases (`zh-Hans` & `zh-Hant`)**:
  - Updated all 4 subtitle libraries (`police_unified`, `npc_ambient`, `radio_audio`, `music`) from upstream `liusihang/GTAVI-LocalizationPlus-Translations` **`v1.4.0`** (`1,265,428` cues / `1,155,139` tracks, 0 untranslated rows), adding new police, ambient NPC, and radio translations.
  - Added full **Traditional Chinese (`zh-Hant`)** subtitle release bundle (`ViceHUD-Native-v0.11.0-PS5-zh-Hant.zip` & `ViceHUD-DB-v1.4.0-zh-Hant.zip`) tagged `Veyra-2026.12.7:zh-Hant`. `v0.11.0` ELF automatically detects `zh-Hant` indexes at runtime and switches police/radio/NPC tags, tactical alerts (`classify_tactical_event`), and startup toast to Traditional Chinese.
  - Note: Players using the Traditional Chinese subtitle pack should set their PS5 / GTA VI game language to **Traditional Chinese** (and Simplified Chinese for `zh-Hans`) so GTA VI loads the matching CJK glyph subset.
- **Experimental NPC Overhead Subtitles (`npc_placement=hybrid`, Opt-In)**:
  - Added pure read-only world-to-screen overhead subtitle tracking (`core/npc_placement.hpp/.cpp`, `ps5/npc_spatial.h`) supporting both `01.002.001` and `01.003.001` with zero new game hooks. Defaults to **`bar` (`原底栏`)**; players can opt in via the in-game menu (`NPC 与灵敏度 → 路人显示位置 → 智能混合 (头顶·实验性)`) or LAN Web UI.
  - Supports up to **2 simultaneous visible speakers** (Scaleform slots `10` & `11` when `npc_max_lines=2`) with 60 Hz dedicated tracking thread (`~1.6–2.1 ms/frame` measured on PS5), mutual anti-overlap nudge, player-to-NPC trigger distance (`5–15 m`) decoupled from camera-to-NPC perspective scaling (`80%–140%`), and two-stage stabilization (**`HeadGimbal3D`** 3D world-space gimbal + **`ScreenStabilizer1Euro`** 2D adaptive EIS).
  - Out-of-range, off-screen, or unresolvable speakers automatically fall back to the native bottom subtitle bar without dropping lines.
  - Design references: speaker instance verification, spatial tracking concepts, and off-screen fallback design were informed by [LeonidaCue](https://github.com/HuafengWuuuuu/LeonidaCue) (adapted here into a zero-new-hook read-only 60 Hz PS5 tracker with 3D gimbal + 2D 1-Euro EIS).
- **Database Builder & Regression Coverage**:
  - Extended `tools/build_index.py`, `tools/build_banks.py`, and `tests/check_index.py` with `--override-*` and `--tag` flags to compile upstream translation releases directly.
  - Added `tests/test_npc_placement.cpp` (13 spatial/stabilizer/multi-speaker cases) and `zh-Hant` tactical alert tests in `tests/test_config.cpp` (offline CI suite expanded to **18** CTest cases; full local catalog suite **21** cases).

### Fixed
- **Same-Speaker Overhead Subtitle Mid-Sentence Blink**: Widened the active WavePool advancing grace window to `420 ms` and added verified `speaker_cache` probe backoff (`250 ms → 900 ms`) so brief main-thread bursts do not reset an active speaker's overhead slot.

---

## [v0.10.2] - 2026-12-26

### Added
- **Lyrics Behavior During Story Dialogue (`lyrics_hide_on_story`)**: Added a dedicated setting in both the in-game native 4K menu (`滚动歌词 → 剧情对白时歌词`) and LAN Web UI. Defaults to **Keep Visible (`保持显示`)** so lyrics no longer flicker on and off during phone calls or in-car conversations while native bottom subtitles remain strictly yielded to story dialogue; optional **Auto-Hide (`自动避让`)** mode includes a 2.5 s debounce cooldown.
- **Dynamic Shortcut Hint in Startup Toast**: Startup confirmation now displays the currently configured menu trigger (e.g., `ViceHUD Native v0.10.2 已启动 · 触摸板向左滑打开设置`), omitted cleanly when shortcuts are disabled.

### Fixed
- **Missing "Next Line" Lyrics After Switching Radio Stations**: Replaced the unreserved slot lookup in `update_scrolling_lyrics()` with a two-pass reservation-mask virtual pool allocator (`assign_lyric_pool_slots()`), preventing `cur` and `nxt` from colliding on the same free slot during station switches, mid-song tune-ins, or 2-row mode. Covered by 4 new regression cases in `tests/test_config.cpp`.
- **2.5-Second Startup Delay Before Lyrics Appeared**: Tracked the startup toast's subtitle ID in `own_id` so `inspect_sub_mgr()` no longer misclassifies our own toast as a main-story subtitle and stalls the WavePool/lyrics loop on launch; also avoided waiting 20 s for an unused `/data/leonida` directory on `01.003.001`.
- **Passenger-Seat Audio Ducking Dropouts**: Lowered passenger radio lane gain threshold to `0.015` and kept the locked station active while present in `RadioMgr + 0x980` so phone-call audio ducking does not cut out passenger lyrics.
- **Clearer 3-Row / 2-Row Menu Label**: Renamed the toggle label from `显示上一句` to **`歌词排数模式`** (`三排 (含上一句)` / `双排 (当前+下一句)`) in both the native menu and Web UI (preserving `lyrics_show_prev` config compatibility).

---

## [v0.10.1] - 2026-12-26

### Added
- **Experimental Multi-Region SKU Auto-Detection**: Removed the hardcoded `PPSA38500` Title ID check in `find_gta6_pid()`. The payload now scans PS5 `PPSA*` `eboot.bin` processes and verifies the read-only `PLAYER_PED_ID` code signature via `detect_game_profile()`, adding experimental support for `PPSA01547` and other same-layout regional GTA VI packages (while silently skipping unrelated games and refusing unsupported builds).
- **Independent NPC Subtitle Off Toggle**: Extended `npc_max_lines` to `0 (Off) / 1 (Recommended) / 2` across the in-game native 4K gamepad menu, LAN Web UI, and `/data/vicehud/config.ini` (also honors community `npc_enabled=0`). Disabling NPC lines preserves the configured `npc_min_gain` threshold and never blocks police or radio DJ subtitles.

### Fixed
- Fixed a Web UI JavaScript fallback (`c.npc_max_lines || 1`) that prevented `0` from rendering as selected after saving.

---

## [v0.10.0] - 2026-12-26

### Added
- **In-Game Pure-Offline Native 4K Gamepad Settings Menu**: Added `pad_stub.c` (184 B `scePadReadState` hook with 30-frame / ~0.5 s anti-lockout watchdog) and `native_menu.h`.
  - Default trigger: single-finger **Left swipe on DualSense touchpad** (configurable to Right / Up / Down swipe, `L1+R1+Down`, or Off).
  - 4 tabs (`通用 / 滚动歌词 / 警务面板 / NPC与灵敏度`) with live left police card + right scrolling lyrics previews, proportional scrollbar, dimmed next-row scroll peek, and input leak suppression while open.
  - Hot-syncs seamlessly with `/data/vicehud/config.ini` and the LAN Web Settings UI.

### Fixed
- **Passenger-Seat Radio & Lyrics**: Replaced the invalid vehicle pointer dereference with `RadioMgr + 0x980` active streaming slot + `MixerSnapshot` lane gain resolution plus 1.5 s hysteresis, fixing missing lyrics/DJ commentary and intermittent fade-out flicker when riding in the passenger seat while an AI partner drives.

---

## [v0.9.0] - 2026-12-25

### Added
- **Single-ELF Dual-Build Support**: Auto-detects both GTA VI **`01.002.001`** and **`01.003.001`** at runtime via read-only signature probing (`game_profile.h`).
- **Built-in LAN Web Settings UI (`:10271`)**: Zero-dependency HTTP control panel with real-time hot-reload, proportional font/card scaling (`0.80x–2.50x`), one-click reset, and safe shutdown.
- **Public MIT Open-Source Release** on GitHub.

### Fixed
- Fixed missing radio DJ banter, talkshow, and commercial subtitles after songs end (e.g., VCRR).
- Improved scrolling lyrics viewport, next-line readability, and added toggle for previous-line display.
- Improved noisy-crowd NPC arbitration (active-speaker lock & dwell hysteresis) and fixed occasional trailing-character clipping on bottom subtitles / startup toast.
- Improved LeonidaLoader startup coexistence gating and added audio-pause freeze protection.

---

## [v0.7.1] - 2026-12-21

### Added
- **Continuous Scrolling Bilingual Lyrics**: Smooth `EaseOutCubic` time-driven animation (30/40/60 FPS compatible) with `scrollRect` viewport clipping and 5-slot virtual recycling.
- **Song & Native Station Banner**: Fade-in display of song title, artist, and localized in-game radio station name (stripping RAGE GXT2 inline tags).
- **Dual-Mode Tactical Police Panel**: Tactical mode (slide-in, push-down, fade-out, severity-coded status bar, target-lost breathing alert) alongside Basic smoke-strip mode.
- **Local Configuration Persistence**: Auto-generates `/data/vicehud/config.ini`.

### Fixed
- Fixed missing subtitles on select talk-radio shows and premature lyrics fade-out during short vocal pauses.

---

## [v0.5.3] - 2026-12-19

### Added
- Initial standalone offline PS5 payload (`ViceHUD-Native.elf`) with 4-library compressed index (`1,262,119` cues), native 4K Scaleform/GFx police strips, right-side bilingual lyrics, and native bottom subtitle bar integration with automatic story-subtitle avoidance.
