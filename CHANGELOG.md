# Changelog

All notable changes to **ViceHUD Native** are documented in this file.

> **Database Compatibility**: Releases `v0.5.3` through `v0.14.0` share the `VHUD01LE` / `VHB1` compressed index schema. **`v0.14.0`** ships alongside the updated **`v1.5.0`** 4-library databases (`830` songs, `1,266,723` cues; `zh-Hans` & `zh-Hant`), while staying 100% backward-compatible with existing `v1.4.0` databases. Existing users can upgrade `ViceHUD-Native.elf` directly or also replace `vicehud.vhi` for the new songs; legacy `config.ini` files migrate automatically on load.

---

## [v0.14.0] - 2027-01-01

> **Community Attribution**:
> - **[@Savues](https://github.com/Savues)** (Issue [#6](https://github.com/vyouweiyou/ViceHUD-Native/issues/6)): reported Japanese kana lyrics rendering as missing-glyph tofu boxes (`□□□`) in GTA VI's Chinese `$font0` font subset on PS5, providing clear on-device screenshots and root-cause verification.
> - **[GTAVI-LocalizationPlus-Translations v1.5.0](https://github.com/liusihang/GTAVI-LocalizationPlus-Translations)** (upstream dataset maintainers & community translators): expanded music lyric coverage to **830 songs (`36,213` cues, `+1,295` cues vs `v1.4.0`)** in both Simplified (`zh-Hans`) and Traditional (`zh-Hant`) Chinese.

### Added
- **Unified `v1.5.0` 4-Library Subtitle Database (`830` Songs, `1,266,723` Cues) & Flexible Index Tag Support**:
  - Rebuilt both Simplified Chinese (`ViceHUD-DB-v1.5.0-zh-Hans.zip`) and Traditional Chinese (`ViceHUD-DB-v1.5.0-zh-Hant.zip`) compressed indexes from upstream `GTAVI-LocalizationPlus-Translations v1.5.0` (`830` songs / `36,213` lyric cues, `0` untranslated rows; `vicehud_banks.vhb` unchanged; still backward-compatible with `v0.11.0–v0.13.0` ELFs).
  - Relaxed `VHUD01LE` tag validation in `core/index.cpp` & `tools/build_index.py` to accept any non-empty UTF-8 tag `<= 128 B` (since header magic + CRC32 already guarantee integrity), cleanly supporting both legacy `Veyra-2026.12.7*` indexes and clean custom/community tags such as `ViceHUD-DB:v1.5.0:<lang>`.
  - Hardened `tools/build_index.py` to safely clamp tiny `<= 50 ms` upstream timestamp rounding overlaps while keeping hard errors on real inversions or overlaps `> 50 ms`.
- **Locale-Aware Missing-Glyph Protection (fixes [#6](https://github.com/vyouweiyou/ViceHUD-Native/issues/6))**:
  - Added `ScriptLocale` (`Chinese` / `Japanese` / `Korean` / `Cyrillic` / `Latin`) and locale-aware `is_scaleform_safe_text(text, locale)` in `ps5/gfx_html.h`, wired across scrolling lyrics, dialogue bar, police cards, and overhead NPC bubbles (`ps5/main.cpp`, `ps5/dialogue_policy.h`, `ps5/dialogue_bar.h`).
  - Under Chinese game locales (`zh-Hans` / `zh-Hant`), non-Chinese secondary scripts such as Japanese Hiragana/Katakana (`U+3040–U+30FF`, `U+31F0–U+31FF`, `U+FF65–U+FF9F`) and Korean Hangul are cleanly suppressed rather than rendering as tofu boxes (`□□□`), while full Japanese/Korean/Cyrillic game locales keep their native scripts intact. In **Original Only** mode, unsafe non-locale originals automatically fall back to the translated text (and skip cleanly if no renderable text exists); legal original-only cues with empty translations continue to schedule normally across all 3 language modes.
- **NPC Multi-Speaker Tag Colors (`npc_speaker_colors`, Default `true`) & Context-Inferred High-Confidence Role Labels (`ps5/npc_roles.h`)**:
  - Added `ps5/npc_speaker_style.h` (`NpcSpeakerColorAssigner`, 8-second sticky 2-slot LRU with post-routing pairwise conflict prevention so 3+ simultaneous NPCs never assign identical colors to visible overhead/bar pairs) using binary-verified GTA VI native colors (`COLOR_GREEN` `#86EFAC` & `COLOR_PINK` `#F9A8D4`, verified in both `01.002.001` and `01.003.001` `eboot.bin`).
  - Added offline-generated `ps5/npc_roles.h` (`tools/gen_npc_roles.py`, `0` stub/`.vhi`/`.vhb` changes) mapping **`285 / 622`** high-confidence NPC voice banks (`10,872` clips, inferred offline from voice-bank speech contexts with non-overlapping heuristic rules) to 7 localized speaker labels — **Gang Member (`160`)**, **Officer (`51`)**, **Elderly (`17`)**, **Bartender (`16`)**, **Homeless (`16`)**, **Dancer (`15`)**, and **Military Guard (`10`)** — across `zh-Hans`, `zh-Hant`, `en`, and `/data/vicehud/lang.ini` (`tag_npc_*`). Generic or mixed-context pedestrian banks conservatively retain `路人` / `NPC`, legacy third-party `lang.ini` packs defining only `tag_npc` cleanly fall back to their custom `tag_npc`, and occasional misidentification remains possible when the game reuses a voice bank across ped archetypes.
  - Dual-line subtitle length protection now measures visual display cells (excluding color markup and role tags) separately from the native `480 B` wire cap so longer NPC role labels never prematurely drop valid second lines.
  - Single-speaker NPC chatter keeps the classic green tag; when two NPCs speak simultaneously or alternate within 8 seconds, the second speaker is highlighted in soft rose-pink (`~HC_0x561646e4~` on native bar, `#F9A8D4` on standalone 4K bar, plus pure-ASCII `| ` colored accent markers on dual simultaneous overhead bubbles). Toggleable in both the 4K gamepad menu (`NPC & Sensitivity`) and LAN Web UI (`:10271`).
- **4K Menu UI/UX Redesign (`VHMBOX08` / `VHSTAT10`, 16 Rects) & 3 Upscaled TV Display Sizes (`menu_size`)**:
  - Expanded Scaleform protocol to **`VHMBOX08` / `VHSTAT10`** (`17` text slots, `16` rect slots, `sizeof(VhMailbox) = 13,216 B <= 0x3800`, **`0 B` code growth** on `01.002.001` `4,823/4,832 B`!), with bounded `applied_rev` handshake hot-upgrade support from `VHMBOX06` (`v0.12.x`) and `VHMBOX07` (`v0.13.0`).
  - Added **full-row focus highlight plate (`#17424B`, rect `12`)** + **6 px left cyan accent bar (`#56E1D4`, rect `13`)**, header bottom divider (`rect 14`), layered scrollbar track (`rect 6`) + proportional thumb (`rect 15`), and clean color-coded boolean switches (removing `●`/`○` prefixes that GTA VI's Chinese font mapped to `VI` / missing-glyph boxes).
  - Hardened live Scaleform line-height self-calibration (`MenuLineHeightCalibrator`) with wrap rejection, cluster consistency, probe recovery, and bounded cross-frame pending waits, plus explicit outer-font sizing (`<font face="$font0" size="...">` + `<br/> <br/>`) so the inter-row gap and focus highlight plate stay dead-center across all three display sizes.
  - Added **`menu_size`** (`compact` `1000/1040 px 30/28 pt` / `standard` [default] `1160/1220 px 36/33 pt` / `large` [4K living-room TV] `1480/1580 px 48/44 pt`) in both the General tab and LAN Web UI.
  - Added an explicit **2-step confirmed `Reset All Defaults`** action row on the General tab (standalone `Cross` twice within 4 seconds; any combo/directional/`L1`/`R1`/`Circle` button cancels without closing the menu, and resetting immediately resyncs active language & script locale), while preserving **`Triangle` strictly as single-item default restore** and blocking `L1/R1` combo-key bleed onto the newly selected tab.
- **Directional Avoidance Hysteresis, Smooth `EaseOutCubic` Animations & Clean Menu Exit**:
  - Added `MenuAvoidanceState` (`160 px` directional hysteresis) to `compute_menu_card_geometry()`, eliminating the `v0.13.0` known issue where dragging `police_x` across `1166 → 1186` at `2.5x` police scale flipped the menu from right to left.
  - Added pure transition planner (`plan_menu_frame_animation()`) driving hardware-rate `EaseOutCubic` animations: **95 ms** smooth focus-plate vertical glide across same-page cursor movement and subtle **110 ms** `±18 px` slide + `0.72 → 1.0` fade on tab/submenu switches — immediately aborting in-flight glides and snapping (`0 ms`) when **`Reduced Motion`** is enabled.
  - Enforced race-free `master_visible` ordering in `flush_mailbox_payload()` (writing `master_visible = 0` first when hiding, and writing all rect/text slots first and `master_visible = 1` strictly last when showing) plus confirmed `hide_all()`, complete rect ownership preservation (`rects 8..11`), and pre-enable cleared-mailbox flush in `exit_menu_mode()` — eliminating the 1-frame menu flash and stuck police/bottom-bar black backdrops when closing the menu during active subtitles.

### Testing & Verification
- **Desktop Automated Tests**: **23/23** full MSVC `/W4` Release CTest suites passed (default CI offline 20 suites + local `v1.5.0` catalog & custom-tag verification 3 suites, covering `3,528` lyric, `2,688` vertical, and `3,600` horizontal collision sweeps plus all R1–R5 & PS5 live-fix regressions) and **4/4** Clang `23.1.8` `-Wall -Wextra -Werror -fsanitize=undefined` suites passed with **0 warnings / 0 UB**.
- **PS5 Hardware Verification (`01.003.001`)**: Verified on-device cold start with `v1.5.0` `zh-Hans` index, live menu open/close during active subtitles (zero flash, zero backdrop residue), clean bool switches (no `VI`/`□`), and centered focus-plate alignment across all three menu display sizes (`Compact` / `Standard` / `Large`).

---

## [v0.13.0] - 2026-12-29

> **Community Attribution**:
> - **[@Savues](https://github.com/Savues)** (PR [#3](https://github.com/vyouweiyou/ViceHUD-Native/pull/3), Issue [#4](https://github.com/vyouweiyou/ViceHUD-Native/issues/4), PS5 FW 14.42 hardware testing):
>   - **Directly adopted (`cherry-pick`, original author preserved)**: dead-PID session exit fix (`c5f17f81` / `12d7e09c` → commit `9452426`).
>   - **Refactored & absorbed into the unified `v0.13.0` architecture**: standalone bar backdrop (`ed2ecb19`), entrance animation & tight backdrop (`3404aa88`), `bilingual_line_gap` with default `12` (`e89a0efd`), `VHMBOX07`/`VHSTAT09` protocol expansion, `01.002.001` `VH_STUB_LEGACY_HUG` split, 10-row menu & live tactical/dialogue previews, `lyrics_station_keep` Always-On song banner (`b429a734`), review follow-ups (`c185b487`), `VHMBOX06` hot-upgrade compatibility (`382d5d80`), and Always-On banner re-display after fade-out (`e9bb4925`).
>   - **Issue reporting & hardware verification**: Issue [#4](https://github.com/vyouweiyou/ViceHUD-Native/issues/4) large-scale lyric clipping screenshots/measurements/triage and FW 14.42 verification.
> - **[@abendale89](https://github.com/abendale89)** (Issue [#5](https://github.com/vyouweiyou/ViceHUD-Native/issues/5)):
>   - **Feature design & player use case**: top-positioned standalone Radio/NPC subtitle bar below the compass (including single-language mode) and Independent display during main-story dialogue.

### Added
- **Unified Standalone 4K Dialogue Subtitle Bar (resolves [#5](https://github.com/vyouweiyou/ViceHUD-Native/issues/5))**:
  - Decoupled Radio / NPC / field-officer dialogue rendering into four clean, orthogonal settings (supported in both the native 4K gamepad menu and LAN Web UI `:10271`):
    - **`dialogue_renderer`** (`native` / `custom`): choose between GTA VI's native bottom bar and ViceHUD's standalone 4K Scaleform bar (single-language or bilingual!).
    - **`dialogue_lang_mode`** (`translated` / `original` / `bilingual`): display translation only, original English only (falling back to translation only when original is missing), or bilingual (automatically uses standalone 4K bar; also applies to police radio cards and experimental NPC overhead bubbles).
    - **`dialogue_pos_preset`** (`bottom` / `top` / `custom`) + **`dialogue_bar_y`** (`120–2145`): move the standalone bar to **Top (below compass, `Y=150`, `X=840`, `W=2160`, downward stacking)**, keep **Bottom (`Y=2100`, `X=600`, `W=2640`, upward stacking)**, or pick any **Custom Y** (`<1080` top-anchored downward, `>=1080` bottom-anchored upward).
    - **`dialogue_story_policy`** (`yield` / `independent`): **Yield (default)** hides dialogue during main-story subtitles + 2 s cooldown; **Independent** keeps Radio/NPC dialogue visible on the standalone bar while main-story subtitles play at the bottom (overhead NPC bubbles hide during story and fall back cleanly to the standalone bar without dropping lines).
  - Added standalone bar appearance tuning: **`bilingual_line_gap`** (`0–25 px`, default `12`, single-scaled by `bilingual_font_scale`), **`bilingual_bg`** / **`bilingual_bg_alpha`** (`0–0.85`, centered tight backdrop on `01.003.001+`; explicitly disabled with explanation on `01.002.001` due to its `4,832 B` cave ceiling), and **`bilingual_anim`** (default on; direction-aware subtle slide-in + measure-before-reveal with 250 ms timeout fallback, stale `measured_seq` rejection, and layout-key validated preview height caching).
  - Added order-independent legacy `config.ini` migration (`bilingual_dialogue=1/0`, `bilingual_bottom_y`) and atomic partial-update JSON support; invalid values (including unimplemented `dialogue_story_policy="auto"`) are strictly rejected without mutating active settings.
- **Centered 10-Row 4K Settings Menu, Dedicated Level-2 Navigation & Module-Focused Live Previews (integrating PR [#3](https://github.com/vyouweiyou/ViceHUD-Native/pull/3))**:
  - Upgraded GFx protocol to **`VHMBOX07` / `VHSTAT09`** (`17` text slots, `12` rect slots, `640 B` HTML capacity, `sizeof(VhMailbox) = 13,024 B <= 0x3800`, `VhPadMailbox` moved to `+0x3800`).
  - Menu rows now occupy dedicated slots `{1, 2, 11, 15, 16}` (up to 10 visible rows without scrolling on Lyrics and Dialogue Submenu), eliminating any collision with dialogue preview slots `12..13`.
  - **Stable Screen-Centered Menu (`(1920, 1080)`) & Edited-Module Preview Preservation**: All four top-level tabs and the Dialogue Submenu stay stably centered with fixed width (`1000 px` CJK / `1040 px` wide) — toggling lyrics, scaling police cards, or saving a mid-screen Custom `Y` never permanently pushes Level-1 tabs off center. When adjusting the currently edited module (Lyrics `X`/`Y`/scale, Police `X`/`Y`/scale, or Dialogue Submenu Custom `Y`), unrelated previews degrade first and the menu applies minimal temporary avoidance so the edited module remains continuously visible, restoring exact `(1920, 1080)` centering as soon as the adjustment context ends without modifying user settings.
  - **Dedicated Level-2 Submenu Header & Safe Gamepad Input**: Entering **Dialogue Subtitles (`›`)** hides all four Level-1 tabs and repeated brand/version text, switching slot 10 to a clean breadcrumb header (`‹ General / Dialogue Subtitles   1/10`) with live active-mode summary and pure ASCII fallback (`<`/`>`), context-accurate footer hints (omitting `L1/R1` and inactive `[Square]` prompts), edge-triggered anti-misfire release gating on submenu entry/exit, cursor restoration on `Circle`, and **exclusive single-item default restore on `Triangle`** (resetting only the active item with legal linked invariants, clearing held directional repeat / same-frame `CROSS`, requiring key release before resuming adjustments, and avoiding misleading toasts on non-adjustable rows).
  - **Refined Visuals, Dynamic Player-Facing Descriptions & Module-Focused Previews**: Adopted a cohesive dark-slate/cyan focus palette (`#0C1520` / `#14202E` / `#56E1D4` / `#78FFF0`) with uniform row font sizes (zero cursor-movement jitter), semantic tone coloring (`Success` / `Warning` / `Error`), value-aware descriptions across `zh-Hans` / `zh-Hant` / `en` (preserving external `lang.ini` overrides), live cycling **Tactical Status Pill preview** (slot `14`, rects `10..11`), and page-aware preview priorities (Dialogue Submenu hides police/lyrics; Lyrics/Police tabs hide dialogue preview).
- **3-State Song / Station Banner**:
  - Extended Lyrics Banner (`lyrics_banner` + `lyrics_station_keep`) into **Off / Cut-in (default) / Always** (`lyrics_banner=0` automatically clears `lyrics_station_keep`), including immediate banner re-display when switching to **Always On** after a cut-in banner has already faded out (`e9bb4925`) while preserving active interlude banners across hot-reloads.
- **Safe V6→V7 Hot-Upgrade Recovery (`ps5/stub_recovery.h`)**:
  - Enforced `PadBridge::install()` before `PoliceCardBridge::install()`, safely migrating any residual `v0.12.x` (`+0x2000`) pad hook off `+0x2000` before `VHMBOX07` writes, and refusing destructive writes with a clear status warning if hook state cannot be confirmed.

### Fixed & Hardened
- **Game Exit / Dead-PID Session Handling (cherry-picked from `@Savues` `c5f17f81` in PR [#3](https://github.com/vyouweiyou/ViceHUD-Native/pull/3) and hardened)**:
  - Added strictly sequenced `probe_process_confirmed_gone()` (`kill(pid, 0)` + `ESRCH`-confirmed exit across main loop, `HeadTrackerThread`, and `PoliceCardBridge::install()`) plus a 3-consecutive-failure memory-read guard (`evaluate_mem_liveness`).
- **Deterministic Subtitle Identity, Strict Weak Ordering & Preview Cache Invalidation**:
  - Unified scheduler dedup, sticky ordering, subset checks, and dwell gating around full bilingual display identity (`make_dialogue_display_key`); replaced epsilon gain comparisons with strict-weak-ordered `compare_gain_desc()` handling `NaN`/`±Inf`; enforced full `DialogueHeightCacheKey` + estimate-conflict validation on historical preview height reuse.
- **Preserved v0.12.1 Issue #4 Lyric Fixes & Expanded Regression Coverage**:
  - Kept 100% of `v0.12.1`'s `640/600/0.0f` Scaleform measurement contract, `compute_clip_height()`, adaptive degradation solver, and metric-preserving incremental mailbox flush across all 17 text slots.
  - Expanded offline desktop CTest (**20** suites, including `3,528`-case lyric sweep, `2,688`-case vertical menu collision sweep, `3,600`-case horizontal centered-menu & edited-module collision sweep, `720`-permutation strict weak ordering, height-cache invalidation, Level-2 navigation, cross-page centering restoration, exclusive Triangle reset & input safety, and banner reload tests — verified clean under both MSVC `/W4` Release and Clang `23.1.8` `-Wall -Wextra -Werror -fsanitize=undefined`).

### Known Limitations
- **Standalone Bar Backdrop (`01.002.001`)**: `bilingual_bg` is supported on `01.003.001` only (`01.002.001` stays within its `4,832 B` stub ceiling and displays a clear unsupported notice).
- **Non-Blocking Menu Avoidance Flip (`2.5x` Police Scale)**: At extreme `police_font_scale = 2.5x`, dragging `police_x` across `1166 → 1186` can flip the menu's temporary avoidance side from right to left (real config unaffected; directional hysteresis is planned for `v0.14.0`).

---

## [v0.12.1] - 2026-12-29

### Fixed
- **Large-Scale & Wrapped Scrolling Lyrics Clipping (fixes [#4](https://github.com/vyouweiyou/ViceHUD-Native/issues/4); special thanks to `@Savues` for the detailed screenshots, pixel measurements, and root-cause triage!)**:
  - Extracted standalone header-only layout, reflow-application, adaptive degradation, and metric-preserving mailbox flush engine in `ps5/lyric_layout.h`, backed by **3,528** exhaustive layout/reflow/vocal-gap transitions plus targeted regression cases in `tests/test_lyric_layout.cpp` (expanding desktop CTest to **19** suites).
  - Unified `lyric_clip` viewport height (`compute_clip_height()`) across `install()`, `on_config_reloaded()`, and `render_menu_frame()` so fresh sessions immediately scale the lyric clip box smoothly from `620 px` (`<= 1.0x`) up to `1,240 px` (`2.0x–2.5x`) bounded by `lyrics_y`, preserving exact `1.0x–1.4x` visuals while eliminating startup clipping at `2.0x`.
  - Implemented word-wrap-aware bilingual height estimation (`estimate_lyric_block_height()`) and strict **adaptive vertical degradation (`Current > Next > Previous`)** with independent top/bottom budgets, rock-steady Current anchor during normal playback, extreme Current-only fallback (lift → drop secondary line → step down scale to `0.40x` → UTF-8 safe truncation), and overlap-free inter-line vocal-gap handling (`has_prev && !has_cur && has_nxt`).
  - Raised `card_stub.c` `set_text_html()` measurement box/cap from `420/400 px` to `640/600 px`, unified valid measurement range to `(8, 600) px` across stub and payload, replaced the `32 px` measurement-failure fallback in `s->measured_h` with an explicit `0.0f` failure sentinel (preserving `640 px` TextField height on failure and `32 px` internal `VH_TF_HUG_STRIP` fallback), and ensured every valid measurement participates in geometric safety checks (`adopt_lyric_measurement()` + `apply_lyric_reflow_state()`) without bypassing clipping/overlap correction.
  - Replaced whole-struct `shadow_mb_` overwrites with failure-safe incremental payload-slice writes (`flush_mailbox_payload()`), skipping stub-owned `measured_seq`/`measured_w`/`measured_h` fields without changing the `VHMBOX06` binary ABI.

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
