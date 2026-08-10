<div align="center">

# ⏰ WB2-clock

<img src="images/clock-banner.svg" alt="WB2-clock" width="860">

**Ai-WB2 桌面时钟 · Desktop Clock on Ai-WB2 (BL602)**

RISC-V 240MHz · ST7789 **172×320** 全彩屏 · LVGL 8 · WiFi + SNTP 自动校时

[![Language](https://img.shields.io/badge/Language-C-blue?style=flat-square&logo=c)](.)
[![Chip](https://img.shields.io/badge/Chip-Ai--WB2_(BL602)-00a4e4?style=flat-square)](.)
[![Screen](https://img.shields.io/badge/Screen-ST7789_172x320-22c55e?style=flat-square)](.)
[![UI](https://img.shields.io/badge/UI-LVGL_8-e91e63?style=flat-square)](.)
[![Network](https://img.shields.io/badge/Network-WiFi%2BSNTP-8b5cf6?style=flat-square)](.)
[![Platform](https://img.shields.io/badge/Platform-Windows%20%E2%80%A2%20Linux%20%E2%80%A2%20WSL-0ea5e9?style=flat-square)](.)
[![Release](https://img.shields.io/badge/Release-v1.0.0-22d3ee?style=flat-square)](https://github.com/XEMOWO/ai-wb2-clock/releases)

</div>

一个用 **Ai-WB2 (BL602)** 做的桌面时钟：GUI Guider 设计的 LVGL 界面、天气图标、
大气温湿度显示、WiFi 连网 + SNTP 自动校时，配置通过串口命令随时改、断电不丢。

*An LVGL desktop clock on Ai-WB2: weather icons, temp/humidity, WiFi + SNTP
auto-sync, configurable via UART commands with flash persistence.*

---

## ✨ 特性 / Features

| 🇨🇳 中文 | 🇬🇧 English |
|---------|------------|
| 🖥️ 172×320 全彩 LCD（软件 SPI） | Full-color 172×320 LCD (software SPI) |
| 🎨 GUI Guider 设计的 LVGL 8 界面 | GUI Guider designed UI on LVGL 8 |
| 🌤️ 天气图标 + 大气温湿度显示 | Weather icons + temperature / humidity |
| 📶 WiFi + SNTP 自动校时 | WiFi + SNTP automatic time sync |
| ⌨️ xcmd 串口命令，在线改 WiFi / 城市 | xcmd UART commands — WiFi / city on the fly |
| 💾 easyflash 持久化，断电不丢 | easyflash persistence — survives power-off |
| 🪟 Windows 一键烧录（零安装） | One-click Windows flashing (zero install) |

---

## 🔌 接线 / Wiring

| ST7789 屏 | WB2 引脚 | | ST7789 屏 | WB2 引脚 |
|-----------|---------|---|-----------|---------|
| SCL (SCK) | **GPIO 3** | | VCC       | **3.3V** |
| SDA (MOSI)| **GPIO 12** | | GND       | **GND** |
| CS        | **GPIO 14** | | DC        | **GPIO 4** |
| RST       | **GPIO 17** | | —         | —       |

> ⚠️ 接错线不会烧板，但 **VCC/GND 千万别反接**。
> ⚠️ Wrong pins won't damage the board — but never reverse **VCC/GND**.

---

## 🚀 快速开始 / Quick Start

### 方法一：Windows 原生 — 一键烧录（零安装）

| 步骤 | 操作 |
|------|------|
| 1️⃣ | 下载 [Releases](https://github.com/XEMOWO/ai-wb2-clock/releases) 里的 **WB2-clock.zip**（完整发行包，工具全内置） |
| 2️⃣ | 解压 → 打开 `Windows烧录/` → **双击 `一键烧录.bat`** |
| 3️⃣ | 输入串口号（设备管理器看，如 `COM3`） |
| 4️⃣ | 提示时**按住 BOOT → 按一下 RST → 松开 BOOT** |
| 5️⃣ | 自动烧完，开机！ |

> 包内已内置烧录工具 + 70+ 型号 flash 配置，**什么都不用装**。
> *Tools & 70+ flash configs included — **nothing to install**.*

### 方法二：Linux / WSL — 一键脚本

```bash
./flash.sh                     # 编译 → 选串口 → 选波特率 → 烧录
./flash.sh /dev/ttyUSB0 921600 # 直接指定，无交互
./flash.sh --no-sync           # 只改代码，跳过 UI 同步
```

> 串口权限（一次）：`sudo usermod -aG dialout $USER`
> 卡住时：**按住 BOOT → 按 RST** 重新进入下载模式。

### 方法三：从源码编译（开发）

```bash
git clone https://github.com/XEMOWO/ai-wb2-clock
cd ai-wb2-clock

make -j8                       # 只编译
make flash SERIAL_PORT=/dev/ttyUSB0 SERIAL_BAUDRATE=921600
```

---

<details>
<summary><b>🧰 用官方 SDK 自己搭环境</b>（点击展开）</summary>

1. **克隆 SDK + 子模块**

```bash
git clone https://gitee.com/Ai-Thinker-Open/Ai-Thinker-WB2
cd Ai-Thinker-WB2
git submodule update --init --recursive    # 工具链 + 烧录工具，必需！
```

2. **打一个必须的补丁**（否则图片颜色全错）

GUI Guider 导出的 RGB565 图片是小端，而 SDK 默认 `LV_COLOR_16_SWAP=1`：

```bash
sed -i 's/#define LV_COLOR_16_SWAP 1/#define LV_COLOR_16_SWAP 0/' \
    components/stage/lvgl/lv_conf.h
```

3. **放项目**（二选一）

```bash
# A（推荐）: 放进 SDK applications，路径自动识别
cp -r WB2-clock applications/xemowo/

# B: 任意位置，手动指定 SDK 路径
export BL60X_SDK_PATH=/你的/Ai-Thinker-WB2 路径
```

> SDK 路径解析：环境变量 `BL60X_SDK_PATH` → 上级目录自动探测 → Makefile 兜底。

4. **烧录时**：芯片选 **BL602**，Flash **2M**，选 `build_out/WB2-clock.bin`。

</details>

---

## 📁 项目结构 / Structure

```
WB2-clock/
├── Makefile              # 构建入口（SDK 路径自动解析）
├── proj_config.mk        # 芯片/功能配置（2M flash、WiFi、LVGL…）
├── flash.sh              # 一键: 同步UI + 编译 + 选串口/波特率 + 烧录
├── sync_gui.sh           # GUI Guider → 项目同步（仅 UI 开发者）
├── Windows烧录/           # Windows 零安装一键烧录（工具全内置）
└── WB2-clock/            # 源码（目录名必须与外层同名）
    ├── main.c            # 入口: LCD(软件SPI) + LVGL + WiFi + SNTP
    ├── custom/           # ⚠ 手写代码，不随 GUI Guider 同步
    │   ├── custom.c/h    # 业务逻辑（天气、控件定制）
    │   └── lv_font_cn.c  # 中文字库
    ├── generated/        # GUI Guider 生成（LVGL 9→8 已转换）
    ├── assets/           # 字体/图片
    └── xcmd/             # 串口命令 + easyflash 配置存储
```

---

## ⚙️ 配置 / Configuration

| 配置项 | 默认值 | 改哪里 |
|--------|--------|--------|
| WiFi SSID | `FAE@Seahi` | `WB2-clock/xcmd/cfg_store.c` 的 `DEFAULT_SSID`，或串口 xcmd 在线改 |
| WiFi 密码 | `fae12345678` | `DEFAULT_PWD` |
| 城市（天气） | `440306` 深圳宝安 | `DEFAULT_CITY` |
| 串口（日志/xcmd） | 115200 8N1 | 硬件连接 |

> 配置存 flash（easyflash），在线改完重启不丢。串口命令列表见 `xcmd/`。

---

## 🧑‍💻 开发者注意事项 / For Developers

- **`custom/` 不会也不该被 GUI Guider 同步**（脚本已禁用），直接编辑即可
- **改 UI**：GUI Guider（LVGL 9）改 → `./sync_gui.sh`（自动 LVGL 9→8 转换）→ `./flash.sh`
- **只改业务代码**：`./flash.sh --no-sync`
- GUI Guider 工程路径在 `sync_gui.sh` 顶部 `SRC` 变量（仅本机有效）

---

## ❓ FAQ

| 现象 | 解决 |
|------|------|
| 烧录卡在等待设备 | 按住 **BOOT** 再按 **RST**，重新进入下载模式 |
| 图片颜色全错 | `lv_conf.h` 里 `LV_COLOR_16_SWAP` 必须是 **0**（见补丁） |
| 连不上 WiFi | 检查 SSID/密码（`cfg_store.c` 默认值 / xcmd 修改） |
| 编译报 `BL60X_SDK_PATH` 错误 | 检查 SDK 路径（见"用官方 SDK 搭环境"） |
| 设备管理器看不到串口 | 装 **CH340 驱动**，重新插拔 |
| 报 `BFLB FLASH MATCH TYPE FAIL` | 日志 `readdata: b'xxxxxxxx'` 取前 6 位（如 `5e4016`），在 `Windows烧录/utils/flash/bl602/` 复制一个 `.conf` 改名为 `<型号>_<前6位>.conf` |

---

<div align="center">

**喜欢的话点个 ⭐ Star 支持一下！**
*If you like it, give it a ⭐!*

</div>
