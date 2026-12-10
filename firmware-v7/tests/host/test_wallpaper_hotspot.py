"""Compile the production hotspot flow against a fake Wi-Fi driver; no radio or board."""
import os
import subprocess

from host_support import BUILD_ROOT, ROOT, TEST_TEMP, ZIG

device = ROOT / "usb_screen/device/src"
source = (device / "wifi_service.c").read_text(encoding="utf-8")
header = (device / "wallpaper_service.h").read_text(encoding="utf-8")
start = source.index("esp_err_t wifi_wallpaper_hotspot(")
end = source.index("enum { SCAN_DONE=", start)
size = next(line for line in header.splitlines() if line.startswith("#define WALLPAPER_HOTSPOT_PASSWORD_SIZE "))
out = TEST_TEMP / "wallpaper-hotspot"
out.mkdir(parents=True, exist_ok=True)
check = out / "test.c"
check.write_text(r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int esp_err_t;
enum { ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_NO_MEM, ERR };
enum { WIFI_MODE_STA, WIFI_MODE_APSTA, WIFI_IF_AP, WIFI_AUTH_WPA2_PSK, WIFI_CIPHER_TYPE_CCMP };
typedef struct { unsigned char ssid[32],password[64]; size_t ssid_len; int channel,max_connection,authmode,pairwise_cipher; } fake_ap_t;
typedef struct { fake_ap_t ap; } wifi_config_t;
static struct { bool wifi_enabled; int wifi_connected,wifi_rssi; } value,*state=&value;
static bool initialized=true,connecting,scanning,ignore_disconnect,manual_disconnect,hotspot_running,hotspot_started_wifi;
static int64_t reconnect_at;
static unsigned retries;
static char pending_ssid[33];
static int radio_mode, config_calls, ap_starts, sta_starts, station_connects;
static bool radio_on, configured, reject_config, reject_ap_start, reject_stop;
static unsigned rng_calls;
static unsigned char applied[64];
static void *access_point;
static void *esp_netif_create_default_wifi_ap(void){return &value;}
static void badge_ui_refresh(void){}
static esp_err_t esp_wifi_set_mode(int target){
    if(target==WIFI_MODE_APSTA){assert(!radio_on);configured=false;}
    radio_mode=target;return ESP_OK;
}
static esp_err_t esp_wifi_set_config(int iface,wifi_config_t *cfg){
    assert(iface==WIFI_IF_AP&&radio_mode==WIFI_MODE_APSTA&&!radio_on);
    assert(cfg->ap.authmode==WIFI_AUTH_WPA2_PSK&&cfg->ap.pairwise_cipher==WIFI_CIPHER_TYPE_CCMP);
    assert(cfg->ap.ssid_len==7&&!memcmp(cfg->ap.ssid,"CABadge",7));
    assert(strlen((const char*)cfg->ap.password)==12);
    config_calls++;
    if(reject_config)return ERR;
    configured=true;memcpy(applied,cfg->ap.password,sizeof(applied));return ESP_OK;
}
static esp_err_t esp_wifi_start(void){
    if(radio_mode==WIFI_MODE_APSTA){
        assert(configured);
        if(reject_ap_start)return ERR;
        ap_starts++;
    }else sta_starts++;
    radio_on=true;return ESP_OK;
}
static esp_err_t esp_wifi_stop(void){
    if(reject_stop)return ERR;
    radio_on=false;return ESP_OK;
}
static uint32_t esp_random(void){assert(radio_on&&radio_mode==WIFI_MODE_STA);return rng_calls++;}
static esp_err_t esp_wifi_connect(void){assert(radio_on);station_connects++;return ESP_OK;}
''' + size + "\n" + source[start:end] + r'''
int main(void){
    char p[WALLPAPER_HOTSPOT_PASSWORD_SIZE]="stale", first[sizeof(p)];
    assert(wifi_wallpaper_hotspot(true,"",p)==ESP_ERR_INVALID_ARG&&!p[0]);
    assert(wifi_wallpaper_hotspot(true,"CABadge",p)==ESP_OK);
    assert(ap_starts==1&&sta_starts==1&&config_calls==1&&hotspot_running&&state->wifi_enabled&&hotspot_started_wifi);
    assert(!strcmp(p,(const char*)applied)&&strlen(p)==12&&rng_calls==12);
    strcpy(first,p);
    assert(wifi_wallpaper_hotspot(true,"CABadge",p)==ESP_ERR_INVALID_STATE&&!strcmp(p,first));
    assert(wifi_wallpaper_hotspot(false,"CABadge",p)==ESP_OK&&!hotspot_running&&!state->wifi_enabled&&!radio_on&&!p[0]);
    state->wifi_enabled=true;radio_on=true;manual_disconnect=false;strcpy(pending_ssid,"Home");
    assert(wifi_wallpaper_hotspot(true,"CABadge",p)==ESP_OK&&strcmp(p,first)&&rng_calls==24);
    assert(ap_starts==2&&!hotspot_started_wifi&&station_connects==1);
    assert(wifi_wallpaper_hotspot(false,"CABadge",p)==ESP_OK&&radio_on&&!hotspot_running&&!p[0]);
    reject_config=true;
    assert(wifi_wallpaper_hotspot(true,"CABadge",p)==ERR&&radio_on&&state->wifi_enabled&&radio_mode==WIFI_MODE_STA);
    assert(!hotspot_running&&!p[0]&&ap_starts==2&&station_connects==2);
    reject_config=false;reject_ap_start=true;
    assert(wifi_wallpaper_hotspot(true,"CABadge",p)==ERR&&radio_on&&state->wifi_enabled&&radio_mode==WIFI_MODE_STA);
    assert(!hotspot_running&&!p[0]&&ap_starts==2);
    reject_stop=true;
    assert(wifi_wallpaper_hotspot(true,"CABadge",p)==ERR&&radio_on&&radio_mode==WIFI_MODE_STA);
    assert(!hotspot_running&&!p[0]&&ap_starts==2);
    puts("PASS: WPA2 precedes AP start, fresh passwords, STA restore, fail-closed paths");
    return 0;
}
''', encoding="ascii")
env = dict(os.environ, TEMP=str(TEST_TEMP), TMP=str(TEST_TEMP),
           ZIG_GLOBAL_CACHE_DIR=str(BUILD_ROOT / "zig-cache"))
exe = out / "check.exe"
subprocess.run([str(ZIG), "cc", "-std=c11", "-O2", "-UNDEBUG", str(check), "-o", str(exe)],
               env=env, check=True)
subprocess.run([str(exe)], check=True)
