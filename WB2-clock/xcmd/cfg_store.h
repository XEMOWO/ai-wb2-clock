/**
 * @brief cfg_store — easyflash 持久化封装（WiFi/城市配置）
 */
#ifndef CFG_STORE_H
#define CFG_STORE_H

typedef struct {
    char ssid[33];  /* wifi 栈硬限 32 字节 */
    char pwd[65];
    char city[16];  /* 高德 adcode,如 440306 */
    char pc_ip[16]; /* Claude Code 监控: PC 局域网 IP */
    uint8_t mon_on; /* Claude Code 监控开关 0/1 */
} cfg_t;

/* 全局配置,由 cfg_store.c 定义,main.c / xcmd.c 共用 */
extern cfg_t g_cfg;

/* 配置被串口命令修改后置 1,weather_task 检测到会立即重查天气 */
extern volatile uint8_t g_cfg_dirty;

/* Claude Code 状态灯: 0=呼吸 1/2=黄 3=绿 4=红, -1=无效 */
extern volatile int8_t g_lamp_status;

void cfg_load_default(cfg_t *c);   /* 填充编译期默认值 */
int  cfg_load(cfg_t *c);           /* 从 flash 读,无则用默认值 */
int  cfg_save(const cfg_t *c);     /* 写回 flash,0=成功 */

#endif /* CFG_STORE_H */
