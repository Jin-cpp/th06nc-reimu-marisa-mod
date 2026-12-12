# TH06NC Reimu & Marisa Enhanced

> **东方红魔乡新典 · 自机强化 Mod**（`v1.0.1` · [更新日志](CHANGELOG.md)）
>
> 🎬 **宣传与实机演示视频**：[Bilibili（BV12rkezhEcW）](https://www.bilibili.com/video/BV12rkezhEcW)

适用于《东方红魔乡: New Classic》（Steam 正版 `th06nc.exe` 最新版，支持多版本仿真引擎及旧版录像兼容回放）的轻量级无侵入式自机强化 Mod，附带**便携单文件配置与一键安装器**（`th06nc_mod_manager.exe`），不修改任何游戏原版文件与 `.dat` 资源，随时可一键安装或彻底还原原版。

## 快速下载

前往本仓库右侧 **Releases** 页面下载最新版本（由 GitHub Actions 直接从公开源码自动构建）：

- **`th06nc_mod_manager.exe`（推荐）**：便携单文件 GUI 管理器，内嵌最新 Mod 本体，无需解压或附带其他文件，双击即可一键安装、切换方案、调整参数与卸载。
- **`th06nc-reimu-marisa-mod-manual-v1.0.1.zip`**：手动安装包（仅含 `winmm.dll` 与默认 `th06nc_mod.ini`），适合手动部署或 Steam Deck / Linux (Proton) 用户。
- **`SHA256SUMS.txt`**：发行包 SHA-256 校验文件，可用于核对下载完整性。

## 核心特性

1. **博丽灵梦强化**：
   - **封魔针 + 诱导符札合并**：同时拥有灵梦 B 封魔针与强化版灵梦 A 诱导符札（双倍发弹、高速锁敌），主武器弹速提升，各项副武器均可独立开关。
   - **双重符卡**：可同时释放 **梦想封印** 与 **封魔阵**，也支持自由切换为单符卡或保持原版。
2. **雾雨魔理沙强化**：
   - **追踪导弹 + 穿透激光合并**：同时拥有自动追踪敌人（带实时转向表现与爆炸扩张）的魔理沙 A 导弹与魔理沙 B 穿透激光，各项副武器均可独立开关。
   - **双重符卡**：可同时释放 **星尘幻想** 与 **极限火花（魔炮）**，并可自定义魔炮期间是否保留移动减速、放符卡时是否允许继续射击。
3. **双人通用 255 火力上限与子机进化**：
   - **255 火力上限**：火力上限解锁至 **255**，在 **128P** 与 **190P** 均显示 `PowerUp` 升级提示并播放音效，**255P** 触发 Full Power 横幅、全屏消弹与 `MAX` 显示，且完全兼容原版录像（Replay）格式。
   - **4 → 6 → 8 子机旋转进化**：
     - **8 ~ 189P**：双副武器开启时为 **4 子机**（单开为 2 子机）；
     - **190 ~ 254P**：进化为 **6 子机**，双层正三角形围绕自机旋转；
     - **255P (MAX)**：进化为 **8 子机**，双层正方形围绕自机旋转；
     - 低速（Shift）时子机平滑收缩，默认开启按武器区分子机颜色与外圈反向公转。
4. **便携单文件可视化管理器（`th06nc_mod_manager.exe`）**：
   - **零依赖单文件**：可放在任意位置直接运行，自动识别游戏目录，也支持手动选择或直接拖入游戏文件夹 / `th06nc.exe`。
   - **三级简洁界面**：
     - **主页**：内置 4 套直观方案（`完整增强` 含「双重符卡」快捷开关 / `魔理沙 A 追踪导弹` / `暂停 Mod` / `自定义功能`），支持一键安装、升级、卸载，并可将预设一键复制至自定义模式；
     - **自定义功能**：纯功能模块开关列表，支持保存、切换与删除最多 8 套自定义预设；
     - **高级设置**（仅自定义模式开放）：提供弹速倍率、子机转速等进阶微调项、运行日志预览及 Steam Deck 启动项一键复制。
   - **干净便携**：程序本体永不自修改，仅在首次修改配置时于同目录生成 `th06nc_mod_manager.ini` 保存管理器状态。

## 界面预览

| 主页（方案选择与一键安装） |
| :---: |
| ![主页](docs/screenshot-home.png) |

| 自定义功能（模块开关与预设管理） | 高级设置（参数微调） |
| :---: | :---: |
| ![自定义功能](docs/screenshot-custom.png) | ![高级设置](docs/screenshot-advanced.png) |

## 安装与使用

### 方式一：便携单文件 GUI（推荐）
从 Releases 下载并直接运行 `th06nc_mod_manager.exe`（无需附带其他文件）：
1. 程序会自动定位红魔乡新典游戏目录；若未找到，点击 **「选择文件夹」** 或直接将游戏文件夹 / `th06nc.exe` 拖入窗口；
2. 默认选中 **「完整增强（推荐）」**，点击右下角 **「一键安装并应用」** 即可完成部署；
3. 后续可随时打开管理器切换方案、调整开关，或点击 **「卸载 Mod」** 完整还原原版。

### 方式二：手动部署 / 命令行脚本
- **手动部署**：将 `winmm.dll` 与 `th06nc_mod.ini` 复制到 `th06nc.exe` 同级目录即可；卸载时删除这两个文件（及可选的 `th06nc_mod.log`）。
- **源码脚本**：编译后运行 [install.bat](install.bat)（可传入自定义游戏路径作为参数，如 `install.bat "D:\SteamLibrary\steamapps\common\th06nc"`）；运行 [uninstall.bat](uninstall.bat) 卸载。

- **Windows**：直接从 Steam 启动游戏即可。
- **Steam Deck / Linux (Proton)**：在 Steam 游戏启动选项中添加：
  ```
  WINEDLLOVERRIDES="winmm=n,b" %command%
  ```

## 杀毒软件与 SmartScreen 提示说明

- 本 Mod 采用 `winmm.dll` 代理加载机制，便携安装器 `th06nc_mod_manager.exe` 内嵌了编译好的 `winmm.dll` 资源，且未购买商业代码签名证书。因此首次运行时可能触发 Windows SmartScreen（“Windows 已保护你的电脑”）或部分杀毒软件的启发式误报。
- 本项目 **100% 开源**，所有 Release 二进制文件均由 [GitHub Actions 工作流](.github/workflows/release.yml) 在干净的 `windows-latest` 环境中直接从公开源码自动编译生成，您可以通过 Release 中的 `SHA256SUMS.txt` 与 Actions 构建日志进行核验，或直接下载源码在本地运行 `build.bat` 自行编译。

## 更新日志

- **v1.0.1（2026-12-12）**：适配《东方红魔乡: New Classic》v1.0.8 多仿真引擎架构（`sim_current` / `sim_v10F` 自动隔离兼容），完整支持旧版 `.rpy` 录像回放。
- **v1.0.0（2026-12-02）**：首次正式发布（灵梦/魔理沙双武器合并与双重符卡、255 火力与 4/6/8 子机进化、便携单文件三级 GUI 管理器）。

查看各版本详细改动请见 [CHANGELOG.md](CHANGELOG.md)。

---

## 技术细节与架构

### 实现机制
- **无侵入加载与多引擎兼容**：基于 x64 `winmm.dll` 代理转发（完整转发 181 个系统导出函数）随游戏自动加载，运行时自动发现 `.rdata` 中的版本化仿真引擎注册表（当前主引擎 `sim_current` 与归档录像引擎 `sim_v10F` 等）并分别隔离解析与 Hook，不改动磁盘上的 `th06nc.exe` 或 `.dat` 资源。
- **火力上限与音效/录像机制**：
  - 解锁道具拾取（小 P / 大 P / Full Power `F`）、敌机击破 P 点掉落及右侧 HUD 火力条缩放与 `MAX` 显示判定；
  - 将 `ItemManager` 升级阈值表扩展至 `{8, 16, 32, 48, 64, 80, 96, 128, 190, 255, 999}`，并针对密集火力下游戏 3 槽音效队列偶发吞掉 `se_powerup` 的现象做了保底处理；
  - 上限选择 `255`（`0xFF`）以原生契合原版 `.rpy` 录像头中的单字节 Power 字段，无需改动录像格式。
- **子弹槽防溢出与性能调优**：
  - 灵梦固定按 **封魔针 → 诱导符札 → 主武器** 分配子弹槽，魔理沙固定按 **激光 → 导弹 → 主武器** 分配子弹槽，池压升高时平滑削减主武器频率以防吞弹；
  - 灵梦内置死弹槽位快回收（`HitSparkMaxFrames=2`）与主武器 `1.5×` 弹速倍率，魔理沙激光支持 3 / 4 路同步多激光引擎。
- **GUI 技术栈**：纯原生 C++17 / Win32 / GDI+ 实现，静态链接运行库（`/MT`），支持 Per-Monitor V2 高 DPI 缩放与双缓冲绘制，通过 `RCDATA` 内嵌 `winmm.dll`。

### 源码结构

| 文件 | 职责 |
| :--- | :--- |
| `src/dllmain.cpp` | `winmm.dll` 代理懒加载初始化与 Mod 入口 |
| `src/mod_common.h` | 配置结构体、游戏二进制结构体与 `Player` / `Bullet` / `AnmVm` 偏移定义 |
| `src/mod_config.cpp` | `th06nc_mod.ini` 解析与 `th06nc_mod.log` 运行日志 |
| `src/game_symbols.cpp` | 特征码动态定位（灵梦/魔理沙武器表与符卡、Power 255、升级阈值表与音效保底位点）与跳板 Hook |
| `src/mod_core.cpp` | 核心逻辑（全模式追踪、Power 255、128/190/255 PowerUp 与音效保底、4/6/8 旋转子机、魔理沙武器与双符卡） |
| `src/reimu_features.cpp` | 灵梦 11 级合并火力表、死弹快回收与灵梦双符卡 |
| `src/winmm_proxy.asm` / `winmm.def` | x64 MASM 代理转发桩与完整导出表 |
| `gui/gui_main.cpp` / `gui_installer.cpp` | 便携单文件三级 GUI 管理器（双缓冲 GDI+ 界面、Steam 自动寻路、内嵌 `winmm.dll` 部署与配置读写） |
| `gui/gui_resources.rc` / `gui.manifest` | 应用图标、内嵌 `winmm.dll`、高 DPI 清单与 `VERSIONINFO` 版本资源 |

## 自行编译

需安装 Visual Studio 2022（含「使用 C++ 的桌面开发」x64 工具链与 MASM `ml64`）；`build.bat` 会自动检测已配置的 MSVC 环境或通过 `vswhere.exe` 定位任意版本的 Visual Studio：

```bat
build.bat
```

编译输出：
- `build\winmm.dll`（仅静态依赖 `KERNEL32.dll`）
- `build\th06nc_mod.ini`
- `build\th06nc_mod_manager.exe`（便携单文件，内嵌最新 `winmm.dll`）

## 免责声明与开源协议

- 本项目为东方 Project 同人非官方社区 Mod，与上海爱丽丝幻乐团（Team Shanghai Alice）及《东方红魔乡: New Classic》官方团队无任何关联。
- 本仓库不包含任何游戏本体文件、原版资源或版权素材，仅适配 Steam 正版 `th06nc.exe`。
- 本项目源码基于 [MIT License](LICENSE) 开源。
