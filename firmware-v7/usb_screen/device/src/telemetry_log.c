#include "telemetry_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>

/* Blocks keep each NVS write small; rewriting one 1.9 KB blob would cost about 60 entries every period. */
enum { BLOCK=20, BLOCKS=TELEMETRY_RECORDS/BLOCK };
static nvs_handle_t log_nvs;
static telemetry_record_t block[BLOCK];
static uint32_t head;
static uint16_t boot;
static uint8_t reason;
static int64_t last_us=-1;
static bool last_usb;
static bool ready;
static telemetry_record_t events[TELEMETRY_EVENTS];
static uint32_t event_head;

static bool abnormal(esp_reset_reason_t r){
    return r==ESP_RST_PANIC||r==ESP_RST_INT_WDT||r==ESP_RST_TASK_WDT||r==ESP_RST_WDT||r==ESP_RST_BROWNOUT||r==ESP_RST_CPU_LOCKUP||r==ESP_RST_PWR_GLITCH;
}
static const telemetry_record_t *newest(void){
    if(!head)return NULL;
    const telemetry_record_t *r=&block[(head-1)%BLOCK];
    return r->boot?r:NULL;
}

static void key(char out[4],uint32_t index){snprintf(out,4,"b%u",(unsigned)((index/BLOCK)%BLOCKS));}
static void load_block(uint32_t index){
    char k[4];key(k,index);size_t n=sizeof(block);
    if(nvs_get_blob(log_nvs,k,block,&n)!=ESP_OK||n!=sizeof(block))memset(block,0,sizeof(block));
}
void telemetry_init(void){
    if(nvs_open("telemetry",NVS_READWRITE,&log_nvs)!=ESP_OK)return;
    uint16_t last=0;nvs_get_u16(log_nvs,"boot",&last);boot=last+1;
    nvs_get_u32(log_nvs,"head",&head);
    if(nvs_set_u16(log_nvs,"boot",boot)!=ESP_OK||nvs_commit(log_nvs)!=ESP_OK)return;
    reason=(uint8_t)esp_reset_reason();
    size_t n=sizeof(events);if(nvs_get_blob(log_nvs,"events",events,&n)!=ESP_OK||n!=sizeof(events))memset(events,0,sizeof(events));
    nvs_get_u32(log_nvs,"ev_head",&event_head);
    if(head)load_block(head-1);
    if(abnormal((esp_reset_reason_t)reason)){
        /* Keep the last sample before the crash: it is the state the badge died in. */
        const telemetry_record_t *before=newest();
        telemetry_record_t e=before?*before:(telemetry_record_t){0};
        e.boot=boot;e.reset_reason=reason;
        events[event_head%TELEMETRY_EVENTS]=e;event_head++;
        nvs_set_blob(log_nvs,"events",events,sizeof(events));nvs_set_u32(log_nvs,"ev_head",event_head);nvs_commit(log_nvs);
    }
    if(head%BLOCK)load_block(head);else memset(block,0,sizeof(block));
    ready=true;
}
void telemetry_sample(int battery_mv,int die_c,bool usb_host,bool charge_allowed,bool asleep){
    int64_t now=esp_timer_get_time();
    int64_t period=(int64_t)(usb_host?TELEMETRY_USB_PERIOD_MS:TELEMETRY_PERIOD_MS)*1000;
    /* Unplugging logs at once, so the start of every battery run is kept. */
    bool due=last_us<0||now-last_us>=period||(last_usb&&!usb_host);
    if(!ready||battery_mv<0||!due)return;
    last_us=now;last_usb=usb_host;
    if(head%BLOCK==0)memset(block,0,sizeof(block));
    block[head%BLOCK]=(telemetry_record_t){.boot=boot,.reset_reason=reason,.flags=usb_host|(charge_allowed<<1)|(asleep<<2),
        .uptime_s=(uint32_t)(now/1000000),.battery_mv=(uint16_t)battery_mv,.die_c=(int8_t)(die_c<-128?-128:die_c>127?127:die_c)};
    char k[4];key(k,head);
    if(nvs_set_blob(log_nvs,k,block,sizeof(block))!=ESP_OK)return;
    head++;
    if(nvs_set_u32(log_nvs,"head",head)!=ESP_OK)head--;
    nvs_commit(log_nvs);
}
size_t telemetry_json(char *out,size_t n){
    if(!ready||n<64)return 0;
    size_t used=snprintf(out,n,"{\"boot\":%u,\"reset_reason\":%u,\"period_s\":%u,\"records\":[",boot,reason,TELEMETRY_PERIOD_MS/1000);
    uint32_t first=head>TELEMETRY_RECORDS?head-TELEMETRY_RECORDS:0;
    telemetry_record_t buffer[BLOCK];bool comma=false;
    for(uint32_t i=first;i<head;i++){
        if(i==first||i%BLOCK==0){char k[4];key(k,i);size_t size=sizeof(buffer);if(nvs_get_blob(log_nvs,k,buffer,&size)!=ESP_OK||size!=sizeof(buffer)){i+=BLOCK-1-i%BLOCK;continue;}}
        const telemetry_record_t *r=&buffer[i%BLOCK];
        if(!r->boot)continue;
        int w=snprintf(out+used,n-used,"%s[%u,%u,%lu,%u,%d,%u]",comma?",":"",r->boot,r->reset_reason,(unsigned long)r->uptime_s,r->battery_mv,r->die_c,r->flags);
        if(w<0||used+w+3>=n)break;
        used+=w;comma=true;
    }
    used+=snprintf(out+used,n-used,"],\"events\":[");
    uint32_t start=event_head>TELEMETRY_EVENTS?event_head-TELEMETRY_EVENTS:0;comma=false;
    for(uint32_t i=start;i<event_head&&used+64<n;i++){
        const telemetry_record_t *r=&events[i%TELEMETRY_EVENTS];
        used+=snprintf(out+used,n-used,"%s[%u,%u,%lu,%u,%d,%u]",comma?",":"",r->boot,r->reset_reason,(unsigned long)r->uptime_s,r->battery_mv,r->die_c,r->flags);comma=true;
    }
    used+=snprintf(out+used,n-used,"]}");
    return used<n?used:0;
}
unsigned telemetry_abnormal_count(void){return ready?(unsigned)event_head:0;}
void telemetry_clear(void){
    if(!ready)return;
    for(int i=0;i<BLOCKS;i++){char k[4];snprintf(k,4,"b%d",i);nvs_erase_key(log_nvs,k);}
    nvs_erase_key(log_nvs,"events");memset(events,0,sizeof(events));event_head=0;nvs_set_u32(log_nvs,"ev_head",0);
    head=0;nvs_set_u32(log_nvs,"head",0);nvs_commit(log_nvs);memset(block,0,sizeof(block));last_us=-1;
}
