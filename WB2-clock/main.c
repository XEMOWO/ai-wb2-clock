/**
 * @brief WB2-clock — ST7789V 172x320 + LVGL + WiFi + SNTP 时间
 */
#include <stdio.h>
#include <string.h>
#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include "bl_sys.h"
#include "lvgl.h"
#include <hosal_gpio.h>
#include <hosal_timer.h>
#include <bl602.h>
#include <bl602_spi.h>
#include <bl602_glb.h>
#include <bl602_gpio.h>
#include <aos/yloop.h>
#include <aos/kernel.h>
#include <lwip/tcpip.h>
#include <wifi_mgmr_ext.h>
#include <hal_wifi.h>
#include <sntp.h>
#include <utils_time.h>

#include "gui_guider.h"
#include "gg_utils.h"
#include "custom.h"
#include "wx_icons.h"   /* TEST 字体 */
#include "xcmd.h"
#include "cfg_store.h"
#include "img_upload.h" /* 壁纸层(img_wall_attach/show) */

#define W  320
#define H  220
#define OX 0
#define OY 30
#define PIN_SCL 3
#define PIN_SDA 12
#define PIN_CS  14
#define PIN_DC  4
#define PIN_RST 17

static hosal_gpio_dev_t cs,dc,rst;

/* 硬件 SPI0 轮询模式: SCL=GPIO3(SCLK) SDA=GPIO12(MOSI), CS/DC/RST 仍由 GPIO 软件控制。
 * 注意: 不能走 hosal_spi_send —— 该路径中断驱动, 本芯片 ROM 构建下 SPI IRQ 不触发,
 * 会永久死锁; 这里用 bl602_std 寄存器级轮询 API (与已验证的 Arduino SPI 库同方案)。 */
static void spi_init(void)
{
    GLB_GPIO_Type pins[3];
    SPI_CFG_Type spicfg;
    SPI_FifoCfg_Type fifocfg;

    pins[0] = GLB_GPIO_PIN_3;   /* SCK  */
    pins[1] = GLB_GPIO_PIN_12;  /* MOSI */
    pins[2] = GLB_GPIO_PIN_17;  /* MISO (不用; RST 只在开机复位一次) */
    GLB_GPIO_Func_Init(GPIO_FUN_SPI, pins, 3);
    GLB_Set_SPI_0_ACT_MOD_Sel(GLB_SPI_PAD_ACT_AS_MASTER);

    GLB_AHB_Slave1_Reset(BL_AHB_SLAVE1_SPI);
    /* 8MHz → 40MHz: 全屏 121600B 刷新从 ~121ms 降到 ~24ms(5 倍),
     * 动画/时钟翻页都更丝滑; ST7789 标称 62MHz+, 40MHz 余量充足 */
    SPI_SetClock(SPI_ID_0, 40000000);
    SPI_SetDeglitchCount(SPI_ID_0, 0x2);

    memset(&spicfg, 0, sizeof(spicfg));
    spicfg.deglitchEnable   = DISABLE;
    spicfg.continuousEnable = ENABLE;
    spicfg.byteSequence     = SPI_BYTE_INVERSE_BYTE0_FIRST;
    spicfg.bitSequence      = SPI_BIT_INVERSE_MSB_FIRST;
    spicfg.frameSize        = SPI_FRAME_SIZE_32;
    spicfg.clkPhaseInv      = SPI_CLK_PHASE_INVERSE_0;   /* MODE0: 与原 bit-bang 相位一致 */
    spicfg.clkPolarity      = SPI_CLK_POLARITY_LOW;
    SPI_Init(SPI_ID_0, &spicfg);
    SPI_Disable(SPI_ID_0, SPI_WORK_MODE_MASTER);
    SPI_IntMask(SPI_ID_0, SPI_INT_ALL, MASK);   /* 轮询模式: 屏蔽中断 */

    fifocfg.txFifoThreshold = 1;
    fifocfg.rxFifoThreshold = 1;
    fifocfg.txFifoDmaEnable = DISABLE;
    fifocfg.rxFifoDmaEnable = DISABLE;
    SPI_FifoConfig(SPI_ID_0, &fifocfg);

    SPI_Enable(SPI_ID_0, SPI_WORK_MODE_MASTER);
}
static void _cmd(uint8_t c){ hosal_gpio_output_set(&dc,0);hosal_gpio_output_set(&cs,0);SPI_Send_8bits(SPI_ID_0,&c,1,SPI_TIMEOUT_ENABLE);hosal_gpio_output_set(&cs,1); }
static void _dat(uint8_t d){ hosal_gpio_output_set(&dc,1);hosal_gpio_output_set(&cs,0);SPI_Send_8bits(SPI_ID_0,&d,1,SPI_TIMEOUT_ENABLE);hosal_gpio_output_set(&cs,1); }
static void _win(uint16_t x1,uint16_t y1,uint16_t x2,uint16_t y2){
    x1+=OX;x2+=OX;
    _cmd(0x2A);_dat(x1>>8);_dat(x1);_dat(x2>>8);_dat(x2);
    _cmd(0x2B);_dat((y1+OY)>>8);_dat(y1+OY);_dat((y2+OY)>>8);_dat(y2+OY);
    _cmd(0x2C);
}
static void my_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color){
    _win(area->x1,area->y1,area->x2,area->y2);
    hosal_gpio_output_set(&dc,1);hosal_gpio_output_set(&cs,0);
    uint32_t w=(uint32_t)(area->x2-area->x1+1);
    uint32_t h=(uint32_t)(area->y2-area->y1+1);
    uint8_t *p=(uint8_t*)color;
    /* LVGL buffer 小端(SWAP=0), ST7789 要高字节在前: 逐行交换后整行 SPI 发送 */
    static uint8_t line[W*2];
    for(uint32_t y=0;y<h;y++){
        for(uint32_t x=0;x<w;x++){ line[x*2]=p[1]; line[x*2+1]=p[0]; p+=2; }
        SPI_Send_8bits(SPI_ID_0,line,w*2,SPI_TIMEOUT_ENABLE);
    }
    hosal_gpio_output_set(&cs,1);
    lv_disp_flush_ready(drv);
}
static void tick_cb(void *arg){ lv_tick_inc(1); }
gg_ui_t guider_ui;
SemaphoreHandle_t lvgl_mutex;   /* weather.c 共享 */
int g_wall_vis = 0;             /* 图播放: 当前是否只显示壁纸(xcmd 上传完成时置 1) */
char g_time_str[32] = "Connecting...";

static void lcd_init(void)
{
    cs.config =OUTPUT_PUSH_PULL;cs.port =PIN_CS; hosal_gpio_init(&cs);
    dc.config =OUTPUT_PUSH_PULL;dc.port =PIN_DC; hosal_gpio_init(&dc);
    rst.config=OUTPUT_PUSH_PULL;rst.port=PIN_RST;hosal_gpio_init(&rst);
    hosal_gpio_output_set(&cs,1);hosal_gpio_output_set(&dc,1);
    hosal_gpio_output_set(&rst,0);vTaskDelay(50);
    hosal_gpio_output_set(&rst,1);vTaskDelay(150);
    spi_init();                 /* RST 一次性复位已完成, GPIO3/12/17 复用为 SPI0 */
    _cmd(0x01);vTaskDelay(150);_cmd(0x11);vTaskDelay(120);
    _cmd(0x36);_dat(0x60);_cmd(0x3A);_dat(0x55);
    {uint8_t d[]={0x0C,0x0C,0x00,0x33,0x33};_cmd(0xB2);for(int i=0;i<5;i++)_dat(d[i]);}
    _cmd(0xB7);_dat(0x35);_cmd(0xBB);_dat(0x19);_cmd(0xC0);_dat(0x2C);
    _cmd(0xC2);_dat(0x01);_cmd(0xC3);_dat(0x12);_cmd(0xC4);_dat(0x20);
    _cmd(0xC6);_dat(0x0F);_cmd(0xD0);_dat(0xA4);_dat(0xA1);
    {uint8_t d[]={0xD0,0x00,0x02,0x07,0x0A,0x28,0x32,0x44,0x42,0x06,0x0E,0x12,0x14,0x17};_cmd(0xE0);for(int i=0;i<14;i++)_dat(d[i]);}
    {uint8_t d[]={0xD0,0x00,0x02,0x07,0x0A,0x28,0x31,0x54,0x47,0x0E,0x1C,0x17,0x1B,0x1E};_cmd(0xE1);for(int i=0;i<14;i++)_dat(d[i]);}
    _cmd(0x21);_cmd(0x13);_cmd(0x29);vTaskDelay(50);
    _cmd(0x2A);_dat(0);_dat(0);_dat(0x01);_dat(0x3F);
    _cmd(0x2B);_dat(0);_dat(0);_dat(0x01);_dat(0x3F);
    _cmd(0x2C);hosal_gpio_output_set(&dc,1);hosal_gpio_output_set(&cs,0);
    static uint8_t zeros[1024];
    for(uint32_t i=0;i<320*320*2;i+=sizeof(zeros))
        SPI_Send_8bits(SPI_ID_0,zeros,sizeof(zeros),SPI_TIMEOUT_ENABLE);
    hosal_gpio_output_set(&cs,1);
}


/* ===== 天气轮询(双源: 高德/和风) 见 custom/weather.c ===== */

/* ===== Claude Code 状态灯 =====
 * 状态由串口 #XLAMP 命令推送(EXE 端读取状态文件后下发):
 *   0=黄色呼吸 1/2=黄色常亮 3=绿色常亮 4=红色常亮
 * #XMON 控制开关, 关闭时恢复默认蓝
 */

/* ---- 数字翻页动画: 每位数独立 label, 在透明裁剪容器内上下滚动; 背景框不动 ---- */
typedef struct {
    lv_obj_t *clip;   /* 裁剪容器: 一位数字宽 × 框高, 透明 */
    lv_obj_t *lbl;    /* 数字 label */
    int32_t   y0;     /* label 静止位置(容器内垂直居中) */
    int32_t   lh;     /* 字高, 滚动距离 */
    char      cur;    /* 当前数字 */
    char      newch;  /* 翻页中的新数字 */
} digit_t;

static digit_t dh1,dh2,dm1,dm2,ds1,ds2;   /* 时十位/时个位/分十位/.../秒个位 */

static void dig_out_cb(void *var, int32_t v){ lv_obj_set_y(var,v); }
static void dig_in_cb (void *var, int32_t v){ lv_obj_set_y(var,v); }

/* 排版: 个位起点固定在框中心, 十位起点 = 中心 - 十位宽度。
 * 个位变化不影响任何 x, 只有十位变化时才重排 */
static void relayout_all(void)
{
    lv_coord_t w;
    w = lv_font_get_glyph_width(&lv_font_montserrat_48, dh1.cur, 0);
    lv_obj_set_x(dh1.lbl, lv_obj_get_width(guider_ui.screen.Hours) / 2 - w);
    lv_obj_set_x(dh2.lbl, lv_obj_get_width(guider_ui.screen.Hours) / 2);

    w = lv_font_get_glyph_width(&lv_font_montserrat_48, dm1.cur, 0);
    lv_obj_set_x(dm1.lbl, lv_obj_get_width(guider_ui.screen.seconds) / 2 - w);
    lv_obj_set_x(dm2.lbl, lv_obj_get_width(guider_ui.screen.seconds) / 2);

    w = lv_font_get_glyph_width(&lv_font_montserrat_48, ds1.cur, 0);
    lv_obj_set_x(ds1.lbl, lv_obj_get_width(guider_ui.screen.minutes) / 2 - w);
    lv_obj_set_x(ds2.lbl, lv_obj_get_width(guider_ui.screen.minutes) / 2);
}

static void dig_phase2(lv_anim_t *a)
{
    digit_t *d = (digit_t*)lv_anim_get_user_data(a);
    char buf[2]; buf[0]=d->newch; buf[1]=0;
    lv_label_set_text(d->lbl, buf);
    relayout_all();                 /* 新数字宽度可能不同, 重新居中 */
    lv_anim_t in;
    lv_anim_init(&in);
    lv_anim_set_var(&in, d->lbl);
    lv_anim_set_exec_cb(&in, dig_in_cb);
    lv_anim_set_values(&in, d->y0 + d->lh, d->y0);
    lv_anim_set_time(&in, 140);
    lv_anim_set_path_cb(&in, lv_anim_path_ease_out);
    lv_anim_start(&in);
}

static void digit_update(digit_t *d, char ch)
{
    if(d->cur == ch) return;
    d->cur   = ch;              /* 先记录, 动画期间不重复触发 */
    if (!g_cfg.clock_anim) {    /* 直接切换模式: 换字+重排, 无滚动动画 */
        char buf[2]; buf[0]=ch; buf[1]=0;
        lv_label_set_text(d->lbl, buf);
        relayout_all();
        return;
    }
    d->newch = ch;
    lv_anim_t out;
    lv_anim_init(&out);
    lv_anim_set_var(&out, d->lbl);
    lv_anim_set_exec_cb(&out, dig_out_cb);
    lv_anim_set_values(&out, d->y0, d->y0 - d->lh);
    lv_anim_set_time(&out, 100);
    lv_anim_set_path_cb(&out, lv_anim_path_ease_in);
    lv_anim_set_ready_cb(&out, dig_phase2);
    lv_anim_set_user_data(&out, d);
    lv_anim_start(&out);
}

/* 在时间框上方叠一个数字位: idx 仅用于区分, 布局由 relayout_all 统一按实际宽度排 */
static void digit_create(digit_t *d, lv_obj_t *ta, int idx)
{
    (void)idx;
    d->clip = lv_obj_create(lv_obj_get_parent(ta));
    lv_obj_remove_style_all(d->clip);
    lv_obj_set_pos(d->clip, lv_obj_get_x(ta), lv_obj_get_y(ta));
    lv_obj_set_size(d->clip, lv_obj_get_width(ta), lv_obj_get_height(ta));

    d->lbl = lv_label_create(d->clip);
    lv_obj_set_style_text_font(d->lbl, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(d->lbl, lv_color_black(), 0);
    lv_label_set_text(d->lbl, "0");
    d->lh = lv_font_get_line_height(&lv_font_montserrat_48);
    d->y0 = (lv_obj_get_height(ta) - d->lh) / 2;   /* 垂直居中 */
    lv_obj_set_y(d->lbl, d->y0);
    d->cur = '0';
}

static void mon_task(void *pv)
{
    int8_t last = -2;            /* 上次渲染的状态 */
    uint8_t blink_on = 1;        /* 闪烁相位 */

    vTaskDelay(pdMS_TO_TICKS(3000));
    while (1) {
        if (!g_cfg.mon_on) {
            if (last != -2) {   /* 关闭: 恢复默认蓝 */
                xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
                lv_obj_set_style_bg_color(guider_ui.screen.label_1,
                    lv_color_hex(0x2196f3), LV_PART_MAIN | LV_STATE_DEFAULT);
                lv_obj_set_style_bg_opa(guider_ui.screen.label_1,
                    LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
                xSemaphoreGive(lvgl_mutex);
                last = -2;
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        int8_t st = g_lamp_status;
        if (st != last) {       /* 状态变化: 重设颜色 */
            last = st;
            uint32_t color = 0x607D8B;   /* 灰: 无状态推送 */
            if (st == 0) {
                color = 0xFFC107;        /* 黄: 透明度由本任务闪烁控制 */
            } else if (st == 1 || st == 2) {
                color = 0xFFC107;        /* 黄常亮 */
            } else if (st == 3) {
                color = 0x4CAF50;        /* 绿 */
            } else if (st == 4) {
                color = 0xF44336;        /* 红 */
            }
            xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
            lv_obj_set_style_bg_color(guider_ui.screen.label_1,
                lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
            if (st != 0)   /* 闪烁时透明度由本任务控制, 不覆盖 */
                lv_obj_set_style_bg_opa(guider_ui.screen.label_1,
                    LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
            xSemaphoreGive(lvgl_mutex);
        }
        if (st == 0) {      /* 思考中: 500ms 精确翻转明暗 (任务延时, 不依赖主循环) */
            blink_on = !blink_on;
            xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
            lv_obj_set_style_bg_opa(guider_ui.screen.label_1,
                blink_on ? LV_OPA_COVER : (uint8_t)15, LV_PART_MAIN | LV_STATE_DEFAULT);
            xSemaphoreGive(lvgl_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

/* ===== SNTP 获取时间 ===== */
static void sntp_start(void *arg)
{
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, "ntp.aliyun.com");
    sntp_init();
}

static void sntp_task(void *pv)
{
    tcpip_callback(sntp_start, NULL);
    vTaskDelay(pdMS_TO_TICKS(3000));
    while(1){
        uint32_t sec=0,frag=0;
        sntp_get_time(&sec,&frag);
        if(sec>1000000000){
            utils_time_date_t d;
            utils_time_date_from_epoch(sec+8*3600,&d);
            snprintf(g_time_str,sizeof(g_time_str),
                "%04d-%02d-%02d %02d:%02d:%02d",
                d.ntp_year,d.ntp_month,d.ntp_date,
                d.ntp_hour,d.ntp_minute,d.ntp_second);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* ===== WiFi ===== */
static wifi_conf_t wconf={.country_code="CN"};
static uint8_t svc_started=0;   /* GOT_IP 服务守卫,防重连后重复建任务 */
static void wifi_connect(char *s,char *p){
    wifi_interface_t iface=wifi_mgmr_sta_enable();
    wifi_mgmr_sta_connect(iface,s,p,NULL,NULL,0,0);
}

/* label_1_copy 网络状态纯色: 红=未连接 绿=已连接 */
static void set_net_color(uint32_t c)
{
    xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
    lv_obj_set_style_bg_color(guider_ui.screen.label_1_copy,
        lv_color_hex(c), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(guider_ui.screen.label_1_copy,
        LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    xSemaphoreGive(lvgl_mutex);
}

static void wifi_cb(input_event_t *ev,void *pv){
    switch(ev->code){
        case CODE_WIFI_ON_INIT_DONE:
            wifi_mgmr_start_background(&wconf); break;
        case CODE_WIFI_ON_MGMR_DONE:
            wifi_connect(g_cfg.ssid,g_cfg.pwd); break;
        case CODE_WIFI_ON_GOT_IP:
            printf("[WiFi] GOT IP\r\n");
            xcmd_send_event("GOT_IP",xcmd_ip_str());
            set_net_color(0x4CAF50);                /* 绿: 已连接 */
            if(!svc_started){
                svc_started=1;
                xTaskCreate(sntp_task,"sntp",1024*2,NULL,15,NULL);
                if (xTaskCreate(weather_task,"wx",1024*3,NULL,5,NULL) != pdPASS)
                    printf("[WX] task create fail\r\n"); /* mbedtls 上下文在堆上, 3KB 栈够 */
            }
            break;
        case CODE_WIFI_ON_DISCONNECT:
            xcmd_send_event("WIFI_DISCONNECT",g_cfg.ssid);
            set_net_color(0xF44336);                /* 红: 未连接 */
            break;
        default: break;
    }
}
/* 时钟屏背景应用(开机 cfg_load 后调用; #XBG 串口命令也会调用):
 * guider screen 创建时未设背景(默认白), 且换屏后 lv_scr_act 的黑底已失效,
 * 背景色必须直接设置在 screen 自身。样式: 0=纯色(c1) 1=水平渐变 2=垂直渐变 */
void bg_apply(void)
{
    lv_obj_set_style_bg_color(guider_ui.screen.screen, lv_color_hex(g_cfg.bg_c1), 0);
    lv_obj_set_style_bg_opa(guider_ui.screen.screen, LV_OPA_COVER, 0);
    if (g_cfg.bg_dir == 0) {
        lv_obj_set_style_bg_grad_dir(guider_ui.screen.screen, LV_GRAD_DIR_NONE, 0);
    } else {
        lv_obj_set_style_bg_grad_dir(guider_ui.screen.screen,
                                     g_cfg.bg_dir == 1 ? LV_GRAD_DIR_HOR : LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_grad_color(guider_ui.screen.screen, lv_color_hex(g_cfg.bg_c2), 0);
    }
}

static void wifi_entry(void *pv){
    aos_register_event_filter(EV_WIFI,wifi_cb,NULL);
    hal_wifi_start_firmware_task();
    aos_post_event(EV_WIFI,CODE_WIFI_ON_INIT_DONE,0);
    vTaskDelete(NULL);
}

void main(void)
{
    lvgl_mutex = xSemaphoreCreateMutex();
    bl_sys_init();
    printf("TEST4 start, heap=%lu\r\n",(unsigned long)xPortGetFreeHeapSize());

    lcd_init();
    printf("LCD ok, heap=%lu\r\n",(unsigned long)xPortGetFreeHeapSize());
    printf("CPU clock=%uMHz\r\n", (unsigned)(BL_RD_WORD(0x4000F108) / 1000000));

    lv_init();
    static lv_disp_draw_buf_t dbuf;
    static lv_color_t buf1[W*20];
    lv_disp_draw_buf_init(&dbuf,buf1,NULL,W*20);
    static lv_disp_drv_t drv;
    lv_disp_drv_init(&drv);
    drv.hor_res=W;drv.ver_res=H;drv.flush_cb=my_flush;drv.draw_buf=&dbuf;
    lv_disp_drv_register(&drv);
    lv_obj_set_style_bg_color(lv_scr_act(),lv_color_black(),0);
    lv_obj_set_style_bg_opa(lv_scr_act(),LV_OPA_COVER,0);

    static hosal_timer_dev_t tdev={
        .config={.cb=tick_cb,.period=1000,.reload_mode=TIMER_RELOAD_PERIODIC},.port=0};
    hosal_timer_init(&tdev);hosal_timer_start(&tdev);

    setup_ui(&guider_ui);
    custom_init(&guider_ui);
    set_net_color(0xF44336);                /* 初始: 红(未连接) */

    /* 时间数字改由叠层 digit 显示(翻页动画), 清掉 textarea 原文本, 背景框保留 */
    lv_textarea_set_text(guider_ui.screen.Hours,"");
    lv_textarea_set_text(guider_ui.screen.seconds,"");
    lv_textarea_set_text(guider_ui.screen.minutes,"");
    digit_create(&dh1, guider_ui.screen.Hours,   0);
    digit_create(&dh2, guider_ui.screen.Hours,   1);
    digit_create(&dm1, guider_ui.screen.seconds, 0);
    digit_create(&dm2, guider_ui.screen.seconds, 1);
    digit_create(&ds1, guider_ui.screen.minutes, 0);
    digit_create(&ds2, guider_ui.screen.minutes, 1);
    relayout_all();                 /* 初始按 "00" 排版 */

    printf("UI ok, heap=%lu\r\n",(unsigned long)xPortGetFreeHeapSize());
    printf("[MEM] Flash: ~791KB used / 2MB | RAM free heap: %lu B\r\n",
           (unsigned long)xPortGetFreeHeapSize());

    lv_obj_set_style_text_font(guider_ui.screen.textarea_5,&TEST,0);

    /* 串口命令协议 + flash 配置(此前 lcd_init 的延时已让 yloop 完成 vfs/easyflash 初始化) */
    cfg_load(&g_cfg);
    bg_apply();                     /* 时钟屏背景: 默认淡蓝→淡紫垂直渐变, 可 #XBG 修改 */
    xcmd_init();

    /* 壁纸层(全屏最底层): 串口上传的图片; 开机默认显示时钟,
     * 壁纸由图播放轮播(#XWALL 开启)切换; 已上传过图则开机先绑定 XIP
     * 图源(否则 img_wall_set_vis 显示的是无图源的空对象) */
    img_wall_attach(lv_scr_act());
    if (g_cfg.wall_valid) img_wall_bind();


    /* WiFi + SNTP + Weather */
    tcpip_init(NULL,NULL);
    xTaskCreate(mon_task,"mon",1024*2,NULL,5,NULL);
    xTaskCreate(wifi_entry,"wifi",1024*3,NULL,15,NULL);

    uint32_t lt=0,fc=0;
    uint32_t wall_lt=0;
    while(1){
        vTaskDelay(pdMS_TO_TICKS(5));
        xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
        lv_timer_handler();

        /* 图播放: 时钟显示 wall_clock_sec 秒 ↔ 壁纸显示 wall_sec 秒, 各自独立 */
        if (g_cfg.wall_mode && g_cfg.wall_valid) {
            uint32_t t = lv_tick_get();
            if (wall_lt == 0) wall_lt = t;
            uint32_t dur = g_wall_vis ? (uint32_t)g_cfg.wall_sec
                                      : (uint32_t)g_cfg.wall_clock_sec;
            if (t - wall_lt >= dur * 1000) {
                wall_lt = t;
                g_wall_vis = !g_wall_vis;
                img_wall_set_vis(g_wall_vis);
            }
        } else if (g_wall_vis) {     /* 关闭/无壁纸: 恢复时钟 UI */
            g_wall_vis = 0;
            wall_lt = 0;
            img_wall_set_vis(0);
        }

        /* 更新时/分/秒(过渡动画进行中跳过: 避免翻页 lv_anim 与滑动叠加拖慢帧率,
         * 且隐藏中的对象被翻页动画移动, 淡入时可能停在中间态) */
        static char prev[32];
        if(strcmp(g_time_str,prev) && !img_wall_anim_busy()){
            strcpy(prev,g_time_str);
            char h[3]={g_time_str[11],g_time_str[12],0};
            char m[3]={g_time_str[14],g_time_str[15],0};
            char s[3]={g_time_str[17],g_time_str[18],0};
            digit_update(&dh1,h[0]); digit_update(&dh2,h[1]);
            digit_update(&dm1,m[0]); digit_update(&dm2,m[1]);
            digit_update(&ds1,s[0]); digit_update(&ds2,s[1]);
        }
        xSemaphoreGive(lvgl_mutex);
        fc++;
        if(lv_tick_get()-lt>=1000){ lt=lv_tick_get(); fc=0; }
    }
}
