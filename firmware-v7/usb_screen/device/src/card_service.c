/* Member card from card.nbtca.space, paired with the OAuth device flow.
 * A worker task owns all HTTPS; the GUI task only reads published state. */
#include "card_service.h"
#include "ui/badge_ui.h"
#include "ui/card_bundle.h"
#include "ui/card_transfer.h"
#include "ui/member_card.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_tls.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "nvs.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>

#define CARD_ORIGIN "https://card.nbtca.space"
#define CARD_HEADER 4096u
#define CARD_POLL_US (30LL*60*1000000)
#define CARD_PRELOAD_MS 2500

static badge_state_t *state;
static const esp_partition_t *partition;
static TaskHandle_t worker;
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static char token[44],etag[96];
static card_status_t status;
static volatile bool want_pair,want_forget,want_sync,want_store;
static uint32_t generation;
/* Why the last request never got an HTTP status: esp_err_t from open, then the TLS layer's own codes. */
static int net_error,tls_error,tls_flags;
static void note_failure(esp_http_client_handle_t c,esp_err_t rc){
    net_error=rc;tls_error=tls_flags=0;
    esp_http_client_get_and_clear_last_tls_error(c,&tls_error,&tls_flags);
}
void card_service_net_error(int out[3]){out[0]=net_error;out[1]=tls_error;out[2]=tls_flags;}
static char pair_url[96],pair_code[9];

static void publish(card_phase_t phase,int error){
    portENTER_CRITICAL(&guard);status.phase=phase;status.error=error;status.bound=token[0]!=0;
    snprintf(status.code,sizeof(status.code),"%s",pair_code);snprintf(status.url,sizeof(status.url),"%s",pair_url);
    status.generation=generation;portEXIT_CRITICAL(&guard);
}
void card_service_status(card_status_t *out){portENTER_CRITICAL(&guard);*out=status;portEXIT_CRITICAL(&guard);}

static bool save_token(const char *value){
    nvs_handle_t h;if(nvs_open("card",NVS_READWRITE,&h)!=ESP_OK)return false;
    esp_err_t rc=value[0]?nvs_set_str(h,"token",value):nvs_erase_key(h,"token");
    if(rc==ESP_ERR_NVS_NOT_FOUND)rc=ESP_OK;
    if(rc==ESP_OK)rc=nvs_commit(h);
    nvs_close(h);return rc==ESP_OK;
}

/* Partition header: magic, bundle size, CRC and the server ETag; the bundle follows at 4 KiB. */
typedef struct {char magic[4];uint32_t size,crc;char etag[96];} stored_t;
static bool stored(stored_t *out){
    return partition&&esp_partition_read(partition,0,out,sizeof(*out))==ESP_OK&&!memcmp(out->magic,"NBC1",4)
        &&out->size&&out->size<=partition->size-CARD_HEADER&&out->etag[sizeof(out->etag)-1]==0;
}
const uint8_t *card_service_map(size_t *size,void *handle){
    stored_t h;const void *data;
    if(!stored(&h)||esp_partition_mmap(partition,0,CARD_HEADER+h.size,ESP_PARTITION_MMAP_DATA,&data,(esp_partition_mmap_handle_t*)handle)!=ESP_OK)return NULL;
    const uint8_t *bundle=(const uint8_t*)data+CARD_HEADER;
    if(card_crc32(0,bundle,h.size)!=h.crc){esp_partition_munmap(*(esp_partition_mmap_handle_t*)handle);return NULL;}
    *size=h.size;return bundle;
}
void card_service_unmap(void *handle){esp_partition_munmap(*(esp_partition_mmap_handle_t*)handle);}
static void erase_card(void){if(partition)esp_partition_erase_range(partition,0,CARD_HEADER);etag[0]=0;generation++;}

static esp_http_client_handle_t open_client(const char *path,esp_http_client_method_t method){
    char url[96];snprintf(url,sizeof(url),CARD_ORIGIN "%s",path);
    esp_http_client_config_t cfg={.url=url,.method=method,.crt_bundle_attach=esp_crt_bundle_attach,.timeout_ms=10000,
        .buffer_size=4096,.buffer_size_tx=1024,.disable_auto_redirect=true};
    return esp_http_client_init(&cfg);
}
/* Small JSON exchanges only; the card download streams separately. */
static int exchange(const char *path,esp_http_client_method_t method,const char *body,char *reply,size_t size){
    esp_http_client_handle_t c=open_client(path,method);if(!c)return -1;
    if(token[0]&&method==HTTP_METHOD_DELETE){char auth[64];snprintf(auth,sizeof(auth),"Bearer %s",token);esp_http_client_set_header(c,"Authorization",auth);}
    if(body)esp_http_client_set_header(c,"Content-Type","application/json");
    int n=body?(int)strlen(body):0,code=-1;
    esp_err_t rc=esp_http_client_open(c,n);
    if(rc!=ESP_OK)note_failure(c,rc);
    else if((!n||esp_http_client_write(c,body,n)==n)&&esp_http_client_fetch_headers(c)>=0){
        code=esp_http_client_get_status_code(c);
        int got=0,r;while(reply&&got<(int)size-1&&(r=esp_http_client_read(c,reply+got,size-1-got))>0)got+=r;
        if(reply)reply[got]=0;
    }
    esp_http_client_cleanup(c);return code;
}
static const char *json_string(cJSON *root,const char *key){cJSON *v=cJSON_GetObjectItem(root,key);return cJSON_IsString(v)?v->valuestring:NULL;}

static void pair(void){
    char reply[512],device[48]={0};
    pair_code[0]=pair_url[0]=0;publish(CARD_PAIRING,0);
    int code=exchange("/badge/pair",HTTP_METHOD_POST,NULL,reply,sizeof(reply));
    cJSON *root=code==200?cJSON_Parse(reply):NULL;
    const char *d=json_string(root,"device_code"),*u=json_string(root,"user_code"),*url=json_string(root,"url");
    cJSON *ttl=cJSON_GetObjectItem(root,"expires_in"),*interval=cJSON_GetObjectItem(root,"interval");
    bool ok=d&&u&&url&&strlen(d)<sizeof(device)&&strlen(u)==8&&strlen(url)<sizeof(pair_url);
    if(ok){snprintf(device,sizeof(device),"%s",d);snprintf(pair_code,sizeof(pair_code),"%s",u);snprintf(pair_url,sizeof(pair_url),"%s",url);}
    int64_t until=esp_timer_get_time()+(int64_t)(cJSON_IsNumber(ttl)?ttl->valueint:600)*1000000;
    int wait=cJSON_IsNumber(interval)&&interval->valueint>=2&&interval->valueint<=30?interval->valueint:5;
    cJSON_Delete(root);
    if(!ok){publish(CARD_FAILED,code);return;}
    publish(CARD_WAITING,0);
    char body[80];snprintf(body,sizeof(body),"{\"device_code\":\"%s\"}",device);
    while(esp_timer_get_time()<until&&!want_forget&&!want_store){
        if(ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(wait*1000))&&(want_forget||want_store))break;
        if(state->wifi_connected!=1)continue;
        code=exchange("/badge/token",HTTP_METHOD_POST,body,reply,sizeof(reply));
        root=cJSON_Parse(reply);const char *t=json_string(root,"token"),*e=json_string(root,"error");
        if(code==200&&t&&strlen(t)==43){
            snprintf(token,sizeof(token),"%s",t);cJSON_Delete(root);
            pair_code[0]=pair_url[0]=0;
            if(!save_token(token)){token[0]=0;publish(CARD_FAILED,-2);return;}
            want_sync=true;publish(CARD_IDLE,0);return;
        }
        bool pending=e&&!strcmp(e,"authorization_pending");cJSON_Delete(root);
        if(!pending&&code!=-1&&code<500)break;
    }
    pair_code[0]=pair_url[0]=0;publish(want_forget||want_store?CARD_IDLE:CARD_EXPIRED,0);
}

/* Streams the bundle into flash with the header written last, so a cut download never looks valid after a reboot.
   On failure the decoded card stays on screen; only the next boot loses it. */
static void download(void){
    publish(CARD_SYNCING,0);
    esp_http_client_handle_t c=open_client("/badge/card",HTTP_METHOD_GET);if(!c){publish(CARD_FAILED,-1);return;}
    char auth[64];snprintf(auth,sizeof(auth),"Bearer %s",token);esp_http_client_set_header(c,"Authorization",auth);
    if(etag[0])esp_http_client_set_header(c,"If-None-Match",etag);
    int code=-1,error=0;int64_t length=-1;
    esp_err_t rc=esp_http_client_open(c,0);
    if(rc!=ESP_OK)note_failure(c,rc);
    else if((length=esp_http_client_fetch_headers(c))>=0)code=esp_http_client_get_status_code(c);
    if(code==304){esp_http_client_cleanup(c);publish(CARD_IDLE,0);return;}
    if(code==401){esp_http_client_cleanup(c);token[0]=0;save_token("");erase_card();publish(CARD_IDLE,401);return;}
    if(code==404){esp_http_client_cleanup(c);publish(CARD_IDLE,404);return;}
    if(code!=200||length<=12||length>(int64_t)(partition->size-CARD_HEADER)){esp_http_client_cleanup(c);publish(CARD_FAILED,code);return;}
    char *header=NULL,fresh[96]={0};
    if(esp_http_client_get_header(c,"ETag",&header)==ESP_OK&&header&&strlen(header)<sizeof(fresh))snprintf(fresh,sizeof(fresh),"%s",header);
    uint8_t *buffer=heap_caps_malloc(4096,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    uint32_t crc=0,got=0,stalls=0;bool ok=buffer&&esp_partition_erase_range(partition,0,(CARD_HEADER+(uint32_t)length+4095)&~4095u)==ESP_OK;
    while(ok&&got<length){
        int n=esp_http_client_read(c,(char*)buffer,4096);
        /* A read that times out returns EAGAIN and can be retried; Wi-Fi shares the radio with BLE and can stall. */
        if(n==-ESP_ERR_HTTP_EAGAIN&&++stalls<=6)continue;
        if(n<=0){ok=false;error=-3;break;}
        stalls=0;
        if(got+n>length){ok=false;break;}
        ok=esp_partition_write(partition,CARD_HEADER+got,buffer,n)==ESP_OK;crc=card_crc32(crc,buffer,n);got+=n;
    }
    free(buffer);esp_http_client_cleanup(c);
    if(ok){
        const void *data;esp_partition_mmap_handle_t handle;card_bundle_t parsed;
        ok=esp_partition_mmap(partition,CARD_HEADER,got,ESP_PARTITION_MMAP_DATA,&data,&handle)==ESP_OK;
        if(ok){ok=card_parse(data,got,&parsed);esp_partition_munmap(handle);}
        if(!ok)error=-4;
    }
    if(ok){
        stored_t h={.size=got,.crc=crc};memcpy(h.magic,"NBC1",4);snprintf(h.etag,sizeof(h.etag),"%s",fresh);
        ok=esp_partition_write(partition,0,&h,sizeof(h))==ESP_OK;
    }
    if(!ok){if(partition)esp_partition_erase_range(partition,0,CARD_HEADER);etag[0]=0;publish(CARD_FAILED,error?error:-5);return;}
    snprintf(etag,sizeof(etag),"%s",fresh);generation++;publish(CARD_IDLE,0);
}
/* A card that arrived over BLE: the phone's browser drew it and may send a token with it. */
static card_rx_t rx;
static volatile bool sheet_wanted;
/* rx belongs to the BLE host task until want_store hands it to the card worker. */
static volatile uint32_t rx_got,rx_size;
static int store(const uint8_t *p,size_t n){
    ct_payload_t in;card_bundle_t parsed;
    if(!partition)return CT_FLASH;
    if(!ct_split(p,n,&in)||!card_parse(in.bundle,in.bundle_n,&parsed))return CT_CARD;
    if(in.bundle_n>partition->size-CARD_HEADER)return CT_SIZE;
    stored_t h={.size=(uint32_t)in.bundle_n,.crc=card_crc32(0,in.bundle,in.bundle_n)};memcpy(h.magic,"NBC1",4);
    memcpy(h.etag,in.tag,in.tag_n);
    bool ok=esp_partition_erase_range(partition,0,(CARD_HEADER+(uint32_t)in.bundle_n+4095)&~4095u)==ESP_OK
        &&esp_partition_write(partition,CARD_HEADER,in.bundle,in.bundle_n)==ESP_OK
        &&esp_partition_write(partition,0,&h,sizeof(h))==ESP_OK;
    if(!ok){esp_partition_erase_range(partition,0,CARD_HEADER);etag[0]=0;generation++;return CT_FLASH;}
    if(in.token_n){memcpy(token,in.token,CT_TOKEN);token[CT_TOKEN]=0;if(!save_token(token))return CT_FLASH;}
    memcpy(etag,h.etag,sizeof(etag));generation++;return CT_OK;
}
static void finish_store(void){
    uint8_t *buf=rx.buf;uint32_t size=rx.size;
    int result=buf?store(buf,size):CT_BAD;
    rx.buf=NULL;rx_size=0;free(buf);
    uint8_t reply[6];ble_service_card_notify(reply,ct_reply(reply,CT_DONE,result,size));
    publish(CARD_IDLE,result?-10-result:0);
}
/* NimBLE host task. Frames are copied into PSRAM only; flash and parsing happen on the card worker. */
size_t card_service_ble_write(const uint8_t *p,size_t n,uint8_t out[6]){
    if(!n)return 0;
    if(p[0]==CT_BEGIN){
        if(n!=9)return ct_reply(out,CT_DONE,CT_BAD,0);
        uint32_t size=ct_u32(p+1);
        if(!partition)return ct_reply(out,CT_DONE,CT_FLASH,0);
        if(size<14||size>2+CT_TOKEN+1+CT_TAG+partition->size-CARD_HEADER)return ct_reply(out,CT_DONE,CT_SIZE,0);
        /* Only while the owner holds the sheet open, so a stranger nearby cannot replace the card. */
        if(!sheet_wanted)return ct_reply(out,CT_DONE,CT_LOCKED,0);
        if(want_store||status.phase==CARD_SYNCING)return ct_reply(out,CT_DONE,CT_BUSY,0);
        free(rx.buf);
        uint8_t *buf=heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        rx=(card_rx_t){.buf=buf,.size=size,.crc=ct_u32(p+5)};rx_got=0;rx_size=buf?size:0;
        return buf?ct_reply(out,CT_ACK,CT_OK,0):ct_reply(out,CT_DONE,CT_NOMEM,0);
    }
    if(p[0]==CT_WHERE&&n==1){if(!rx.buf||want_store)return 0;rx.gap=false;rx.acked=rx.got;return ct_reply(out,CT_ACK,CT_OK,rx.got);}
    if(p[0]!=CT_DATA||want_store)return 0;
    size_t reply=ct_data(&rx,p,n,out);rx_got=rx.got;
    if(rx.buf&&rx.got==rx.size&&reply){
        if(rx.run!=rx.crc){free(rx.buf);rx.buf=NULL;rx_size=0;return ct_reply(out,CT_DONE,CT_CRC,rx.got);}
        /* The full-size ACK tells the phone to wait for DONE while flash is erased and written. */
        want_store=true;if(worker)xTaskNotifyGive(worker);return reply;
    }
    return reply;
}
/* A dropped link abandons the upload; the buffer is freed by the next BEGIN or here. */
void card_service_ble_closed(void){
    if(want_store)return;
    free(rx.buf);rx.buf=NULL;rx_size=0;
}
static void forget(void){
    if(token[0]&&state->wifi_connected==1)exchange("/badge/token",HTTP_METHOD_DELETE,NULL,NULL,0);
    token[0]=0;save_token("");erase_card();pair_code[0]=pair_url[0]=0;publish(CARD_IDLE,0);
}
static void run(void *arg){
    (void)arg;int64_t next=0;
    for(;;){
        if(!want_store)ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(5000));
        if(want_forget){want_forget=false;want_pair=false;forget();continue;}
        if(want_store){finish_store();want_store=false;continue;}
        if(state->wifi_connected!=1)continue;
        if(want_pair){want_pair=false;pair();continue;}
        if(token[0]&&(want_sync||esp_timer_get_time()>=next)){want_sync=false;download();next=esp_timer_get_time()+CARD_POLL_US;}
    }
}
void card_service_init(badge_state_t *value){
    state=value;
    partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"card");
    nvs_handle_t h;size_t n=sizeof(token);
    if(nvs_open("card",NVS_READONLY,&h)==ESP_OK){if(nvs_get_str(h,"token",token,&n)!=ESP_OK)token[0]=0;nvs_close(h);}
    stored_t s;if(stored(&s))snprintf(etag,sizeof(etag),"%s",s.etag);
    if(!partition){publish(CARD_FAILED,-6);return;}
    publish(CARD_IDLE,0);
    /* TLS handshakes need about 6 KiB of stack beyond the HTTP client itself. */
    if(xTaskCreatePinnedToCore(run,"card",8192,NULL,3,&worker,0)!=pdPASS)publish(CARD_FAILED,-7);
}
static void wake(void){if(worker)xTaskNotifyGive(worker);}
void card_service_pair(void){want_pair=true;wake();}
void card_service_forget(void){want_forget=true;wake();}
void card_service_sync(void){want_sync=true;wake();}

/* GUI side: the sheet follows the worker's phase, and a new card generation is loaded on the GUI task. */
enum { SHEET_PAIR=1, SHEET_CLOSE, SHEET_FORGET, SHEET_RESYNC };
static card_phase_t sheet_phase=-1;

static void sheet_action(int action){
    if(action==SHEET_PAIR)card_service_pair();
    else if(action==SHEET_FORGET){card_service_forget();sheet_wanted=false;member_card_sheet(NULL,NULL);}
    else if(action==SHEET_RESYNC){card_service_sync();sheet_wanted=false;member_card_sheet(NULL,NULL);}
    else {sheet_wanted=false;member_card_sheet(NULL,NULL);}
}
static void show_sheet(const card_status_t *c){
    member_card_sheet_t s={.title="社员卡"};
    if(rx_size){s.text="正在通过蓝牙接收卡片…";s.buttons[0]="关闭";s.actions[0]=SHEET_CLOSE;}
    /* Android browsers can send the card over Bluetooth; iPhones have no Web Bluetooth and need Wi-Fi. */
    else if(state->wifi_connected!=1&&!c->bound){s.title="用安卓手机扫码";s.url=CARD_ORIGIN "/pair?ble";s.text="iPhone 需要吧唧先连 Wi-Fi";s.buttons[0]="关闭";s.actions[0]=SHEET_CLOSE;}
    else if(state->wifi_connected!=1){s.text="已绑定。连上 Wi-Fi 会自动同步；也可以在安卓手机的「我的卡片」页用蓝牙同步。";s.buttons[0]="解绑";s.actions[0]=SHEET_FORGET;s.buttons[1]="关闭";s.actions[1]=SHEET_CLOSE;}
    else if(c->phase==CARD_PAIRING||c->phase==CARD_SYNCING){s.text=c->phase==CARD_PAIRING?"正在获取配对码…":"正在同步卡片…";s.buttons[0]="关闭";s.actions[0]=SHEET_CLOSE;}
    else if(c->phase==CARD_WAITING){s.title="用手机扫码绑定";s.url=c->url;s.code=c->code;s.buttons[0]="取消";s.actions[0]=SHEET_FORGET;}
    else if(c->bound){s.text="已绑定。卡片在网站上改动后，吧唧联网时会自动更新。";s.buttons[0]="解绑";s.actions[0]=SHEET_FORGET;s.buttons[1]="同步";s.actions[1]=SHEET_RESYNC;}
    else if(c->phase==CARD_EXPIRED){s.text="配对码已过期。";s.buttons[0]="关闭";s.actions[0]=SHEET_CLOSE;s.buttons[1]="重试";s.actions[1]=SHEET_PAIR;}
    else if(c->phase==CARD_FAILED){s.text=c->error==-6?"这台吧唧还没有卡片分区，需要整机烧录一次新固件。":"连接 card.nbtca.space 失败，请稍后再试。";s.buttons[0]="关闭";s.actions[0]=SHEET_CLOSE;s.buttons[1]="重试";s.actions[1]=SHEET_PAIR;}
    else {s.text="用 NBTCA 账号绑定后，这里会换成你在 card.nbtca.space 上的社员卡，可以倾斜和翻面。";s.buttons[0]="取消";s.actions[0]=SHEET_CLOSE;s.buttons[1]="绑定";s.actions[1]=SHEET_PAIR;}
    member_card_sheet(&s,sheet_action);
}
static void hold(void){sheet_wanted=true;sheet_phase=-1;}
void card_service_sheet(bool open){if(open)hold();else {sheet_wanted=false;member_card_sheet(NULL,NULL);}}
void card_service_ui_init(void){badge_ui_card_hold(hold);}
/* A card that crashes the decoder would otherwise do so on every boot. NVS marks a load in progress;
   finding the mark after a crash reset skips the stored card until a new one is downloaded. */
static bool load_allowed(void){
    nvs_handle_t h;if(nvs_open("card",NVS_READWRITE,&h)!=ESP_OK)return true;
    uint8_t loading=0;esp_reset_reason_t r=esp_reset_reason();
    bool crashed=r==ESP_RST_PANIC||r==ESP_RST_INT_WDT||r==ESP_RST_TASK_WDT||r==ESP_RST_WDT;
    bool ok=!(nvs_get_u8(h,"loading",&loading)==ESP_OK&&loading&&crashed);
    if(ok){nvs_set_u8(h,"loading",1);nvs_commit(h);}
    nvs_close(h);return ok;
}
static void load_done(void){nvs_handle_t h;if(nvs_open("card",NVS_READWRITE,&h)==ESP_OK){nvs_erase_key(h,"loading");nvs_commit(h);nvs_close(h);}}
/* 0 not tried, 1 shown, -1 nothing stored, -2 decode failed, -3 skipped after a crash. */
static int load_result;
int card_service_load_result(void){return load_result;}
void card_service_rx(uint32_t *got,uint32_t *size){*got=rx_got;*size=rx_size;}
void card_service_poll(void){
    static uint32_t loaded=UINT32_MAX,boot_generation;static int wifi=-2;
    card_status_t c;card_service_status(&c);
    if(loaded==UINT32_MAX)boot_generation=c.generation;
    /* The card is decoded once the boot screen has settled, not when the page is first opened: the page is swiped
       in from a cached snapshot, and a snapshot taken before the decode shows the placeholder instead of the card.
       It holds ~0.6 MB of PSRAM for as long as the badge runs. */
    bool settled=lv_tick_get()>=CARD_PRELOAD_MS&&!badge_ui_transition_active();
    if(c.generation!=loaded&&(settled||badge_ui_current_page()==7||sheet_wanted)){
        loaded=c.generation;
        /* Only the card found at boot can be the one that crashed; a fresh download always loads. */
        if(c.generation==boot_generation&&!load_allowed()){member_card_clear();load_result=-3;badge_ui_notice("社员卡上次加载出错，已跳过");}
        else {
            esp_partition_mmap_handle_t handle;size_t n;
            const uint8_t *bundle=card_service_map(&n,&handle);
            bool shown=bundle&&member_card_load(bundle,n);load_result=shown?1:bundle?-2:-1;
            if(!shown)member_card_clear();
            if(bundle)card_service_unmap(&handle);
            load_done();
            if(member_card_loaded()&&sheet_wanted&&c.phase==CARD_IDLE){sheet_wanted=false;member_card_sheet(NULL,NULL);badge_ui_notice("社员卡已更新");}
        }
    }
    if(!member_card_loaded()){
        const char *hint=load_result==-2||load_result==-3?"长按重新同步社员卡":!c.bound?"长按绑定社员卡"
            :c.phase==CARD_SYNCING?"正在同步社员卡…":state->wifi_connected!=1?"连上 Wi-Fi 后同步社员卡":"长按同步社员卡";
        badge_ui_member_hint(hint);
    }
    static bool showing;bool receiving=rx_size&&!want_store;
    if(receiving||showing){showing=receiving;badge_ui_progress(receiving?(int)((uint64_t)rx_got*1000/rx_size):-1);}
    static bool sheet_receiving;
    if(sheet_wanted&&(c.phase!=sheet_phase||state->wifi_connected!=wifi||receiving!=sheet_receiving)){
        sheet_phase=c.phase;wifi=state->wifi_connected;sheet_receiving=receiving;show_sheet(&c);
    }
    /* The smoothing in member_card_step assumes a fixed 30 Hz. */
    static uint32_t stepped;uint32_t now=lv_tick_get();
    if(now-stepped>=33){stepped=now;member_card_step(badge_ui_current_page()==7&&!badge_ui_is_asleep()&&!badge_ui_transition_active(),state->reduced_motion);}
}
