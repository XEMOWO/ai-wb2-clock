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
#define K_WXAPI "w_wxapi"
#define K_AMAPK "w_amapk"
#define K_QWKEY "w_qwkey"
#define K_QWCRED "w_qwcred"
#define K_CLK    "w_clk"

#define DEFAULT_SSID "FAE@Seahi"
#define DEFAULT_PWD  "fae12345678"
#define DEFAULT_CITY "440306"
#define DEFAULT_WXAPI  "amap"
#define DEFAULT_AMAPK  "c01d70381da92dee9c4f16320555d685"
#define DEFAULT_QWKEY  "61622d11bffc476aa10b36e08c0f0f4a"
#define DEFAULT_QWCRED "HE2301271524131032"
#define DEFAULT_CLOCK_ANIM 1   /* 默认滚动翻页 */

cfg_t g_cfg;
volatile uint8_t g_cfg_dirty = 0;
volatile int8_t g_lamp_status = -1;

void cfg_load_default(cfg_t *c)
{
    strcpy(c->ssid, DEFAULT_SSID);
    strcpy(c->pwd,  DEFAULT_PWD);
    strcpy(c->city, DEFAULT_CITY);
    strcpy(c->wx_api,   DEFAULT_WXAPI);
    strcpy(c->amap_key, DEFAULT_AMAPK);
    strcpy(c->qw_key,   DEFAULT_QWKEY);
    strcpy(c->qw_cred,  DEFAULT_QWCRED);
    c->clock_anim = DEFAULT_CLOCK_ANIM;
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
    if ((v = ef_get_env(K_WXAPI)) != NULL && v[0])
        snprintf(c->wx_api, sizeof(c->wx_api), "%s", v);
    if ((v = ef_get_env(K_AMAPK)) != NULL && v[0])
        snprintf(c->amap_key, sizeof(c->amap_key), "%s", v);
    if ((v = ef_get_env(K_QWKEY)) != NULL && v[0])
        snprintf(c->qw_key, sizeof(c->qw_key), "%s", v);
    if ((v = ef_get_env(K_QWCRED)) != NULL && v[0])
        snprintf(c->qw_cred, sizeof(c->qw_cred), "%s", v);
    if ((v = ef_get_env(K_CLK)) != NULL)
        c->clock_anim = (v[0] == '1') ? 1 : 0;
    return 0;
}

int cfg_save(const cfg_t *c)
{
    char mon[2] = {c->mon_on ? '1' : '0', 0};
    char clk[2] = {c->clock_anim ? '1' : '0', 0};

    if (ef_set_and_save_env(K_SSID, c->ssid) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_PWD,  c->pwd)  != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_CITY, c->city) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_PCIP, c->pc_ip) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_MON,  mon)     != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_WXAPI, c->wx_api) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_AMAPK, c->amap_key) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_QWKEY, c->qw_key) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_QWCRED, c->qw_cred) != EF_NO_ERR) return -1;
    if (ef_set_and_save_env(K_CLK,  clk)  != EF_NO_ERR) return -1;
    return 0;
}
