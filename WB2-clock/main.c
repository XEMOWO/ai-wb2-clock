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
#include <aos/yloop.h>
#include <aos/kernel.h>
#include <lwip/tcpip.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <wifi_mgmr_ext.h>
#include <hal_wifi.h>
#include <sntp.h>
#include <utils_time.h>
#include "mbedtls/ssl.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/error.h"
#include "cJSON.h"

#include "gui_guider.h"
#include "gg_utils.h"
#include "custom.h"
#include "wx_icons.h"
#include "xcmd.h"
#include "cfg_store.h"

#define W  320
#define H  220
#define OX 0
#define OY 30
#define PIN_SCL 3
#define PIN_SDA 12
#define PIN_CS  14
#define PIN_DC  4
#define PIN_RST 17

static hosal_gpio_dev_t scl,sda,cs,dc,rst;
static inline void _clk(void){ hosal_gpio_output_set(&scl,1);hosal_gpio_output_set(&scl,0); }
static inline void _bit(int b){ hosal_gpio_output_set(&sda,b);_clk(); }
static void _spi(uint8_t d){ for(int i=7;i>=0;i--)_bit((d>>i)&1); }
static void _cmd(uint8_t c){ hosal_gpio_output_set(&dc,0);hosal_gpio_output_set(&cs,0);_spi(c);hosal_gpio_output_set(&cs,1); }
static void _dat(uint8_t d){ hosal_gpio_output_set(&dc,1);hosal_gpio_output_set(&cs,0);_spi(d);hosal_gpio_output_set(&cs,1); }
static void _win(uint16_t x1,uint16_t y1,uint16_t x2,uint16_t y2){
    x1+=OX;x2+=OX;
    _cmd(0x2A);_dat(x1>>8);_dat(x1);_dat(x2>>8);_dat(x2);
    _cmd(0x2B);_dat((y1+OY)>>8);_dat(y1+OY);_dat((y2+OY)>>8);_dat(y2+OY);
    _cmd(0x2C);
}
static void my_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color){
    _win(area->x1,area->y1,area->x2,area->y2);
    hosal_gpio_output_set(&dc,1);hosal_gpio_output_set(&cs,0);
    uint32_t n=(uint32_t)(area->x2-area->x1+1)*(area->y2-area->y1+1);
    uint8_t *p=(uint8_t*)color;
    /* buffer 小端(SWAP=0), ST7789 要高字节在前: 先发 p[1] 再发 p[0] */
    for(uint32_t i=0;i<n;i++){ _spi(p[1]);_spi(p[0]); p+=2; }
    hosal_gpio_output_set(&cs,1);
    lv_disp_flush_ready(drv);
}
static void tick_cb(void *arg){ lv_tick_inc(1); }
gg_ui_t guider_ui;
static SemaphoreHandle_t lvgl_mutex;
char g_time_str[32] = "Connecting...";

static void lcd_init(void)
{
    scl.config=OUTPUT_PUSH_PULL;scl.port=PIN_SCL;hosal_gpio_init(&scl);
    sda.config=OUTPUT_PUSH_PULL;sda.port=PIN_SDA;hosal_gpio_init(&sda);
    cs.config =OUTPUT_PUSH_PULL;cs.port =PIN_CS; hosal_gpio_init(&cs);
    dc.config =OUTPUT_PUSH_PULL;dc.port =PIN_DC; hosal_gpio_init(&dc);
    rst.config=OUTPUT_PUSH_PULL;rst.port=PIN_RST;hosal_gpio_init(&rst);
    hosal_gpio_output_set(&cs,1);hosal_gpio_output_set(&dc,1);hosal_gpio_output_set(&scl,0);
    hosal_gpio_output_set(&rst,0);vTaskDelay(50);
    hosal_gpio_output_set(&rst,1);vTaskDelay(150);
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
    for(uint32_t i=0;i<320*320;i++){ _spi(0);_spi(0); }
    hosal_gpio_output_set(&cs,1);
}


/* ===== 高德天气 HTTP ===== */
static void weather_task(void *pv)
{
    vTaskDelay(pdMS_TO_TICKS(3000));
    while(1){
        if(g_cfg_dirty) g_cfg_dirty = 0;   /* 城市被串口改过,立即重查 */
        struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(80)};
        struct hostent *h=gethostbyname("restapi.amap.com");
        if(!h){vTaskDelay(pdMS_TO_TICKS(30000));continue;}
        memcpy(&a.sin_addr,h->h_addr,h->h_length);
        int s=socket(AF_INET,SOCK_STREAM,0);
        if(s<0){vTaskDelay(pdMS_TO_TICKS(30000));continue;}
        if(connect(s,(struct sockaddr*)&a,sizeof(a))<0){close(s);vTaskDelay(pdMS_TO_TICKS(30000));continue;}
        char req[256];
        snprintf(req,sizeof(req),
            "GET /v3/weather/weatherInfo?city=%s&key=c01d70381da92dee9c4f16320555d685 HTTP/1.1\r\nHost: restapi.amap.com\r\nConnection: close\r\n\r\n",
            g_cfg.city);
        write(s,req,strlen(req));
        char b[2048]={0}; int t=0;
        while(t<(int)sizeof(b)-1){int r=read(s,b+t,sizeof(b)-1-t);if(r<=0)break;t+=r;}
        close(s);
        char *j=strstr(b,"\r\n\r\n"); if(!j)continue; j+=4;
        cJSON *root=cJSON_Parse(j); if(!root)continue;
        cJSON *lives=cJSON_GetObjectItem(root,"lives");
        if(lives){cJSON *it=cJSON_GetArrayItem(lives,0); if(it){
            cJSON *w=cJSON_GetObjectItem(it,"weather");
            cJSON *temp=cJSON_GetObjectItem(it,"temperature");
            cJSON *humi=cJSON_GetObjectItem(it,"humidity");
            xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
            lv_textarea_set_text(guider_ui.screen.textarea_5,wx_full_name(w?w->valuestring:"?"));
            lv_img_set_src(guider_ui.screen.image_1,wx_get_icon(w?w->valuestring:"?"));
            if(temp) lv_textarea_set_text(guider_ui.screen.wendu, temp->valuestring);
            if(humi) lv_textarea_set_text(guider_ui.screen.shidu, humi->valuestring);
            xSemaphoreGive(lvgl_mutex);
        }}
        cJSON_Delete(root);
        vTaskDelay(pdMS_TO_TICKS(60000));
    }
}

/* ===== Claude Code 状态灯 =====
 * 状态由串口 #XLAMP 命令推送(EXE 端读取状态文件后下发):
 *   0=黄色呼吸 1/2=黄色常亮 3=绿色常亮 4=红色常亮
 * #XMON 控制开关, 关闭时恢复默认蓝
 */

static void mon_task(void *pv)
{
    int8_t last = -2;            /* 上次渲染的状态 */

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
        if (st == last) {       /* 状态没变: 不碰 UI, 避免干扰闪烁节奏 */
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        last = st;
        uint32_t color = 0x607D8B;   /* 灰: 无状态推送 */
        if (st == 0) {
            color = 0xFFC107;        /* 黄: 透明度由主循环闪烁控制 */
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
        if (st != 0)   /* 闪烁时透明度由主循环管理, 不覆盖 */
            lv_obj_set_style_bg_opa(guider_ui.screen.label_1,
                LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        xSemaphoreGive(lvgl_mutex);
        vTaskDelay(pdMS_TO_TICKS(100));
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
                xTaskCreate(sntp_task,"sntp",1024*4,NULL,15,NULL);
                xTaskCreate(weather_task,"wx",1024*4,NULL,5,NULL);
            }
            break;
        case CODE_WIFI_ON_DISCONNECT:
            xcmd_send_event("WIFI_DISCONNECT",g_cfg.ssid);
            set_net_color(0xF44336);                /* 红: 未连接 */
            break;
        default: break;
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

    printf("UI ok, heap=%lu\r\n",(unsigned long)xPortGetFreeHeapSize());
    printf("[MEM] Flash: ~791KB used / 2MB | RAM free heap: %lu B\r\n",
           (unsigned long)xPortGetFreeHeapSize());

    lv_obj_set_style_text_font(guider_ui.screen.textarea_5,&TEST,0);

    /* 串口命令协议 + flash 配置(此前 lcd_init 的延时已让 yloop 完成 vfs/easyflash 初始化) */
    cfg_load(&g_cfg);
    xcmd_init();

    /* WiFi + SNTP + Weather */
    tcpip_init(NULL,NULL);
    xTaskCreate(mon_task,"mon",1024*4,NULL,5,NULL);
    xTaskCreate(wifi_entry,"wifi",1024*3,NULL,15,NULL);

    uint32_t lt=0,fc=0;
    while(1){
        vTaskDelay(pdMS_TO_TICKS(5));
        xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
        lv_timer_handler();

        /* Claude 状态灯闪烁: 500ms 亮/暗 (主循环 5ms 稳定驱动) */
        if (g_cfg.mon_on && g_lamp_status == 0) {
            static uint8_t last_fl = 0xff;
            uint8_t fl = (uint8_t)((lv_tick_get() / 500) & 1);
            if (fl != last_fl) {
                last_fl = fl;
                lv_obj_set_style_bg_opa(guider_ui.screen.label_1,
                    fl ? LV_OPA_COVER : (uint8_t)30, LV_PART_MAIN | LV_STATE_DEFAULT);
            }
        }

        /* 更新时/分/秒 */
        static char prev[32];
        if(strcmp(g_time_str,prev)){
            strcpy(prev,g_time_str);
            char h[3]={g_time_str[11],g_time_str[12],0};
            char m[3]={g_time_str[14],g_time_str[15],0};
            char s[3]={g_time_str[17],g_time_str[18],0};
            lv_textarea_set_text(guider_ui.screen.Hours,   h);
            lv_textarea_set_text(guider_ui.screen.seconds, m);
            lv_textarea_set_text(guider_ui.screen.minutes, s);
        }
        xSemaphoreGive(lvgl_mutex);
        fc++;
        if(lv_tick_get()-lt>=1000){ lt=lv_tick_get(); fc=0; }
    }
}
