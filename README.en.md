# ViceHUD Native

<p align="center">
  <b>100% Offline On-Device PS5 Supplementary Chinese Subtitles &amp; Native 4K Scaleform/GFx HUD for GTA VI (C++20)</b>
</p>

<p align="center">
  <a href="README.md">简体中文</a> | <b>English</b> ·
  <a href="https://github.com/vyouweiyou/ViceHUD-Native/releases">Releases</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="docs/MULTILANG.md">Multi-Language Guide</a> ·
  <a href="https://github.com/vyouweiyou/ViceHUD-TV">Unmodified PS5 Android TV Edition (ViceHUD-TV)</a>
</p>

![ViceHUD Native v0.14.0 In-Game 4K Settings Menu & Full HUD Preview](docs/images/vicehud-native-v0140-settings.jpg)
*Real PS5 4K capture: centered offline 4K gamepad settings menu (full-row focus highlight plate, 3 display size presets, DualSense touchpad left-swipe) with live previews of the left tactical police scanner card, right bilingual scrolling lyrics, and bottom standalone 4K dialogue bar.*

![ViceHUD Native v0.12.0 Experimental Overhead Bilingual NPC Subtitles](docs/images/vicehud-native-v0120-overhead-npc.jpg)
*Real PS5 4K capture: experimental overhead bilingual NPC subtitles (tracking two nearby speakers simultaneously with overlap avoidance) alongside the bottom custom 4K bilingual radio subtitle bar.*

---

## Overview

**ViceHUD Native** runs entirely on a jailbroken PS5 as a standalone payload (`ViceHUD-Native.elf`). Instead of audio fingerprinting, it reads live GTA VI audio-engine playback events and clocks directly from game memory and renders **`1,266,723` supplementary cues** (**830 songs**, police radio, ambient NPCs, and radio DJ/talk) natively on the 4K Scaleform/GFx stage (available in both **Simplified Chinese `zh-Hans`** and **Traditional Chinese `zh-Hant`**):

- **100% Offline On-Device**: No PC, no capture card, no internet, works on any standard TV/monitor with zero impact on HDR or VRR.
- **Full ASLR/PIE & FW 14.42 Support**: All in-process stubs are compiled 100% position-independent (`-fPIE`) with runtime `eboot.bin` base relocation and safe self-escalation, verified across **PS5 FW 14.22–14.42**, **`PPSA38500` & `PPSA01547`**, and ASLR-relocated fPKGs.
- **~69 MB Total Footprint**: Event-driven lookup against a compact compressed index (`vicehud.vhi` + `vicehud_banks.vhb`), eliminating multi-gigabyte audio fingerprint databases.
- **Multi-Language Engine (`ViceLang`) + Unified Standalone 4K Dialogue Bar**: Built-in **Simplified Chinese / Traditional Chinese / English** UI & tags (any non-Chinese `.vhi` safely defaults to pure-ASCII English to avoid missing-glyph boxes), plus zero-recompile `/data/vicehud/lang.ini` overrides (see [docs/MULTILANG.md](docs/MULTILANG.md)). Radio, NPC, and field-officer dialogue can use either GTA VI's **Native Bar** or ViceHUD's **Standalone 4K Bar** (`Translation Only`, `Original Only`, or `Bilingual`), placed at **Bottom**, **Top (Below Compass)**, or **Custom Y (`120–2145`)**, with **Story Priority** or **Independent** coexistence, line spacing (default `12`), entrance animation, and optional dark backdrop (`01.003.001`).
- **Redesigned 4K Offline Gamepad Menu (3 Sizes, Focus Highlight & Smooth Animations) + NPC Roles & Multi-Speaker Colors**: Swipe **left on the DualSense touchpad** in-game to open a stably centered 10-row menu with **Compact / Standard / Large (4K TV)** size presets, full-row focus highlight plate + left cyan bar, smooth `EaseOutCubic` cursor glide & page transitions (respecting `Reduced Motion`), a dedicated **Dialogue Subtitles** Level-2 page, temporary menu avoidance with **directional hysteresis**, **single-item default restore on `Triangle`** plus a **2-step confirmed Reset All Defaults** row, **multi-speaker NPC tag colors** (green & rose-pink) + **high-confidence NPC speaker role labels inferred offline from voice-bank contexts** (Gang Member, Officer, Elderly, Bartender, Homeless, Dancer, Military Guard; customizable via `lang.ini`, with occasional misidentification possible if the game reuses a voice bank across ped types), and **locale-aware missing-glyph protection** (preventing Japanese kana tofu boxes under Chinese game locales). An optional multi-language LAN Web UI (`:10271`) is also built in.
- **Experimental NPC Overhead Subtitles (Opt-In)**: Optional hybrid mode (`npc_placement=hybrid`, off by default) projects up to 2 nearby visible speakers above their heads via a read-only 60 Hz tracking thread with 3D world-space gimbal + 2D adaptive EIS stabilization.

> 💡 **Using an unmodified (non-jailbroken) PS5?** Check out the sibling project [**ViceHUD-TV**](https://github.com/vyouweiyou/ViceHUD-TV) for Android smart monitors using HDMI PCM audio capture.

---

## Quick Start (Players)

### 1. Choose Your Download from [Releases](https://github.com/vyouweiyou/ViceHUD-Native/releases)

Plugin ELF versions and subtitle database versions are managed independently:

| Scenario | Recommended File | Size | Notes |
| :--- | :--- | :--- | :--- |
| **First-time install (Simplified Chinese)** | `ViceHUD-Native-v0.14.0-PS5.zip` | ~69 MB | Full bundle: ELF + `v1.5.0` `zh-Hans` index (830 songs) + `lang/` templates + guide |
| **First-time install (Traditional Chinese)** | `ViceHUD-Native-v0.14.0-PS5-zh-Hant.zip` | ~69 MB | Full bundle: ELF + `v1.5.0` `zh-Hant` index (830 songs) + `lang/` templates + guide |
| **Upgrade ELF only** | `ViceHUD-Native.elf` | ~2.1 MB | **Drop-in ELF upgrade** — works with existing `v1.4.0` DBs too (`config.ini` migrates automatically) |
| **Upgrade `v1.5.0` database only** | `ViceHUD-DB-v1.5.0-zh-Hans.zip` / `ViceHUD-DB-v1.5.0-zh-Hant.zip` | ~67 MB | Standalone `v1.5.0` 4-library index (830 songs / `36,213` lyric cues; replace `vicehud.vhi` only) |

> ⚠️ **Game Language Matching Note**: GTA VI loads locale-specific CJK glyph subsets based on the active game language. When using the **Traditional Chinese (`zh-Hant`)** subtitle pack, please also set your PS5 / GTA VI game language to **Traditional Chinese** (and Simplified Chinese for `zh-Hans`) to avoid missing glyphs.
>
> ⚠️ **Retail Digital (non-fPKG) Not Supported**: Verified compatibility is currently **limited to repacked (fPKG) builds only**. **Retail digital (non-fPKG) builds are unverified and unsupported** — user reports indicate loading the plugin on a retail digital copy can cause a hard console freeze (see [Issue #8](https://github.com/vyouweiyou/ViceHUD-Native/issues/8)). Retail digital users should avoid using the plugin for now.

### 2. Install & Run

1. **Copy the subtitle index to PS5 internal storage (first install or DB upgrade)**:
   (Both Simplified and Traditional packages use the exact same filename `vicehud.vhi` on PS5)
   ```text
   /data/vicehud/vicehud.vhi
   /data/vicehud/vicehud_banks.vhb
   ```
2. **Load `ViceHUD-Native.elf`** via your preferred PS5 payload loader after entering GTA VI. A bottom toast **`ViceHUD Native v0.14.0 Active · Touchpad Left Swipe to open settings`** (localized automatically for Simplified/Traditional Chinese or custom `/data/vicehud/lang.ini`) confirms it is active.
3. **Configure in-game**:
   - **Offline Gamepad Menu**: Single-finger **left swipe on the DualSense touchpad** opens the stably centered 4K menu (`L1/R1` switch tabs, `D-Pad` navigate/adjust, **`Triangle` restores only the currently selected item to default**, `Circle` or left swipe to save & close). Under **General**, choose **Menu Display Size** (`Compact` / `Standard` / `Large`) or use the 2-step confirmed **Reset All Defaults** row (`Cross` twice).
   - **Dialogue Subtitles Submenu & Top Single-Language Mode**: Under **General**, select **Dialogue Subtitles ›** (`Cross` or `Right`) to open the dedicated Level-2 page (`Circle` returns to General without closing the menu). To move **single-language** Radio/NPC subtitles away from bottom story subtitles: switch **Display Mode** to **Standalone Bar** (or press `Square` directly), keep **Dialogue Language** on **Translation Only** (or pick **Bilingual / Original Only**), set **Bar Position** to **Top (Below Compass)**, and optionally set **During Story** to **Independent**. You can also fine-tune scale, Custom Y (`120–2145`), line gap (default `12`), entrance animation, and dark backdrop (`01.003.001`).
   - **Lyrics Banner & Live Preview Avoidance**: Under **Lyrics**, choose **Song Info Banner** (`Off / On Song Change / Always On`). While adjusting Lyrics or Police position/scale, the menu temporarily moves aside if needed so the edited module remains visible, then returns to center automatically.
   - **Optional LAN Web UI**: Open `http://<PS5-LAN-IP>:10271/` from any phone or PC on the same network (live `简体 / 繁體 / EN` toggle + runtime version/DB/language status banner); changes hot-reload immediately and stay synced with `/data/vicehud/config.ini`.
   - **NPC Pickup Sensitivity Tip**: Default `npc_min_gain = 0.045` favors nearby clear conversations to keep busy streets readable. Lower `npc_min_gain` (e.g., `0.015–0.025`) in the menu or Web UI to pick up more distant ambient pedestrians.
   - **Clean Unload**: Click **Safe Exit** in the Web UI or create an empty file `/data/vicehud/stop` to remove hooks and exit within 1 second.

---

## Compatibility Matrix

| Game / Title ID | Build | Status | Notes |
| :--- | :--- | :--- | :--- |
| GTA VI `PPSA38500` (Repacked / fPKG) | `01.002.001` | ✅ Live-verified | Full support |
| GTA VI `PPSA38500` (Repacked / fPKG) | `01.003.001` | ✅ Live-verified | Fixed-base & ASLR fPKG verified (incl. FW `14.22`) |
| GTA VI `PPSA01547` (Repacked / fPKG) | `01.003.001` | ✅ Live-verified | US fPKG + ASLR + FW `14.42` verified by community |
| GTA VI `PPSA01547` (Repacked / fPKG) | `01.002.001` | 🧪 Experimental | Auto-detected via read-only code signature & ASLR base |
| Other same-layout `PPSA*` SKUs (fPKG) | `01.002.001` / `01.003.001` | 🧪 Experimental | Works out of the box at any ASLR base if binary layout matches |
| **Retail Digital (non-fPKG)** | All builds | ❌ Unsupported | Unverified; user-reported hard console freeze on load — do not use for now (see [#8](https://github.com/vyouweiyou/ViceHUD-Native/issues/8)) |
| Unmapped future builds (`01.004+`) | N/A | 🛡️ Safe refusal | Signature check aborts cleanly without patching memory |

- **PS5 Firmware Compatibility**: Built with latest `ps5-payload-sdk` + safe optional self-escalation; verified up to **FW 14.42** (`14.22` / `14.23` / `14.40` / `14.42`).
- **Build Feature Differences (`01.002.001` vs `01.003.001`)**: Both builds support all four subtitle libraries, the standalone 4K dialogue bar (Top/Bottom/Custom Y, single-language/original/bilingual, Independent story mode), the centered 10-row menu, and large-scale lyric reflow fixes. Due to in-game code-space limits on `01.002.001`, the **optional dark backdrop behind the standalone dialogue bar (`bilingual_bg`) is available on `01.003.001` only** (explicitly marked unavailable on `01.002.001` without affecting any other option).
- **Upgrading & Legacy Config Migration**: Upgrading from `v0.13.0` / `v0.12.x` / `v0.11.0` supports drop-in `ViceHUD-Native.elf` replacement (backward-compatible with `v1.4.0` DBs) or also updating `vicehud.vhi` to `v1.5.0` for 830-song lyric coverage (`vicehud_banks.vhb` unchanged). Existing `/data/vicehud/config.ini` files migrate automatically, and live hot-upgrading from `v0.12.x` / `v0.13.0` is supported.
- **Known Limitations**:
  - **Retail Digital (non-fPKG) unsupported**: Only repacked (fPKG) builds have been verified. Loading the plugin on a retail digital build has been reported to cause a hard console freeze (see [Issue #8](https://github.com/vyouweiyou/ViceHUD-Native/issues/8)); retail digital users should avoid using it for now.
  - Experimental overhead NPC bubbles temporarily hide during main-story dialogue; when Standalone Bar + **Independent** story display is active, those NPC lines smoothly fall back to the standalone bar instead of being dropped.
  - Combining **Bottom** position with **Independent** story display can overlap GTA VI's native bottom story subtitles (the menu flags this with a warning; **Top** position is recommended).
- **Coexistence**: Built-in LeonidaLoader startup timing gate and hook chaining (verified on `01.002.001`; note that upstream LeonidaLoader itself does not support `01.003.001`).
- **Logs**: Runtime diagnostics are written to `/data/vicehud/vicehud.log` (capped at 512 KB).

---

## Building from Source (Developers)

### 1. Desktop Core & Regression Tests (Windows / Linux)

- **Default offline test suite (20 CTest cases — matches GitHub Actions CI, no external database required)**:
  ```bash
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVICEHUD_LOCAL_CATALOG=OFF
  cmake --build build --config Release
  ctest --test-dir build -C Release --output-on-failure
  ```
- **Full suite (23 CTest cases — adds local `local/vicehud.vhi` and adjacent Veyra `2026.12.7` dataset verification)**:
  ```bash
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVICEHUD_LOCAL_CATALOG=ON
  cmake --build build --config Release
  ctest --test-dir build -C Release --output-on-failure
  ```

### 2. PS5 Standalone Payload (`ps5-payload-sdk` + `llvm-mingw`)

```powershell
$env:LLVM_MINGW_BIN  = "path\to\llvm-mingw\bin"
$env:PS5_PAYLOAD_SDK = "path\to\ps5-payload-sdk"

# Optional: rebuild embedded dual-build game stubs if card_stub.c / sub_stub.c / pad_stub.c changed
python ps5/gen_card_stub.py

# Compile & link build-ps5/ViceHUD-Native.elf
powershell -ExecutionPolicy Bypass -File ps5/build_ps5.ps1
```

### 3. Rebuild Compressed Subtitle Databases from Veyra SQLite (Optional)

```powershell
python tools/build_index.py
python tools/build_banks.py
python tools/gen_track_metadata.py path\to\music\tracks.sqlite
```

---

## Credits & License

- **Community Contributors**:
  - **[@Savues](https://github.com/Savues)** (PR [#3](https://github.com/vyouweiyou/ViceHUD-Native/pull/3), Issue [#4](https://github.com/vyouweiyou/ViceHUD-Native/issues/4), Issue [#6](https://github.com/vyouweiyou/ViceHUD-Native/issues/6)): contributed the dead-PID session exit fix (directly cherry-picked with original authorship), standalone bar backdrop / entrance animation / line-gap design, 10-row settings card & live previews, Always-On song banner & fade-out re-display fix, `v0.12.1` hot-upgrade compatibility, Issue #4 lyric-clipping & Issue #6 kana glyph triage, and continuous FW 14.42 / `PPSA01547` hardware testing.
  - **[@abendale89](https://github.com/abendale89)** (Issue [#5](https://github.com/vyouweiyou/ViceHUD-Native/issues/5), Issue [#1](https://github.com/vyouweiyou/ViceHUD-Native/issues/1)): proposed the top-positioned standalone Radio/NPC subtitle bar below the compass (including single-language mode) and Independent story coexistence scenario, and assisted with `PPSA38500` hardware diagnostics.
- Four-library Chinese subtitles and timestamps originate from [Veyra-LocalizationPlus](https://github.com/liusihang/Veyra-LocalizationPlus) and [GTAVI-LocalizationPlus-Translations](https://github.com/liusihang/GTAVI-LocalizationPlus-Translations) (`v1.5.0` 830-song Simplified & Traditional Chinese datasets).
- Audio-engine / text-storage / Scaleform research and the `v0.11.0` experimental NPC overhead subtitle design (speaker instance verification, spatial tracking concepts, off-screen fallback) were informed by community open-source projects including [LeonidaCue](https://github.com/HuafengWuuuuu/LeonidaCue) (and Radio 305).
- PS5 payload toolchain powered by [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk).
- Bundled inflate sources follow the [zlib License](third_party/zlib/LICENSE); test JSON headers follow the MIT License.
- Source code in this repository is licensed under the [**MIT License**](LICENSE).
