# WB2-clock — Ai-WB2 桌面时钟

Ai-WB2 (BL602) + ST7789 **172x320** LCD + LVGL 8 + WiFi + SNTP 的桌面时钟固件。
带 GUI Guider 设计的界面（天气图标、温度/湿度显示）。

---

## 一、只想拿来烧录用（无需任何开发环境）

### 1. 准备固件和工具

- 固件: `build_out/WB2-clock.bin`（编译后生成，约 800KB）
- 烧录工具（任选其一）:
  - 安信可 **BLDevCube**（Windows 图形工具）
  - `bflb_iot_tool`（命令行，SDK 自带，跨平台）
  - 安信可 AiWB2 一键烧录工具

### 2. 接线（软件 SPI）

| ST7789 屏 | WB2 引脚 |
|-----------|---------|
| SCL (SCK) | GPIO 3  |
| SDA (MOSI)| GPIO 12 |
| CS        | GPIO 14 |
| DC        | GPIO 4  |
| RST       | GPIO 17 |
| VCC       | 3.3V    |
| GND       | GND     |

### 3. 烧录步骤

1. 打开烧录工具，芯片选 **BL602**，Flash 大小 **2M**
2. 选择 `WB2-clock.bin`
3. 板子**按住 BOOT 键 → 按一下 RST → 松开 BOOT** 进入下载模式
4. 点烧录，完成

### 4. 使用说明

- 默认 WiFi: SSID `FAE@Seahi`（密码和默认值在 `WB2-clock/xcmd/cfg_store.c` 里改，或用串口 xcmd 命令在线改，easyflash 持久化）
- 串口波特率 115200 可看日志 / 发 xcmd 命令

---

## 二、想自己编译烧录（完整步骤）

### 1. 克隆 SDK

```bash
git clone https://gitee.com/Ai-Thinker-Open/Ai-Thinker-WB2
cd Ai-Thinker-WB2
```

### 2. 拉取子模块（工具链 + 烧录工具，必需！）

```bash
git submodule update --init --recursive
```

### 3. 打一个 SDK 补丁（**必须**，否则图片颜色全错）

`components/stage/lvgl/lv_conf.h` 里 `LV_COLOR_16_SWAP` 官方默认是 `1`，
本项目 GUI Guider 导出的 RGB565 图片是**小端（0）**，需要改成 0：

```bash
sed -i 's/#define LV_COLOR_16_SWAP 1/#define LV_COLOR_16_SWAP 0/' \
    components/stage/lvgl/lv_conf.h
```

### 4. 放项目

二选一：

```bash
# 方式 A（推荐）: 放进 SDK 的 applications 目录，路径自动识别
cp -r WB2-clock applications/xemowo/

# 方式 B: 放任意位置，手动指定 SDK 路径
export BL60X_SDK_PATH=/你的/Ai-Thinker-WB2 路径
```

> SDK 路径解析顺序：环境变量 `BL60X_SDK_PATH` → 上级目录自动探测 → Makefile 里的兜底路径。

### 5. 编译 + 烧录

```bash
cd WB2-clock
./flash.sh                    # 一键: 编译 → 选串口 → 选波特率 → 烧录
./flash.sh --no-sync          # 跳过 GUI 同步（只改代码时用）
./flash.sh /dev/ttyUSB0 921600  # 直接指定，无交互
```

或手动：

```bash
make -j8
make flash SERIAL_PORT=/dev/ttyUSB0 SERIAL_BAUDRATE=921600
```

烧录时**按住 BOOT 再按 RST** 进入下载模式；卡住就重复这一步。

---

## 三、项目结构

```
WB2-clock/
├── Makefile            # 构建入口（SDK 路径自动解析）
├── proj_config.mk      # 芯片/功能配置（2M flash、WiFi、LVGL…）
├── flash.sh            # 一键: 同步UI + 编译 + 选串口/波特率 + 烧录
├── sync_gui.sh         # 从 GUI Guider 同步 UI 代码（仅 UI 开发者用）
├── README.md
└── WB2-clock/          # 源码（目录名必须与外层同名，构建系统要求）
    ├── main.c          # 入口: LCD 驱动(软件SPI) + LVGL + WiFi + SNTP
    ├── custom/         # ⚠ 手写代码，不随 GUI Guider 同步
    │   ├── custom.c/h  # 业务逻辑（天气、控件定制）
    │   └── lv_font_cn.c  # 中文字库
    ├── generated/      # GUI Guider 生成代码（LVGL 9→8 已转换）
    ├── assets/         # 字体/图片
    └── xcmd/           # 串口命令 + easyflash 配置存储
```

## 四、开发者注意事项

- **`custom/` 不会也不该被 GUI Guider 同步**（脚本已禁用），改它直接编辑即可
- **改 UI**: 在 GUI Guider（LVGL 9 项目）里改 → 跑 `./sync_gui.sh`（自动做 LVGL 9→8 API 转换）→ `./flash.sh`
- **只改业务代码**: 直接 `./flash.sh --no-sync`
- GUI Guider 项目位置在 `sync_gui.sh` 顶部 `SRC` 变量里（仅本机有效，别人无需运行）
- 串口权限: Linux 下把用户加进 `dialout` 组：`sudo usermod -aG dialout $USER`

## 五、常见问题

| 现象 | 解决 |
|------|------|
| 烧录卡在等待设备 | 按住 BOOT 再按 RST，重新进入下载模式 |
| 图片颜色全错 | `lv_conf.h` 的 `LV_COLOR_16_SWAP` 必须是 0（见上文补丁） |
| 连不上 WiFi | 检查 easyflash 里的 SSID/密码（cfg_store.c 默认值 / xcmd 修改） |
| 编译报 `BL60X_SDK_PATH` 错误 | 检查 SDK 路径（见"放项目"一节） |
