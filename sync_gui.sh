#!/bin/bash
# 切到脚本所在目录，这样从任何位置运行都生效
cd "$(dirname "$0")"

SRC="/mnt/c/Users/lq950/Documents/GUIGuider-2.0.0/projects/TEST2"
DST="WB2-clock"

# 别人机器上没有 GUI Guider 项目时直接跳过（generated/ 已含最新 UI 代码）
if [ ! -d "$SRC" ]; then
    echo "⚠ 未找到 GUI Guider 项目: $SRC"
    echo "  跳过 GUI 同步（generated/ 已包含最新 UI 代码）"
    exit 0
fi

# ── Generated code ──
cp "$SRC/generated/screens/gg_screen.c"  "$DST/generated/screens/"
cp "$SRC/generated/gui_guider.h"          "$DST/generated/"
cp "$SRC/generated/gg_utils.c"            "$DST/generated/"

# ── Image assets (RGB565 icons) ──
cp "$SRC/generated/assets/images/大气温度_34x34_RGB565.c" \
   "$SRC/generated/assets/images/大气湿度_34x34_RGB565.c" \
   "$DST/generated/assets/images/" 2>/dev/null || true

# Remove old ARGB8888 images (no longer used)
rm -f "$DST/generated/assets/images/大气温度_34x34_ARGB8888.c"
rm -f "$DST/generated/assets/images/大气湿度_34x34_ARGB8888.c"

# ── Image header ──
cp "$SRC/generated/assets/images/gg_image.h" "$DST/generated/assets/images/"

# ── Custom code ──
# 注意：custom/ 是手工维护的用户代码，不随 GUI Guider 同步！
# 曾经从这里覆盖，导致手工修复（image_2、wx_full_name、RGB565 图片）被旧版顶掉

# ═══════════════════════════════════════════
# Fix LVGL 9 → 8 API
# ═══════════════════════════════════════════

# screen / scr
sed -i 's/lv_screen_load_anim_t/lv_scr_load_anim_t/g' "$DST/generated/gui_guider.h"
sed -i 's/lv_screen_load_anim(/lv_scr_load_anim(/g'   "$DST/generated/gg_utils.c"
sed -i 's/lv_screen_load(/lv_scr_load(/g'              "$DST/generated/gg_utils.c"
sed -i 's/lv_screen_active(/lv_scr_act(/g'             "$DST/generated/gg_utils.c"

# image (v9) → img (v8)
sed -i 's/lv_image_create/lv_img_create/g'   "$DST/generated/screens/gg_screen.c"
sed -i 's/lv_image_set_src/lv_img_set_src/g' "$DST/generated/screens/gg_screen.c"
# (custom.c/custom.h 不从这里来，无需 API 修复)

# Generated RGB565 image files: v9→v8 descriptor
for f in "$DST/generated/assets/images/"*.c; do
    [ -f "$f" ] || continue
    sed -i 's/lv_image_dsc_t/lv_img_dsc_t/g'    "$f"
    sed -i 's/LV_COLOR_FORMAT_RGB565/LV_IMG_CF_TRUE_COLOR/g' "$f"
    sed -i 's/LV_COLOR_FORMAT_ARGB8888/LV_IMG_CF_TRUE_COLOR_ALPHA/g' "$f"
    sed -i '/\.header\.magic = LV_IMAGE_HEADER_MAGIC,/d' "$f"
    sed -i '/\.header\.stride = [0-9]\+,/d'              "$f"
    sed -i '/\.header\.flags = [0-9]\+,/d'               "$f"
done

# gg_image.h: LV_IMAGE_DECLARE → LV_IMG_DECLARE
sed -i 's/LV_IMAGE_DECLARE/LV_IMG_DECLARE/g' "$DST/generated/assets/images/gg_image.h"
sed -i 's/LV_IMAGE_DECLARE/LV_IMG_DECLARE/g' "$DST/assets/images/gg_image.h" 2>/dev/null || true

# button
sed -i 's/lv_button_create/lv_btn_create/g' "$DST/generated/screens/gg_screen.c"

# spinner: LVGL 9 → LVGL 8
sed -i 's/lv_spinner_create(\(.*\));/lv_spinner_create(\1, 1000, 60);/' "$DST/generated/screens/gg_screen.c"
sed -i '/lv_spinner_set_anim_params/d' "$DST/generated/screens/gg_screen.c"
sed -i '/lv_obj_set_style_length/d'     "$DST/generated/screens/gg_screen.c"

# fonts: montserratMedium_XX → montserrat_XX, then fix 45→48
sed -i 's/lv_font_montserratMedium_\([0-9]*\)/lv_font_montserrat_\1/g' "$DST/generated/screens/gg_screen.c"
sed -i 's/lv_font_montserrat_45/lv_font_montserrat_48/g'              "$DST/generated/screens/gg_screen.c"

# NULL font → default font
sed -i 's/NULL, LV_PART_MAIN | LV_STATE_DEFAULT/\&lv_font_montserrat_14, LV_PART_MAIN | LV_STATE_DEFAULT/g' "$DST/generated/screens/gg_screen.c"

echo "✔ GUI 代码同步完成"
