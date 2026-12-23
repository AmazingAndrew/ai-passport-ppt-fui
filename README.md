<p align="right">
  <a href="README.en.md">English</a> · <strong>简体中文</strong>
</p>

# PPT 翻页笔（FUI 风格）

<p align="center">
  <img src="assets/images/readme-ppt-controller-hero-zh.png" width="100%" alt="PPT翻页笔（FUI风格）工作界面：READY 已连接与 LIVE 放映中">
</p>

<p align="center">
  <a href="https://github.com/AmazingAndrew/ai-passport-ppt-fui/releases/latest"><img src="https://img.shields.io/github/v/release/AmazingAndrew/ai-passport-ppt-fui?style=for-the-badge&amp;label=release&amp;color=FF6A1A" alt="最新 Release"></a>
  <img src="https://img.shields.io/badge/platform-AI%20Passport-0B1016?style=for-the-badge" alt="平台：FoloToy AI Passport">
  <img src="https://img.shields.io/badge/radio-BLE%20HID-1D4ED8?style=for-the-badge" alt="BLE HID">
  <img src="https://img.shields.io/badge/license-MIT-4B5563?style=for-the-badge" alt="MIT 许可">
</p>

> 面向 **FoloToy AI Passport** 的暗色 FUI 风格演示翻页笔：以标准蓝牙键盘
> `PPT-Remote` 广播，无需接收器、适配器或宿主软件，配对一次即可使用。

## 界面

![PPT 翻页笔工作界面：READY、LIVE（下一页）、LIVE（上一页）](assets/images/readme-ppt-controller-screens.png)

*从左到右依次为：`READY`（已连接）、`LIVE`（放映计时中，按 `DOWN` 翻到下一页）、
`LIVE`（放映计时中，按 `UP` 翻到上一页）。*

<details>
<summary>界面分区与状态标签说明</summary>

240 × 320 屏幕是一套暗色 FUI 面板，所有信息集中在一屏：

- **顶部栏** — 蓝牙图标（主机连接前为暗色）、`PPT CTRL` 标题、电量百分比与五段
  电量条（无电量读数时隐藏）。正下方的 2 px 横线是链路指示条：无链路时为空，
  广播配对时为三分之一宽并随配对相位闪烁，连接后按 `WEAK` / `MEDIUM` / `STRONG`
  分别显示三分之一 / 三分之二 / 整条宽度的红 / 琥珀 / 青色填充。
- **翻页面板** — 左右箭头之间是运行中的计时器，下方一行动作文字反馈最近一次按键
  （`STANDBY`、`PREV`、`NEXT`、`START SHOW`、`SEARCHING` 等），再下方是状态标签。
- **链路面板** — 单行：左侧是主机链路文字，右侧是 `SIGNAL` 及
  `STRONG` / `MEDIUM` / `WEAK` 强度文字，基于最近一次 RSSI 采样，采样限速为每 1.5 s
  一次。
- **底部提示栏** — 一行文字，始终提示下一步最有用的操作。

### 屏幕状态

| 状态标签 | 颜色 | 含义 |
| --- | --- | --- |
| `NO PAIR` | 灰色 | 空闲、未广播；按 `OK` 开始配对 |
| `PAIRING` | 橙红色 | 正在以 `PPT-Remote` 广播；在主机连接前链路行按 LVGL 500 ms 相位闪烁 |
| `READY` | 青色 | 主机已连接；方向键与 `OK` 可用 |
| `LIVE` | 绿色 | 主机已连接且翻页计时器运行中 |
| `HOLD DOWN` | 琥珀色 | 已预备解绑组合——3 s 内长按 `DOWN` 执行解绑 |
| `RESET` | 红色 | 正在删除绑定记录；设备随后重启 |
| `BLE ERROR` | 红色 | 蓝牙协议栈初始化失败；只能断电重启恢复 |

</details>

## 为什么顺手

- **三键完成演示** — `UP` / `DOWN` 翻页，`OK` 开始放映并自动计时，长按 `OK` 退出并归零。
- **状态一屏可见** — 顶部链路指示条、翻页计时、状态标签与下一步提示都在同一屏。
- **断线自动回连** — 链路中断或设备重启后自动重新广播，走回电脑旁即可直接重连。

## 快速开始

1. **烧录固件** — 打开 [AI Passport 玩法页面](https://ai-passport.folotoy.cn/plays/3625/)，
   按页面指引直接刷入本玩法；也可从[最新 Release](https://github.com/AmazingAndrew/ai-passport-ppt-fui/releases/latest)
   下载 `FoloToy-AI-Passport-full.bin`，并按 [AI Passport 官方指引](https://ai-passport.folotoy.cn/guides/)
   的步骤手动刷写。
2. **配对** — 开机按一下 `OK`，屏幕进入 `PAIRING`；在电脑蓝牙设置里连接 `PPT-Remote`，
   连上后状态变为 `READY`。
3. **演示** — 单击 `UP` / `DOWN` 翻页，单击 `OK` 开始放映并启动计时，长按 `OK` 退出并归零计时。

## 按键与操作

| 按键 | 动作 | 发送 | 说明 |
| --- | --- | --- | --- |
| `UP` | 短按 | `Left Arrow` | 上一页；左箭头闪烁 800 ms |
| `DOWN` | 短按 | `Right Arrow` | 下一页；右箭头闪烁 800 ms |
| `OK` | 短按 | 开始放映快捷键序列 | 计时器未运行时启动它；再次短按不会重置计时器 |
| `OK` | 长按 | `Escape` | 退出放映；停止并归零计时器 |
| `UP` | 长按 | — | 预备解绑组合，3 s 内有效（状态标签显示 `HOLD DOWN`） |
| `DOWN` | 长按 | — | 仅在预备窗口内：删除 BLE 绑定记录并重启设备 |

- 未连接主机时，`UP` / `DOWN` 短按不会发送任何按键；底部提示会引导用 `OK` 开始配对。
- 快速连点两下按两次单击处理（按键驱动会合并为双击事件，固件按普通单击接受）。
- 若配对失败或被取消，设备会断开半开链路并重新广播，无需断电重启。
- 首次配对成功后，断线（包括重启后）会自动重新广播；要配对新的主机，先长按 `UP`，
  再在 3 s 内长按 `DOWN` 清除配对并重启。

### 开始放映序列

BLE 键盘无法询问主机运行的是哪个系统或哪个演示软件，因此 `OK` 短按会依次发出三组
快捷键，每组之间留出短暂间隔：

1. `F5` — Windows PowerPoint、WPS、LibreOffice Impress
2. `Cmd + Shift + Return` — macOS PowerPoint
3. `Cmd + Option + P` — macOS Keynote

各主机最多只响应其中一组，其余组合在对应平台上没有绑定。这与原 gesture-wand
遥控器使用的序列一致。如果你的演示软件把其中某个组合用作别的功能，请在软件中改键，
或直接用设备上的方向键控制放映。

## 构建与测试

### 预编译固件

每次推送版本标签，GitHub Actions 会运行仓库检查、构建 ESP32-C3 镜像，并把合并后的
`FoloToy-AI-Passport-full.bin` 发布到
[最新 Release](https://github.com/AmazingAndrew/ai-passport-ppt-fui/releases/latest)
（见 [`.github/workflows/build-firmware.yml`](.github/workflows/build-firmware.yml)）。

推荐通过 [AI Passport 玩法页面](https://ai-passport.folotoy.cn/plays/3625/) 直接刷入本玩法。
如需手动刷写，请从[最新 Release](https://github.com/AmazingAndrew/ai-passport-ppt-fui/releases/latest)
下载 `FoloToy-AI-Passport-full.bin`，并按 [AI Passport 官方指引](https://ai-passport.folotoy.cn/guides/)
连接设备、使用官方工具刷入。

> **注意**：烧录该镜像会替换出厂固件，并可能清空已保存的数据；参见
> [固件布局](docs/development/engineering/firmware-layout.zh_CN.md#烧录与已存数据)。

<details>
<summary>命令行刷写（可选）</summary>

如果使用 `esptool` 等命令行工具，这个合并镜像写入偏移 `0x0`：

```bash
esptool.py --chip esp32c3 write_flash 0x0 FoloToy-AI-Passport-full.bin
```

</details>

### 从源码构建

环境要求与上游基线相同：ESP-IDF **v5.5.3**（ESP32-C3）。参见
[环境搭建](docs/development/engineering/environment-setup.zh_CN.md) 与
[构建与测试](docs/development/engineering/build-and-test.zh_CN.md)。

```bash
./tools/validate.sh --all        # 主机测试、仓库检查、固件构建
idf.py build                     # 激活 ESP-IDF 之后
```

`tools/validate.sh --all` 会在 `build/firmware/<hash>/FoloToy-AI-Passport-full.bin`
（同时归档到固件调试包）生成合并镜像，项目构建也会输出
`build/FoloToy-AI-Passport-full.bin`。

刷入时建议通过 [AI Passport 玩法页面](https://ai-passport.folotoy.cn/plays/3625/) 在线刷入；
如需手动刷写，请按 [AI Passport 官方指引](https://ai-passport.folotoy.cn/guides/) 操作。
若使用命令行工具，将镜像写入偏移 `0x0`：

```bash
esptool.py --chip esp32c3 write_flash 0x0 build/FoloToy-AI-Passport-full.bin
```

<details>
<summary>测试详情与模拟器验证范围</summary>

- `tests/test_ppt_timer.c` — 计时器运算、格式化与进位。
- `tests/test_ui_fui_ppt_layout.c` — 240 × 320 下的布局几何、不重叠约束，以及颜色与动作文字映射。
- `tests/test_app_ppt_state.c` — 基于假时钟的完整应用状态机：配对、链路切换、方向键/OK
  反馈、翻页计时器、解绑组合窗口、BLE 失败锁存、电量/RSSI 钳位与断连处理。

静态检查通过 [`.github/workflows/static-checks.yml`](.github/workflows/static-checks.yml)
在 Pull Request 和推送到 `main` 时运行；标签推送则运行上述固件构建与发布流程。

固件行为也在 PassportSim 中验证过（启动、`OK` 配对并用真实广播扫描看到
`PPT-Remote`、解绑预备、空闲/PAIRING/HOLD DOWN 界面）。模拟器的脚本化 BLE central
无法完成 SMP 绑定，因此 `READY` / `LIVE` 的端到端连接仍需在真机上用真实主机验收。

</details>

## 兼容性与限制

- `PPT-Remote` 是 BLE HID 键盘。iPadOS 与桌面系统支持 BLE HID 键盘；原版 iOS 与
  Android 手机不支持，因此不在范围内。
- 电量百分比来自 CW2017 电量计，数值为近似值；读不到电量时电量条隐藏。
- 翻页计时只保存在设备上，每次退出放映都会归零；`OK` 长按是预期的退出方式。
- 三键开始放映序列与 `SIG` 质量阈值（`-55` / `-75` dBm；低于 `-75` 为 `WEAK`，
  超出 `-100..-1` 显示 `--`）固定在固件中，没有设置菜单。

## 致谢

本项目的 FUI 界面布局与交互设计参考了
[folo-ai-passport-gesture-wand](https://github.com/HwzLoveDz/folo-ai-passport-gesture-wand)，
即 AI Passport 原版手势棒演示遥控器。感谢作者分享这一参考设计。
