#
# WB2-clock2 — ST7789 172x320 LCD + LVGL + WiFi + SNTP
#

PROJECT_NAME := WB2-clock2
PROJECT_PATH := $(abspath .)
PROJECT_BOARD := evb
export PROJECT_PATH PROJECT_BOARD

-include ./proj_config.mk

# SDK 路径解析（发给别人时无需改代码）:
#   1. 环境变量 BL60X_SDK_PATH 优先
#   2. 否则探测上级目录是否是 SDK 树（项目放在 SDK 的 applications/ 下时生效）
#   3. 都找不到时用下面的兜底路径（本机开发路径；别人用请改这一行或设环境变量）
ifndef BL60X_SDK_PATH
BL60X_SDK_PATH ?= $(abspath $(CURDIR)/../../..)
ifeq ("$(wildcard $(BL60X_SDK_PATH)/make_scripts_riscv/project.mk)","")
BL60X_SDK_PATH := /home/xemowo/Ai-Thinker-WB2
endif
endif

COMPONENTS_NETWORK := sntp dns_server
COMPONENTS_BLSYS   := bltime blfdt blmtd blota bloop loopadc looprt loopset
COMPONENTS_VFS     := romfs
COMPONENTS_LVGL    := lvgl lv_srcs draw extra extra_themes extra_layouts extra_libs extra_others extra_widgets

INCLUDE_COMPONENTS += freertos_riscv_ram bl602 bl602_std newlibc wifi wifi_manager wpa_supplicant bl_os_adapter wifi_hosal hosal mbedtls_lts lwip lwip_dhcpd vfs yloop utils cli blog blog_testc blcrypto_suite
INCLUDE_COMPONENTS += easyflash4 coredump rfparam_adapter_tmp
INCLUDE_COMPONENTS += $(COMPONENTS_NETWORK)
INCLUDE_COMPONENTS += $(COMPONENTS_BLSYS)
INCLUDE_COMPONENTS += $(COMPONENTS_VFS)
INCLUDE_COMPONENTS += $(COMPONENTS_LVGL)
INCLUDE_COMPONENTS += cjson
INCLUDE_COMPONENTS += $(PROJECT_NAME)

# mbedtls 每个 SSL 连接默认 in/out 各 16KB(共 32KB), aos 堆只剩 ~22.7KB 时
# mbedtls_ssl_setup 分配失败 -> 和风 HTTPS 失败。缩到 8KB/方向, 见 mbedtls_user_config.h
EXTRA_CFLAGS += -D MBEDTLS_USER_CONFIG_FILE=\"mbedtls_user_config.h\"
# NTP 重同步周期: 默认 1 小时 → 60 秒(离线走时校准需要较密的对时点)
EXTRA_CFLAGS += -D SNTP_UPDATE_DELAY=60000

include $(BL60X_SDK_PATH)/make_scripts_riscv/project.mk
