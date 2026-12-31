# ViceHUD Native

<p align="center">
  <b>PS5 本机纯离线 GTA VI 补充中文字幕与原生 4K HUD 增强插件（C++20 / Scaleform GFx）</b>
</p>

<p align="center">
  <b>简体中文</b> | <a href="README.en.md">English</a> ·
  <a href="https://github.com/vyouweiyou/ViceHUD-Native/releases">下载 Release</a> ·
  <a href="CHANGELOG.md">更新日志</a> ·
  <a href="docs/MULTILANG.md">多语言 / lang.ini 指南</a> ·
  <a href="https://github.com/vyouweiyou/ViceHUD-TV">未越狱 PS5 显示器版 (ViceHUD-TV)</a>
</p>

![ViceHUD Native v0.14.0 游戏内 4K 设置菜单与全区预览](docs/images/vicehud-native-v0140-settings.jpg)
*PS5 实机 4K 画面：居中离线 4K 手柄设置面板（全新整行焦点高亮底板、三档显示尺寸、支持触摸板左滑呼出），同步实时预览左侧警务战术态势与电台、右侧双语滚动歌词及底部独立 4K 对话底栏。*

![ViceHUD Native v0.12.0 路人 NPC 头顶双语字幕实机效果](docs/images/vicehud-native-v0120-overhead-npc.jpg)
*PS5 实机 4K 画面：实验性路人 NPC 头顶双语字幕（同时追踪两名近距离路人并自动防重叠）与底部自绘 4K 双语电台字幕。*

---

## 简介

**ViceHUD Native** 直接读取 PS5 内存中 GTA VI 音频引擎的实时播放事件与播放时钟，在游戏原生 4K Scaleform/GFx 舞台上渲染四库中文字幕（警务电台、路人 NPC、电台 DJ / 脱口秀 / 广告、**830 首歌曲**双语滚动歌词，共 **`1,266,723` 条字幕**，提供**简体中文**与**繁體中文**双版本字幕库）：

- **100% PS5 本机纯离线**：无需电脑、无需采集卡、无需联网、普通显示器即可游玩，不影响 HDR / VRR 与原画质。
- **全 ASLR/PIE 与多固件兼容**：全部游戏内 Stub 为 100% 位置无关代码（`-fPIE`），启动时动态读取 `eboot.bin` 运行基址自动重定位，完整支持 **PS5 FW 14.22–14.42**、**PPSA38500 / PPSA01547** 及各类 ASLR fPKG 重打包版本。
- **整包仅 ~69 MB**：事件驱动查压缩索引，不依赖数 GB 的声纹指纹库，延迟极低且不串台。
- **多语言界面 + 统一独立 4K 对话字幕栏**：内置 **简体中文 / 繁體中文 / English** 三套完整界面与标签（外语库自动回退安全英文防方块），支持免编译 `/data/vicehud/lang.ini` 定制任意语种；电台与路人字幕现可自由切换为 **ViceHUD 独立 4K 字幕栏**（支持**仅译文 / 仅原文 / 双语**），可摆放在**顶部（指南针下）**、**底部**或**自定义高度**，并支持**剧情优先**或**剧情期间独立显示**，同时可调字号、两行间距（默认 `12`）、入场动画与深色背景底板（`01.003.001`）。
- **全新 4K 手柄设置菜单（三档尺寸 + 整行高亮 + 流畅动效）与多路人配色**：单指**向左滑 DualSense 触摸板**即呼即调，菜单稳定居中显示，支持**紧凑 / 标准 / 大字（客厅 4K 电视）**三档尺寸、整行青色焦点高亮与平滑缓动动效（开启「减少动态效果」时自动关闭位移）；进入「对话字幕设置」后切换为独立二级页面并展示实时预览；调位置/字号时菜单自动临时避让（带方向滞回防来回跳动）；`三角` 键**仅还原当前选中项默认值**，如需重置全部参数可在「通用」页通过二次确认「恢复全部默认设置」执行；多名路人同时或交替说话时自动用不同颜色标签区分说话人；内置按游戏语种感知的字库保护，避免中文环境下日文假名等缺字显示为方块 `□□□`；同时内置多语言局域网网页设置面板（`:10271`）。

> 💡 **如果你使用的是未越狱 PS5**：请查看姐妹项目 [**ViceHUD-TV**](https://github.com/vyouweiyou/ViceHUD-TV)（面向安卓智能显示器 HDMI 音频采集的声纹识别方案）。

---

## 玩家快速安装与升级

### 1. 我该下载哪个文件？

前往 [Releases](https://github.com/vyouweiyou/ViceHUD-Native/releases) 页面，按你的情况二选一即可（**程序版本与字幕数据库版本解耦管理**）：

| 适用人群 | 推荐下载 | 大小 | 说明 |
| :--- | :--- | :--- | :--- |
| **首次安装（简体中文）** | `ViceHUD-Native-v0.14.0-PS5.zip` | ~69 MB | 简体完整包：含 `ViceHUD-Native.elf` + `v1.5.0` 简体四库索引（830 首歌曲）+ `lang/` 模板 + 使用说明 |
| **首次安裝（繁體中文）** | `ViceHUD-Native-v0.14.0-PS5-zh-Hant.zip` | ~69 MB | 繁體完整包：含 `ViceHUD-Native.elf` + `v1.5.0` 繁體四庫索引（830 首歌曲）+ `lang/` 模板 + 使用說明 |
| **老用户仅升级程序** | `ViceHUD-Native.elf` | ~2.1 MB | **增量直替**：`v0.13.0` / `v0.12.x` 老用户直接替换 ELF 即可热升级并兼容现有数据库（旧配置自动迁移） |
| **老用户升级 `v1.5.0` 字幕库（简/繁）** | `ViceHUD-DB-v1.5.0-zh-Hans.zip` / `ViceHUD-DB-v1.5.0-zh-Hant.zip` | ~67 MB | 独立 `v1.5.0` 四库索引包（歌曲歌词扩充至 830 首 / `36,213` 条，仅需替换 `vicehud.vhi`） |

> ⚠️ **简繁字幕与游戏语言对应提示**：GTA VI 游戏内按系统/游戏语言按需加载字库。**使用繁体中文字幕库时，请同步将 PS5 / GTA VI 游戏语言设为「繁體中文」**；使用简体中文字幕库时保持「简体中文」，否则个别简繁差异生僻字可能无法在原生字体中显示。
>
> ⚠️ **游戏包体限制（正版数字版暂勿使用）**：当前已验证的兼容性范围**仅限重打包（fPKG）版本**。**正版数字版（Retail Digital / non-fPKG）未经验证且暂不支持**——已收到正版数字版用户反馈加载插件后可能导致整机死机（详见 [Issue #8](https://github.com/vyouweiyou/ViceHUD-Native/issues/8)），建议此类用户暂勿使用。

### 2. 两步安装

1. **上传字幕库到 PS5 内置盘（首次安装或升级 `v1.5.0` 字幕库时）**：
   通过 FTP / PS5Upload / PS5-Xplorer 将压缩包内的两个索引文件放入精确路径（无论简体还是繁体，文件名均为 `vicehud.vhi`）：
   ```text
   /data/vicehud/vicehud.vhi
   /data/vicehud/vicehud_banks.vhb
   ```
2. **加载插件（每次进游戏）**：
   将 `ViceHUD-Native.elf` 放入 U 盘根目录或常用 Payload 目录，进入 GTA VI 画面后加载。屏幕底部出现 **`ViceHUD Native v0.14.0 已启动 · 触摸板向左滑打开设置`**（繁体库/外语库自动适配对应提示语）即表示运行正常。

### 3. 游戏内调参与安全关闭

- **纯离线手柄菜单（推荐）**：游玩时单指**向左滑 DualSense 触摸板**打开居中 4K 设置面板：
  - **一级页面操作**：`L1 / R1` 切换分类（通用 / 滚动歌词 / 警务面板 / NPC 与灵敏度）· `↑ / ↓` 选择选项 · `← / →` 调节数值 · **`三角` 仅还原当前选中项为默认值** · `圆圈`（或再次左滑）保存退出；「通用」页支持切换 **`菜单显示大小`（紧凑 / 标准 / 大字）** 与需两次按 `×` 确认的 **`恢复全部默认设置`**。
  - **对话字幕设置（独立二级子菜单）**：在「通用」中选中 **`对话字幕设置 ›`** 按 `×` 或 `→` 进入独立二级页面（按 `圆圈` 返回通用页并保留光标位置，不关闭设置面板）。在这里可以自由搭配：
    - **显示方式**：`游戏原生底栏` 或 `ViceHUD 独立栏`（处于原生底栏时按 `方块` 键也可一键切到独立栏）。
    - **单语模式移到屏幕顶部（推荐给不想被主线遮挡的玩家）**：先将「显示方式」设为 **ViceHUD 独立栏**，保持「字幕语言」为 **仅译文**（或切为 **双语 / 仅原文**），将「显示位置」改为 **顶部（指南针下）**，再按需将「剧情期间」设为 **独立显示**——主线剧情对白期间也能清晰阅读电台与路人字幕，互不重叠。
    - **外观微调**：支持调节独立栏字号、自定义 Y 坐标（`120–2145`）、两行间距（默认 `12`）、入场滑入动画，以及深色字幕背景与透明度（`01.003.001`）。
  - **滚动歌词与横幅**：在「滚动歌词」页可设置 **`歌曲/电台横幅`（关闭 / 切歌显示 / 常驻显示）**、**`歌词排数模式`（三排 / 双排）** 与 **`剧情对白时歌词`**；调整歌词或警务位置/字号时，菜单会自动临时避让，确保你能实时看清当前正在调的模块。
  - **NPC 与灵敏度**：可设置 **`路人最大行数`（关闭 / 1 行 / 2 行）**、**`多路人说话人配色`（默认开启，多名路人同时或交替说话时自动用绿色/粉红区分标签）**、**`路人拾取门槛`（默认 `0.045`，想收更远环境路人可调低至 `0.015–0.025`）** 及实验性的 **`路人字幕位置`（原底栏 / 智能混合 (头顶·实验性)）**；内置**基于语音库上下文推断的高置信度 NPC 身份标签**，可自动区分**帮派成员 / 警员 / 老人 / 酒保 / 流浪汉 / 舞者 / 军事守卫**（其余通用声线保持「路人」，支持 `lang.ini` 自定义；因部分语音库可能被多种街头角色复用，个别场景下仍存在误识别可能）。
- **局域网网页设置（可选）**：同局域网浏览器访问 `http://<PS5局域网IP>:10271/` 实时热重载调参（右上角支持 `简体 / 繁體 / EN` 实时切换，顶部展示当前游戏版本、字幕库与 `lang.ini` 状态），与手柄菜单共用 `/data/vicehud/config.ini` 并实时同步。
- **中途安全卸载**：在网页点击「安全退出插件」，或在 PS5 新建空文件 `/data/vicehud/stop`，插件将在 1 秒内清理控件并安全退出。

---

## 兼容性矩阵

### 游戏版本与区服支持

| 游戏 / 区服 Title ID | 主程序版本 | 支持状态 | 说明 |
| :--- | :--- | :--- | :--- |
| GTA VI `PPSA38500`（重打包 / fPKG） | `01.002.001` | ✅ 已实机验证 | 自动识别，完整支持全部四库与原生菜单 |
| GTA VI `PPSA38500`（重打包 / fPKG） | `01.003.001` | ✅ 已实机验证 | 含固定基址与 ASLR 重打包（FW 14.22 已实机验证） |
| GTA VI `PPSA01547`（重打包 / fPKG） | `01.003.001` | ✅ 已实机验证 | 美区重打包 + ASLR + FW 14.42 已社区实机验证通过 |
| GTA VI `PPSA01547`（重打包 / fPKG） | `01.002.001` | 🧪 实验性支持 | 基于只读代码特征与运行时 ASLR 自动匹配 |
| 其他同构 `PPSA*` 区服（重打包 / fPKG） | `01.002.001` / `01.003.001` | 🧪 实验性支持 | 若 `eboot.bin` 内存布局一致则即插即用（任意 ASLR 基址均支持） |
| **正版数字版（Retail Digital / non-fPKG）** | 全部版本 | ❌ 暂不支持 | 未经验证；已有用户反馈加载后可能导致整机死机，暂勿使用（见 [#8](https://github.com/vyouweiyou/ViceHUD-Native/issues/8)） |
| 未知新大版本（如未来 `01.004+`） | 未适配 | 🛡️ 自动保护退出 | 严格校验函数入口特征码，不匹配绝不写入游戏内存 |

> ✅ **PS5 系统固件支持**：基于最新 `ps5-payload-sdk` 构建并自带安全可选提权，已实机验证兼容至 **FW 14.42**（含 14.22 / 14.23 / 14.40 / 14.42）。

### 不同游戏版本差异、升级说明与已知限制

- **`01.003.001` 与 `01.002.001` 功能差异**：两者均完整支持四库字幕、独立 4K 对话字幕栏（顶部 / 底部 / 自定义 Y、单语 / 原文 / 双语、剧情独立显示）、居中 10 行手柄菜单与大字号滚动歌词修复。受 `01.002.001` 游戏内可用空间限制，**独立字幕栏的深色背景底板功能仅支持 `01.003.001`**（在 `01.002.001` 上会自动禁用并在菜单中给出明确提示，不影响其他功能）。
- **老用户升级与旧配置兼容**：从 `v0.13.0` / `v0.12.x` / `v0.11.0` 升级时，支持仅替换 `ViceHUD-Native.elf`（兼容旧数据库），也推荐同步替换 `v1.5.0` 的 `vicehud.vhi` 获取 830 首歌曲歌词；原有 `/data/vicehud/config.ini` 自动迁移新增字段，运行旧版时也支持直接加载新版 ELF 热升级。
- **已知限制**：
  - **正版数字版（Retail Digital / non-fPKG）暂不支持**：目前仅验证重打包版本，尚未具备正版数字版测试环境；已有用户反馈在正版数字版上加载插件可能导致主机死机（详情与进展见 [Issue #8](https://github.com/vyouweiyou/ViceHUD-Native/issues/8)），建议正版数字版用户暂勿尝试。
  - 实验性「路人头顶字幕」在主线剧情对白期间会自动暂时收起头顶气泡；若同时开启了独立字幕栏的「剧情独立显示」，路人字幕会自动平滑回落至独立字幕栏，不会丢句。
  - 将独立字幕栏放在**底部**同时开启「剧情独立显示」时，可能与游戏自带主线字幕重叠（菜单会给出黄色提示，建议配合顶部位置使用）。

### 字幕库与生态共存

- **字幕数据库版本**：当前升级至上游 **`GTAVI-LocalizationPlus-Translations v1.5.0`**（基于 Veyra `2026.12.7` 时间轴框架，**830 首歌曲**，共 **`1,266,723` 条字幕**），提供**简体中文 (`zh-Hans`)** 与**繁體中文 (`zh-Hant`)** 两个独立索引包；程序与数据库解耦管理（`vicehud_banks.vhb` 无变化）。
- **LeonidaLoader 共存**：内置启动时序礼让门控与 `scePadReadState` / GFx 链式透传，在 `01.002.001` 下可和平共存。注：原版 LeonidaLoader 本身暂不支持 `01.003.001`，`003` 玩家若混用第三方修改器请留意冲突。
- **中文 AI 配音包**：如与其他中文配音插件冲突请二选一；本插件定位为轻量离线并保留原版英文配音体验。

---

## 核心特性一览

- **左侧警务面板（双模式 + 战术状态机）**：覆盖警用无线电、中央调度、空中单位、军方、扩音、塔台与场所广播；默认战术模式支持滑入/下推/渐隐、分级着色态势条与目标丢失呼吸提示，也可一键切回极简烟熏贴条。
- **右侧连续滚动双语歌词 + 切歌横幅**：5 槽位虚拟循环复用池 + `scrollRect` 视口裁切，`EaseOutCubic` 时间驱动滚动（兼容 30/40/60 FPS），支持三排/双排切换；完整支持**主驾、游戏内耳机与副驾驶（伴侣开车）**稳定听歌与电台对话，带发声门控与播放时钟防冻结保护。
- **对话字幕栏（原生底栏 / 独立 4K 栏，支持顶部罗盘下方 & 剧情独立显示）& 实验性路人头顶字幕**：现场警察喊话、路人 NPC 对话（支持关闭 / 单行 / 双行、近距门限与说话人锁焦）、敌方对讲、电台 DJ / 广告 / 脱口秀；默认使用原生底栏并遇主线剧情立即避让（带 **2 秒句间冷却保护**）。切换为**独立 4K 对话字幕栏**后，可在**仅译文 / 仅原文 / 双语对照**下自由选择**底部（向上排布）/ 顶部罗盘下方（向下排布）/ 自定义 Y** 与**剧情避让 / 独立显示**（含测量后显现防跳动机制与 `01.003.001+` 紧凑底板）。另内置**实验性路人头顶字幕**（默认关闭，可切换为 `智能混合 (头顶·实验性)`）：纯只读 60Hz 追踪线程 + 3D 世界空间云台 & 2D 自适应电子防抖，最多同时追踪 2 名近距离路人，离屏、超距或剧情独立模式下自动回落对话栏。
- **多语言与社区扩展**：详见 [多语言与 lang.ini 指南](docs/MULTILANG.md)，支持海外玩家零重编定制韩/日/俄等任意语种。
- **安全与自愈**：纯 RW 进程间共享邮箱（零 RWX 映射）、单实例 PID 锁（支持直接热升级）、读档后 HUD 重建自愈。

---

## 常见问题排查（FAQ）

1. **怎么确认插件正常挂载，或者排查问题？**
   查看 PS5 内置盘日志 `/data/vicehud/vicehud.log`（自动限制在 512 KB 以内）。正常加载后会记录识别到的 `Title ID`、游戏版本号（`01.002.001` / `01.003.001`）以及每 30 秒一次的心跳状态。
2. **加载后无提示或提示版本不支持？**
   检查日志是否显示 `Unsupported GTA VI build`——说明当前游戏补丁版本尚未收录到 `game_profile.h`，插件已主动退出以保护游戏稳定性。
3. **之前用过社区版在 `config.ini` 里写了 `npc_enabled=0`，升级后还能生效吗？**
   可以。`v0.10.1` 自动兼容读取 `npc_enabled=0` 并映射为 `npc_max_lines=0`（关闭路人字幕）。
4. **感觉周围较远的路人没出字幕，怎么调？**
   默认 `npc_min_gain = 0.045` 偏向收录近处清晰路人对话，避免嘈杂街道疯狂刷屏。如果你想把更远的环境路人也收进来，只需在手柄菜单「NPC 与灵敏度 → 路人拾取门槛」或 Web 设置里将 `npc_min_gain` 调低（例如 **`0.015–0.025`**）即可即时生效。
5. **开启手柄菜单会不会导致手柄锁死？**
   不会。游戏内 `pad_stub.c` 内置 30 帧（约 0.5 秒）看门狗心跳：若后台进程异常退出或停止心跳，输入拦截会自动在半秒内解除，游戏原生操作立即恢复。

---

## 开发者从源码构建

### 仓库结构

```text
ViceHUD-Native/
├── core/                 # 跨平台 C++20 核心（VHUD01LE 索引读取器、调度器、状态机、NPC 空间摆放与防抖引擎）
├── ps5/
│   ├── main.cpp          # PS5 独立常驻进程（音频节点/混音图监听、电台时钟、歌词/警务引擎、60Hz 头顶追踪线程）
│   ├── game_profile.h    # 双版本运行时地址表（01.002.001 + 01.003.001）
│   ├── npc_spatial.h     # 纯只读 Ped/骨骼/相机视口空间投影读取器
│   ├── card_stub.c       # 驻留游戏内的通用 GFx 槽位渲染微内核
│   ├── sub_stub.c        # 驻留游戏内的原生底部字幕桥接 Stub
│   ├── pad_stub.c        # 驻留游戏内的 DualSense 按键/触摸板桥接 Stub（168 B）
│   ├── gfx_protocol.h    # 进程间纯 RW 共享邮箱协议 VHMBOX08（17 文本槽 + 16 矩形槽 + 640 B HTML）
│   ├── gfx_html.h        # 严格字节配额 Scaleform HTML 构造器与语种感知缺字过滤
│   ├── npc_speaker_style.h # 多路人说话人颜色分配器（8 秒粘性双槽 LRU，兼容 002/003）
│   ├── lyric_layout.h    # 歌词自适应排版、测量采纳与增量保测量刷新引擎
│   ├── dialogue_policy.h # 对话字幕有效策略、剧情避让门控、语种解析与进程存活判定
│   ├── dialogue_bar.h    # 独立 4K 对话栏上下锚点布局、先测量后显现状态机、菜单几何/滞回/动效规划
│   ├── stub_recovery.h   # V6/V7→V8 热升级与异常退出恢复安全决策器
│   ├── vice_lang.h       # 多语言引擎（内置简/繁/英 + 外置 /data/vicehud/lang.ini）
│   ├── native_menu.h     # 10 行 4K 原生手柄设置菜单、对话子菜单与四向触摸板手势识别
│   ├── vice_config.h     # config.ini 原子持久化、旧配置迁移、严格类型 JSON 解析与警务状态机
│   ├── web_proto.h       # 平台无关 HTTP Header 校验与 RuntimeStatus JSON 序列化
│   ├── web_settings.h    # 内置单线程多语言局域网 HTTP 设置网页（端口 10271）
│   ├── gen_card_stub.py  # 编译 100% PIE 双版本游戏内 Stub 为 C 头文件
│   └── build_ps5.ps1     # PS5 ELF 一键构建脚本
├── lang/                 # 外置语言包模板（en.ini / zh-Hans.ini / zh-Hant.ini）
├── docs/                 # 实机截图与多语言本地化指南（MULTILANG.md）
├── adapters/             # 桌面回放模拟器
├── tools/                # 索引构建脚本（build_index.py, build_banks.py, gen_track_metadata.py）
├── tests/                # 桌面 CTest 回归测试（默认离线 20 项 / 含本地 Veyra 数据完整 23 项）
├── .github/workflows/    # GitHub Actions 自动化构建与回归测试
└── third_party/          # zlib 1.3.1 解压源码、nlohmann/json（测试用）
```

### 1. 桌面核心构建与回归测试（Windows / Linux）

- **默认离线回归测试（20 项，不依赖外部字幕库，与 GitHub Actions CI 一致）**：
  ```powershell
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVICEHUD_LOCAL_CATALOG=OFF
  cmake --build build --config Release
  ctest --test-dir build -C Release --output-on-failure
  ```
- **完整回归测试（23 项，额外校验本地 `local/vicehud.vhi` 与相邻 Veyra `2026.12.7` 目录）**：
  ```powershell
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVICEHUD_LOCAL_CATALOG=ON
  cmake --build build --config Release
  ctest --test-dir build -C Release --output-on-failure
  ```

### 2. 构建 PS5 独立 ELF（需 `ps5-payload-sdk` + `llvm-mingw`）

```powershell
$env:LLVM_MINGW_BIN  = "path\to\llvm-mingw\bin"
$env:PS5_PAYLOAD_SDK = "path\to\ps5-payload-sdk"

# 可选：若修改了 ps5/card_stub.c、sub_stub.c 或 pad_stub.c，先重新生成双版本头文件
python ps5/gen_card_stub.py

# 编译并链接 build-ps5/ViceHUD-Native.elf
powershell -ExecutionPolicy Bypass -File ps5/build_ps5.ps1
```

### 3. 从 Veyra 四库 SQLite 独立重建字幕索引（可选）

```powershell
python tools/build_index.py
python tools/build_banks.py
python tools/gen_track_metadata.py path\to\music\tracks.sqlite
```

---

## 致谢与开源许可

- **特别感谢社区贡献者**：
  - **[@Savues](https://github.com/Savues)**（PR [#3](https://github.com/vyouweiyou/ViceHUD-Native/pull/3)、Issue [#4](https://github.com/vyouweiyou/ViceHUD-Native/issues/4)、Issue [#6](https://github.com/vyouweiyou/ViceHUD-Native/issues/6)）：贡献了进程退出自动结束会话修复（直接采用原始提交）、双语字幕底板/入场动画/行距、10 行设置面板与实时预览、歌曲横幅常驻模式及淡出后恢复显示、`v0.12.1` 热升级兼容、大字号歌词裁切与中文环境日文假名缺字问题定位，并长期在 FW 14.42 / `PPSA01547` 上提供高质量实机验证与反馈。
  - **[@abendale89](https://github.com/abendale89)**（Issue [#5](https://github.com/vyouweiyou/ViceHUD-Native/issues/5)、Issue [#1](https://github.com/vyouweiyou/ViceHUD-Native/issues/1)）：提出了独立字幕栏移至顶部指南针下方、单语独立栏以及主线剧情与补充字幕共存的核心玩家需求与示意图，并协助完成 `PPSA38500` 实机验证。
- 四库中文字幕与时间轴数据源自开源项目 [Veyra-LocalizationPlus](https://github.com/liusihang/Veyra-LocalizationPlus) 与 [GTAVI-LocalizationPlus-Translations](https://github.com/liusihang/GTAVI-LocalizationPlus-Translations)（`v1.5.0` 简繁双语 830 首歌曲数据集，感谢原作者及社区翻译贡献）。
- PS5 Payload 工具链基于 [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)。
- 音频流/文本存储/Scaleform 机制研究及 `v0.11.0` 实验性路人头顶字幕设计（实例身份复核、空间定位思路、离屏回退等）参考了开源社区项目 [LeonidaCue](https://github.com/HuafengWuuuuu/LeonidaCue)（以及 Radio 305 等）；局域网 Web 面板、字号同比缩放、多区包体验证与路人关闭开关等思路受益于社区热心坛友的交流与实测反馈。
- 内置压缩源码遵循 [zlib License](third_party/zlib/LICENSE)，测试用 JSON 库遵循 MIT License。
- 本项目源码基于 [**MIT License**](LICENSE) 开源，仅供学习交流使用。
