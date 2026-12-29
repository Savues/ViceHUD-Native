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

![ViceHUD Native v0.12.0 In-Game 4K Settings Menu & Full HUD Preview](docs/images/vicehud-native-v0120-settings.jpg)
*Real PS5 4K capture: centered offline 4K gamepad settings menu (DualSense touchpad left-swipe) with live previews of the left bilingual police scanner card, right bilingual scrolling lyrics, and bottom custom 4K bilingual dialogue bar.*

![ViceHUD Native v0.12.0 Experimental Overhead Bilingual NPC Subtitles](docs/images/vicehud-native-v0120-overhead-npc.jpg)
*Real PS5 4K capture: experimental overhead bilingual NPC subtitles (tracking two nearby speakers simultaneously with overlap avoidance) alongside the bottom custom 4K bilingual radio subtitle bar.*

---

## Overview

**ViceHUD Native** runs entirely on a jailbroken PS5 as a standalone payload (`ViceHUD-Native.elf`). Instead of audio fingerprinting, it reads live GTA VI audio-engine playback events and clocks directly from game memory and renders `1,265,428` supplementary cues natively on the 4K Scaleform/GFx stage (available in both **Simplified Chinese `zh-Hans`** and **Traditional Chinese `zh-Hant`**):

- **100% Offline On-Device**: No PC, no capture card, no internet, works on any standard TV/monitor with zero impact on HDR or VRR.
- **Full ASLR/PIE & FW 14.42 Support**: All in-process stubs are compiled 100% position-independent (`-fPIE`) with runtime `eboot.bin` base relocation and safe self-escalation, verified across **PS5 FW 14.22–14.42**, **`PPSA38500` & `PPSA01547`**, and ASLR-relocated fPKGs.
- **~69 MB Total Footprint**: Event-driven lookup against a compact compressed index (`vicehud.vhi` + `vicehud_banks.vhb`), eliminating multi-gigabyte audio fingerprint databases.
- **Multi-Language Engine (`ViceLang`) + Unified Standalone 4K Dialogue Bar**: Built-in **Simplified Chinese / Traditional Chinese / English** UI & tags (any non-Chinese `.vhi` safely defaults to pure-ASCII English to avoid missing-glyph boxes), plus zero-recompile `/data/vicehud/lang.ini` overrides (see [docs/MULTILANG.md](docs/MULTILANG.md)). Radio, NPC, and field-officer dialogue can run in **Native Bar** or **Standalone 4K Bar** (`Translated`, `Original`, or `Bilingual`), placed at **Bottom (stacks up)**, **Top below compass (`Y=150`, stacks down)**, or **Custom Y (`120–2145`)**, with configurable **Yield** or **Independent** story coexistence, line spacing, optional tight backdrop (`01.003.001+`), and slide animation.
- **Native 4K Offline 10-Row Gamepad Menu**: Swipe **left on the DualSense touchpad** in-game for a collision-free 10-row menu card with a dedicated **Dialogue Subtitles** submenu, interactive prompts (`[Square]` quick-switch to standalone bar), 3-state song/station banner (`Off / Cut-in / Always`), live left/right/standalone previews (including cycling tactical pill preview), input leak suppression, and a 0.5 s anti-lockout watchdog. An optional multi-language LAN Web UI (`:10271`) is also built in.
- **Experimental NPC Overhead Subtitles (Opt-In)**: Optional hybrid mode (`npc_placement=hybrid`, off by default) projects up to 2 nearby visible speakers above their heads via a read-only 60 Hz tracking thread with 3D world-space gimbal + 2D adaptive EIS stabilization.

> 💡 **Using an unmodified (non-jailbroken) PS5?** Check out the sibling project [**ViceHUD-TV**](https://github.com/vyouweiyou/ViceHUD-TV) for Android smart monitors using HDMI PCM audio capture.

---

## Quick Start (Players)

### 1. Choose Your Download from [Releases](https://github.com/vyouweiyou/ViceHUD-Native/releases)

Plugin ELF versions and subtitle database versions are managed independently:

| Scenario | Recommended File | Size | Notes |
| :--- | :--- | :--- | :--- |
| **First-time install (Simplified Chinese)** | `ViceHUD-Native-v0.13.0-PS5.zip` | ~69 MB | Full bundle: ELF + `v1.4.0` `zh-Hans` index + `lang/` templates + guide |
| **First-time install (Traditional Chinese)** | `ViceHUD-Native-v0.13.0-PS5-zh-Hant.zip` | ~69 MB | Full bundle: ELF + `v1.4.0` `zh-Hant` index + `lang/` templates + guide |
| **Upgrade ELF only** | `ViceHUD-Native.elf` | ~2.1 MB | **Drop-in ELF upgrade** — `v0.12.x` / `v0.11.0` users do not need to re-transfer the database (legacy `config.ini` migrates automatically) |
| **Upgrade `v1.4.0` database only** | `ViceHUD-DB-v1.4.0-zh-Hans.zip` / `ViceHUD-DB-v1.4.0-zh-Hant.zip` | ~67 MB | Standalone `v1.4.0` 4-library index (unchanged from `v0.11.0`) |

> ⚠️ **Game Language Matching Note**: GTA VI loads locale-specific CJK glyph subsets based on the active game language. When using the **Traditional Chinese (`zh-Hant`)** subtitle pack, please also set your PS5 / GTA VI game language to **Traditional Chinese** (and Simplified Chinese for `zh-Hans`) to avoid missing glyphs.

### 2. Install & Run

1. **Copy the subtitle index to PS5 internal storage (first install or DB upgrade)**:
   (Both Simplified and Traditional packages use the exact same filename `vicehud.vhi` on PS5)
   ```text
   /data/vicehud/vicehud.vhi
   /data/vicehud/vicehud_banks.vhb
   ```
2. **Load `ViceHUD-Native.elf`** via your preferred PS5 payload loader after entering GTA VI. A bottom toast **`ViceHUD Native v0.13.0 Active · Touchpad Left Swipe to open settings`** (localized automatically for Simplified/Traditional Chinese or custom `/data/vicehud/lang.ini`) confirms it is active.
3. **Configure in-game**:
   - **Offline Gamepad Menu**: Single-finger **left swipe on the DualSense touchpad** (`L1/R1` switch tabs, `D-Pad` navigate/adjust, `Triangle` reset defaults, `Circle` or left swipe to save & close). Open **General → Dialogue Subtitles >** to configure **Renderer** (`Native` / `Standalone 4K Bar`), **Language Mode** (`Translated` / `Original` / `Bilingual`), **Position** (`Bottom` / `Top below compass` / `Custom Y 120–2145`), **Story Behavior** (`Yield` / `Independent`), scale, line gap, tight backdrop (`01.003.001+`), and animation — with live 2-line preview! Under **Scrolling Lyrics**, choose **Song / Station Banner** (`Off / Cut-in / Always`).
   - **Optional LAN Web UI**: Open `http://<PS5-LAN-IP>:10271/` from any phone or PC on the same network (live `简体 / 繁體 / EN` toggle + runtime ASLR/DB/language status banner); changes hot-reload immediately and persist atomically to `/data/vicehud/config.ini`.
   - **NPC Pickup Sensitivity Tip**: Default `npc_min_gain = 0.045` favors nearby clear conversations to keep busy streets readable. Lower `npc_min_gain` (e.g., `0.015–0.025`) in the menu or Web UI to pick up more distant ambient pedestrians.
   - **Clean Unload**: Click **Safe Exit** in the Web UI or create an empty file `/data/vicehud/stop` to remove hooks and exit within 1 second.

---

## Compatibility Matrix

| Game / Title ID | Build | Status | Notes |
| :--- | :--- | :--- | :--- |
| GTA VI `PPSA38500` | `01.002.001` | ✅ Live-verified | Full support |
| GTA VI `PPSA38500` | `01.003.001` | ✅ Live-verified | Fixed-base & ASLR fPKG verified (incl. FW `14.22`) |
| GTA VI `PPSA01547` | `01.003.001` | ✅ Live-verified | US SKU + ASLR + FW `14.42` verified by community |
| GTA VI `PPSA01547` | `01.002.001` | 🧪 Experimental | Auto-detected via read-only code signature & ASLR base |
| Other same-layout `PPSA*` SKUs | `01.002.001` / `01.003.001` | 🧪 Experimental | Works out of the box at any ASLR base if binary layout matches |
| Unmapped future builds (`01.004+`) | N/A | 🛡️ Safe refusal | Signature check aborts cleanly without patching memory |

- **PS5 Firmware Compatibility**: Built with latest `ps5-payload-sdk` + safe optional self-escalation; verified up to **FW 14.42** (`14.22` / `14.23` / `14.40` / `14.42`).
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

- Four-library Chinese subtitles and timestamps originate from [Veyra-LocalizationPlus](https://github.com/liusihang/Veyra-LocalizationPlus) and [GTAVI-LocalizationPlus-Translations](https://github.com/liusihang/GTAVI-LocalizationPlus-Translations) (`v1.4.0` Simplified & Traditional Chinese datasets).
- Audio-engine / text-storage / Scaleform research and the `v0.11.0` experimental NPC overhead subtitle design (speaker instance verification, spatial tracking concepts, off-screen fallback) were informed by community open-source projects including [LeonidaCue](https://github.com/HuafengWuuuuu/LeonidaCue) (and Radio 305).
- PS5 payload toolchain powered by [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk).
- Bundled inflate sources follow the [zlib License](third_party/zlib/LICENSE); test JSON headers follow the MIT License.
- Source code in this repository is licensed under the [**MIT License**](LICENSE).
