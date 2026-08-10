/**
 * @brief cfg_store — easyflash 持久化封装实现
 *        注意: easyflash_init() 已由 SDK 在 aos_loop_proc 自动调用,无需应用初始化
 */
#include <stdio.h>
#include <string.h>
#include <easyflash.h>
#include "cfg_store.h"

#define K_SSID "w_ssid"
#define K_PWD  "w_pwd"
#define K_CITY "w_city"
#define K_PCIP "w_pc_ip"
#define K_MON  "w_mon"

#define DEFAULT_SSID "FAE@Seahi"
#define DEFAULT_PWD  "fae12345678"
#define DEFAULT_CITY "440306"

cfg_t g_cfg;
volatile uint8_t g_cfg_dirty = 0;
volatile int8_t g_lamp_status = -1;

void cfg_load_default(cfg_t *c)
{
    strcpy(c->ssid, DEFAULT_SSID);
    strcpy(c->pwd,  DEFAULT_PWD);
    strcpy(c->city, DEFAULT_CITY);
}

int cfg_load(cfg_t *c)
{
    const char *v;

    cfg_load_default(c);
    if ((v = ef_get_env(K_SSID)) != NULL && v[0])
        snprintf(c->ssid, sizeof(c->ssid), "%s", v);
    if ((v = ef_get_env(K_PWD)) != NULL && v[0])
        snprintf(c->pwd, sizeof(c->pwd), "%s", v);
    if ((v = ef_get_env(K_CITY)) != NULL && v[0])
        snprintf(c->city, sizeof(c->city), "%s", v);
    if ((v = ef_get_env(K_PCIP)) != NULL && v[0])
        snprintf(c->pc_ip, sizeof(c->pc_ip), "%s", v);
    if ((v = ef_get_env(K_MON)) != NULL)
        c->mon_on = (v[0] == '1') ? 1 : 0;
    return 0;
}

int cfg_save(const cfg_t *c)
{
    char mon[2] = {c->mon_on ? '1' : '0', 0};

    if (ef_set_and_save_env(K_SSID, c->ssid) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_PWD,  c->pwd)  != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_CITY, c->city) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_PCIP, c->pc_ip) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_MON,  mon)     != EF_NO_ERR) return -1;
    return 0;
}
