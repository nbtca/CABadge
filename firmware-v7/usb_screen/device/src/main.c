#include "ui/badge_ui.h"
#include "ui/ui_transition_cache.h"
#include "ui/ui_transition_compositor.h"
#include "ui/apps.h"
#include "physical_display.h"
#include "esp_lv_adapter.h"
#include "protocol.h"
#include "bridge_protocol.h"
#include "perf_stats.h"
#include "runtime_monitor.h"
#include "display_perf.h"
#include "frame_trace.h"
#include "map_perf.h"
#include "motion_service.h"
#include "ui/fluidbox.h"
#include "ui/timetiles.h"
#include "wallpaper_service.h"
#include "eaf_wallpaper.h"
#include "management.h"
#include "telemetry_log.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/temperature_sensor.h"
#include "ui/charge_policy.h"
#include "nvs_flash.h"
#include <math.h>
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

/* Official adapter is the sole lv_timer_handler owner. Link wrapper retains
 * whole-handler wall time without changing the upstream component. */
static uint64_t service_poll_us;
uint32_t __real_lv_timer_handler(void);
uint32_t __wrap_lv_timer_handler(void){
    frame_trace(11,0);int64_t start=runtime_begin();uint64_t before=service_poll_us;uint32_t delay=__real_lv_timer_handler();frame_trace(12,delay);
    if(start)runtime_end(MON_GUI,start+(service_poll_us-before));
    return delay;
}

static badge_state_t state={.brightness=70,.wallpaper_index=-1,.battery_mv=-1,.die_temp_c=-100,.wifi_rssi=-127,.live=true,.wifi_enabled=true};
static temperature_sensor_handle_t die_sensor;
static badge_charge_t charge;
void wifi_service_init(badge_state_t *state);
void wifi_service_poll(void);
void ble_service_init(badge_state_t *state);
#include "card_service.h"
void ble_service_poll(void);
static jx_parser_t *parser;
static uint8_t *packet;
static char *usb_snapshot;
static bool attached;
static bool bridge;
static int monitor_scene=-1,monitor_remaining;
static unsigned monitor_period=400;
static uint32_t monitor_epoch;
static uint32_t tick(void);
static bool probing,probe_reduced,probe_sleep,probe_lcd;
static bool flush_pending,flush_content,flush_last;
static lv_display_t *lcd_display;
static void flush_wait(lv_display_t *display);
static void flush_poll(void);
#if CABADGE_DISPLAY_PERF
static unsigned probe_count=3;
static int probe_scene;
static uint32_t probe_epoch,probe_internal,probe_psram,probe_copy_time,probe_max_frame_gap,probe_last_frame;
#endif
static bool probe_manual;
static struct {perf_stats_t dma,wait,touch;uint32_t loop_max;uint32_t queue_us,wire_us,wait_us,submitted,scanning_ms;int scan_result;uint32_t last_loop;int64_t touch_at;} *extra;
static int probe_page;
static uint32_t probe_frame_bytes;
static int64_t probe_start_us;
#if CABADGE_DISPLAY_PERF
static perf_stats_t probe_stats,probe_flush_stats,probe_frame_stats;
#endif
static uint32_t probe_flush_time,probe_wait_time;
static void probe_stop(void){
    if(!probing)return;
    flush_wait(lcd_display);
    probing=false;free(extra);extra=NULL;lv_obj_invalidate(lv_screen_active());state.reduced_motion=probe_reduced;
    badge_ui_probe_restore(probe_page);badge_ui_sleep(probe_sleep);badge_ui_refresh();
}
static void probe_event(lv_event_t *e){
    /* Detailed legacy probe fences the frame; normal UI/runtime sampling does not. */
    switch(lv_event_get_code(e)){
    case LV_EVENT_RENDER_START:frame_trace(1,0);break;
    case LV_EVENT_FLUSH_START:frame_trace(2,0);break;
    case LV_EVENT_RENDER_READY:frame_trace(7,0);break;
    case LV_EVENT_REFR_READY:frame_trace(8,0);break;
    case LV_EVENT_FLUSH_WAIT_START:frame_trace(9,0);break;
    case LV_EVENT_FLUSH_WAIT_FINISH:frame_trace(10,0);break;
    case LV_EVENT_INVALIDATE_AREA:frame_trace(22,0);break;
    default:break;
    }
    flush_poll();
    if(probing&&lv_event_get_code(e)==LV_EVENT_RENDER_READY)flush_wait(lv_event_get_target(e));
    display_perf_event(e);
    runtime_event(e);
#if CABADGE_DISPLAY_PERF
    if(!probing||tick()-probe_epoch<500)return;
    if(lv_event_get_code(e)==LV_EVENT_RENDER_START){probe_start_us=esp_timer_get_time();probe_frame_bytes=0;probe_flush_time=0;probe_copy_time=0;probe_wait_time=0;if(extra){extra->queue_us=extra->wire_us=extra->wait_us=0;}}
    else if(lv_event_get_code(e)==LV_EVENT_RENDER_READY&&probe_start_us){
        uint32_t frame_us=(uint32_t)(esp_timer_get_time()-probe_start_us);
        perf_add(&probe_stats,frame_us>probe_wait_time?frame_us-probe_wait_time:0,probe_frame_bytes);
        perf_add(&probe_flush_stats,probe_flush_time,probe_copy_time);
        perf_add(&probe_frame_stats,frame_us,0);
        if(extra){
            perf_add(&extra->dma,extra->queue_us,extra->wire_us);perf_add(&extra->wait,extra->wait_us,0);
            if(extra->touch_at){perf_add(&extra->touch,(uint32_t)(esp_timer_get_time()-extra->touch_at),0);extra->touch_at=0;}
        }
        probe_start_us=0;
        uint32_t now=tick();if(probe_last_frame&&now-probe_last_frame>probe_max_frame_gap)probe_max_frame_gap=now-probe_last_frame;probe_last_frame=now;
        uint32_t n=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);if(n<probe_internal)probe_internal=n;
        n=heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(n<probe_psram)probe_psram=n;
    }
#endif
}

static uint32_t bridge_seen,bridge_request,bridge_request_crc;
static uint8_t bridge_result;
static esp_err_t settings_result;
static void save_settings(void);
static nvs_handle_t settings;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t calibration;
static adc_channel_t adc_channel;
static uint32_t tick(void){return (uint32_t)(esp_timer_get_time()/1000);}

static bool send_packet(uint8_t type,const void *data,size_t n){
    size_t count=jx_packet(packet,type,data,n);
    int written=usb_serial_jtag_write_bytes(packet,count,pdMS_TO_TICKS(150));
    if(written!=(int)count){attached=false;return false;}
    return true;
}
#if CABADGE_TRANSITION_COMPOSITOR_PERF
void ui_transition_compositor_report(const char *json){if(attached)send_packet(46,json,strlen(json));}
#endif

#if CABADGE_DISPLAY_PERF
static void probe_begin_scene(void){
    probe_epoch=tick();probe_start_us=0;memset(&probe_stats,0,sizeof(probe_stats));
    memset(&probe_flush_stats,0,sizeof(probe_flush_stats));memset(&probe_frame_stats,0,sizeof(probe_frame_stats));probe_max_frame_gap=probe_last_frame=0;
    probe_internal=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    probe_psram=heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(extra){memset(extra,0,sizeof(*extra));extra->last_loop=tick();extra->scan_result=-1;}
    badge_ui_page(0,false);if(!probe_manual)badge_ui_probe_scene(probe_scene,0);
    if(probe_scene==5){uint8_t cmd[]={MG_VERSION,MG_WIFI_SCAN};extra->scan_result=wifi_service_control(cmd,sizeof(cmd));}
}
static void probe_poll(void){
    if(!probing)return;
    if(probe_lcd&&physical_display_error()){
        const char *error="{\"schema\":1,\"error\":\"lcd_transfer_failed\"}";send_packet(BR_PERF_RESULT,error,strlen(error));probe_stop();return;
    }
    if(!attached||!bridge||wallpaper_busy()){
        const char *error="{\"schema\":1,\"error\":\"interrupted\"}";
        if(attached)send_packet(BR_PERF_RESULT,error,strlen(error));
        probe_stop();return;
    }
    uint32_t elapsed=tick()-probe_epoch;
    if(extra){
        bool scanning,connecting;int error,count;badge_wifi_ap_t aps[12];
        wifi_service_snapshot(&scanning,&connecting,&error,aps,&count);
        if(scanning)extra->scanning_ms+=tick()-extra->last_loop;
        extra->last_loop=tick();
    }
    if(elapsed>=(probe_manual?8500:4500)){
        char result[4600];badge_ble_info_t radio={0};ble_service_snapshot(&radio);
        snprintf(result,sizeof(result),"{\"schema\":1,\"timing_mode\":\"adapter_frame_fence\",\"dma_subphase_available\":false,\"scene\":%d,\"firmware\":\"" UI_VERSION "\",\"pcb\":\"c7c59dff\",\"elapsed_ms\":%lu,\"frames\":%u,\"samples\":%u,\"render_us_p50\":%lu,\"render_us_p95\":%lu,\"render_us_total\":%llu,\"flush_bytes_p95\":%lu,\"flush_bytes_total\":%llu,\"internal_free_min\":%lu,\"psram_free_min\":%lu,\"wifi_enabled\":%s,\"wifi_connected\":%s,\"ble_enabled\":%s,\"ble_inbound\":%s,\"ble_outbound\":%s,\"lcd_connected\":true,\"lcd_transfer\":%s,\"flush_us_p95\":%lu,\"copy_us_p95\":%lu,\"frame_us_p95\":%lu,\"frame_gap_ms_max\":%lu,\"lcd_qspi_hz\":%d,\"cpu_mhz\":240,\"done\":%s}",
            probe_scene,(unsigned long)(elapsed-500),probe_stats.total,probe_stats.count,
            (unsigned long)perf_percentile(&probe_stats,50,0),(unsigned long)perf_percentile(&probe_stats,95,0),(unsigned long long)probe_stats.us,
            (unsigned long)perf_percentile(&probe_stats,95,1),(unsigned long long)probe_stats.bytes,(unsigned long)probe_internal,(unsigned long)probe_psram,
            state.wifi_enabled?"true":"false",state.wifi_connected==1?"true":"false",radio.enabled?"true":"false",radio.inbound?"true":"false",radio.outbound?"true":"false",probe_lcd?"true":"false",
            (unsigned long)perf_percentile(&probe_flush_stats,95,0),(unsigned long)perf_percentile(&probe_flush_stats,95,1),
            (unsigned long)perf_percentile(&probe_frame_stats,95,0),(unsigned long)probe_max_frame_gap,physical_display_clock_hz(),probe_scene==(int)probe_count-1?"true":"false");
        if(extra){
            size_t used=strlen(result)-1;
            snprintf(result+used,sizeof(result)-used,",\"audit\":true,\"scene_count\":%u,\"manual\":%s,\"queue_us_p95\":%lu,\"wire_us_p95\":%lu,\"dma_wait_us_p95\":%lu,\"touch_samples\":%u,\"touch_to_flush_us_p95\":%lu,\"gui_loop_us_max\":%lu,\"scanning_ms\":%lu,\"scan_result\":%d,\"lcd_updates\":%lu,\"internal_largest\":%u,\"psram_largest\":%u}",
                probe_count,probe_manual?"true":"false",(unsigned long)perf_percentile(&extra->dma,95,0),(unsigned long)perf_percentile(&extra->dma,95,1),
                (unsigned long)perf_percentile(&extra->wait,95,0),extra->touch.total,(unsigned long)perf_percentile(&extra->touch,95,0),
                (unsigned long)extra->loop_max,(unsigned long)extra->scanning_ms,extra->scan_result,(unsigned long)extra->submitted,
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        }
        if(extra){
            size_t used=strlen(result)-1;used+=snprintf(result+used,sizeof(result)-used,",\"frame_bytes\":[");
            for(unsigned i=0;i<probe_stats.count;i++)used+=snprintf(result+used,sizeof(result)-used,"%s%lu",i?",":"",(unsigned long)probe_stats.values[i].bytes);
            snprintf(result+used,sizeof(result)-used,"]}");
        }
        send_packet(BR_PERF_RESULT,result,strlen(result));
        if(++probe_scene==(int)probe_count){probe_stop();return;}probe_begin_scene();
    }
    if(!probe_manual)badge_ui_probe_scene(probe_scene,tick()-probe_epoch);
}
#else
static void probe_poll(void){}
#endif
/* The official panel IO ISR releases LVGL only after its final DMA chunk.
 * Accounting is consumed here in the adapter's GUI task, never in the ISR. */
static void flush_poll(void){
    uint32_t us;
    if(flush_pending&&physical_display_complete(&us)){
        flush_pending=false;
        display_perf_complete(us,flush_last,!physical_display_error());
        runtime_flush(us,0,flush_last,!physical_display_error(),flush_content);
        if(probing&&probe_start_us){probe_flush_time+=us;if(extra&&flush_last&&!physical_display_error())extra->submitted++;}
    }
}
static void flush_wait(lv_display_t *display){
    (void)display;if(!flush_pending)return;
    int64_t at=esp_timer_get_time();physical_display_wait();
    uint32_t blocked=(uint32_t)(esp_timer_get_time()-at);
    runtime_flush(0,blocked,false,true,false);probe_wait_time+=blocked;flush_poll();
}
static esp_err_t adapter_draw(lv_display_t *display,esp_lcd_panel_handle_t panel,int x1,int y1,int x2,int y2,const void *pixels,void *ctx){
    frame_trace(3,(uint32_t)pixels);(void)panel;(void)ctx;
    if(flush_pending)flush_wait(display);
    if(probing&&probe_start_us)probe_frame_bytes+=(x2-x1)*(y2-y1)*2;
    if(probing&&!probe_lcd)return ESP_ERR_NOT_ALLOWED;
    configASSERT(!flush_pending);flush_pending=true;flush_content=runtime_content_frame();flush_last=lv_display_flush_is_last(display);
    esp_err_t err=physical_display_draw(x1,y1,x2,y2,pixels);
    if(err!=ESP_OK){flush_pending=false;uint32_t ignored;physical_display_complete(&ignored);}
    return err;
}
static void physical_pointer_read(lv_indev_t *indev,lv_indev_data_t *data){
    if(probing&&!probe_manual){data->state=LV_INDEV_STATE_RELEASED;return;}
    physical_touch_read(indev,data);
    static int x,y;static bool down;
    bool changed=data->point.x!=x||data->point.y!=y||down!=(data->state==LV_INDEV_STATE_PRESSED);
    if(extra&&probe_manual&&changed&&!extra->touch_at)extra->touch_at=esp_timer_get_time();
    x=data->point.x;y=data->point.y;down=data->state==LV_INDEV_STATE_PRESSED;
}
static lv_indev_t *physical_input;
static esp_lcd_touch_t touch_handle={.config={.x_max=360,.y_max=360,.rst_gpio_num=GPIO_NUM_NC,.int_gpio_num=GPIO_NUM_NC}};
static esp_err_t adapter_touch(esp_lcd_touch_handle_t tp,esp_lcd_touch_point_data_t *points,uint8_t *count,uint8_t capacity,void *ctx){
    (void)tp;(void)ctx;*count=0;if(!capacity||!physical_input)return ESP_OK;
    lv_indev_data_t data={0};physical_pointer_read(physical_input,&data);
    if(data.state==LV_INDEV_STATE_PRESSED){points[0]=(esp_lcd_touch_point_data_t){.x=data.point.x,.y=data.point.y,.strength=1};*count=1;}
    return ESP_OK;
}
static void receive(uint8_t type,const uint8_t *data,size_t n,void *ctx){
    (void)ctx;
    if(type==BR_HELLO&&n==1&&data[0]==BR_VERSION){
        uint8_t ready[12]={BR_VERSION,16};jx_put16(ready+2,360);jx_put16(ready+4,360);
        jx_put16(ready+6,BR_CAP_SERVICES|BR_CAP_PERF|BR_CAP_LCD_PERF|BR_CAP_AUDIT|BR_CAP_MAP_PERF);jx_put32(ready+8,BR_PCB);
        probe_stop();bridge=true;bridge_seen=tick();bridge_request=0;
        attached=send_packet(BR_READY,ready,sizeof(ready));return;
    }
    if(bridge&&attached){
        bridge_seen=tick();
        if(type==BR_PERF&&n==1&&data[0]<=4){
#if !CABADGE_DISPLAY_PERF
            const char *reply="{\"error\":\"diagnostics_disabled\"}";send_packet(BR_PERF_RESULT,reply,strlen(reply));return;
#else
            if(!data[0]){probe_stop();const char *reply="{\"schema\":1,\"cancelled\":true}";send_packet(BR_PERF_RESULT,reply,strlen(reply));return;}
            if(probing||wallpaper_busy()){const char *reply="{\"schema\":1,\"error\":\"busy\"}";send_packet(BR_PERF_RESULT,reply,strlen(reply));return;}
            flush_wait(lcd_display);
            probe_reduced=state.reduced_motion;probe_page=badge_ui_current_page();probe_sleep=badge_ui_is_asleep();
            probe_count=data[0]==3?6:3;probe_manual=data[0]==4;
            if(probe_manual)probe_count=1;
            if(data[0]>=3){extra=heap_caps_calloc(1,sizeof(*extra),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!extra)return;}

            probe_lcd=data[0]>=2;state.reduced_motion=false;badge_ui_sleep(false);probing=true;probe_scene=0;probe_begin_scene();return;
#endif
        }
        if(type==41){
            if(n==5&&data[0]==10){
                if(map_perf_query(jx_u32(data+1),usb_snapshot,8192))send_packet(42,usb_snapshot,strlen(usb_snapshot));
                return;
            }
            /* Local diagnostics; TimeTiles options persist only in its own namespace. */
            if(n==2&&data[0]==1&&data[1]<=15){monitor_scene=-1;badge_ui_probe_restore(data[1]);}
            else if(n==2&&data[0]==2&&data[1]<=1)badge_ui_perf_enable(data[1]);
            else if(n==2&&data[0]==4&&(data[1]>=1&&data[1]<=15)){monitor_remaining=20;monitor_scene=data[1];monitor_epoch=tick();badge_ui_sleep(false);}
            else if(n==2&&data[0]==3&&data[1]<=15){monitor_remaining=0;monitor_scene=data[1];monitor_epoch=tick();badge_ui_sleep(false);}
#if CABADGE_DISPLAY_PERF
            else if(n==2&&data[0]==5&&data[1]<=3)ui_transition_cache_test_mode(data[1]);
            else if(n==2&&data[0]==6&&data[1]>=10&&data[1]<=100){monitor_period=data[1]*10u;badge_ui_probe_period(monitor_period);}
#endif
#if CABADGE_TRANSITION_CACHE_DEBUG
            else if(n==2&&data[0]==7&&data[1]<=13){monitor_scene=-1;badge_ui_page(data[1],true);}
            else if(n==2&&data[0]==8&&data[1]<6){extern void badge_ui_probe_panel(int,bool);monitor_scene=-1;badge_ui_probe_panel(data[1]/2,data[1]%2);}
            else if(n==2&&data[0]==9)ui_transition_cache_debug_dump();
#endif
#if CABADGE_EAF_INTERPOLATE
            else if(n==2&&data[0]==11&&data[1]<=1){if(data[1]&&state.reduced_motion)return;eaf_wallpaper_interpolate(data[1]);}
#endif
            else if(n==2&&data[0]==12&&data[1]<5)fluidbox_mode(data[1]);
            else if(n==2&&data[0]==12&&data[1]==5)fluidbox_reset();
            else if(n>=2&&data[0]==13){if(!timetiles_command(data+1,n-1))return;}
            else if(n==2&&data[0]==15&&data[1]<=2){if(data[1]==2)card_service_pair();else card_service_sheet(data[1]);} /* Open or close the member card sheet as a long press would, or 2 to start pairing as its button does. */
            else if(n!=0)return;
            if(runtime_snapshot(usb_snapshot,8192))send_packet(42,usb_snapshot,strlen(usb_snapshot));
            return;
        }
        if(type==48){if(n==1&&data[0]==1)telemetry_clear();if(telemetry_json(usb_snapshot,8192))send_packet(48,usb_snapshot,strlen(usb_snapshot));return;}
        if(type==BR_STATE&&n==0){if(management_json(usb_snapshot,8192))send_packet(BR_STATE,usb_snapshot,strlen(usb_snapshot));return;}
        if(type==BR_COMMAND){
            if(!br_command_valid(data,n)){if(n>=4){uint8_t ack[5];memcpy(ack,data,4);ack[4]=MG_INVALID;send_packet(BR_ACK,ack,5);}return;}
            uint32_t id=jx_u32(data),crc=~jx_crc(~0u,data,n);int result=MG_INVALID;
            if(id==bridge_request)result=crc==bridge_request_crc?bridge_result:MG_INVALID;
            else {
                const uint8_t *cmd=data+4;size_t size=n-4;
                result=(probing||wallpaper_busy())?MG_BUSY:MG_OK;
                if(!result){
                    int previous_index=state.wallpaper_index,previous_brightness=state.brightness;bool previous_reduced=state.reduced_motion;
                    settings_result=ESP_OK;
                    if(cmd[1]<=MG_WIFI_DISCONNECT)result=wifi_service_control(cmd,size);
                    else if(cmd[1]<=MG_BLE_DISCONNECT)result=ble_service_control(cmd,size);
                    else if(cmd[1]==MG_BRIGHTNESS)badge_ui_settings(cmd[2],state.reduced_motion);
                    else if(cmd[1]==MG_REDUCED)badge_ui_settings(state.brightness,cmd[2]);
                    else if(cmd[1]==MG_SLEEP)badge_ui_sleep(cmd[2]);
                    else if(cmd[1]==MG_WALL_SELECT||cmd[1]==MG_WALL_DELETE)result=wallpaper_select(cmd[2],cmd[1]==MG_WALL_DELETE);
                    else if(cmd[1]==BR_APPLY)result=wallpaper_select(cmd[2],false);
                    else if(cmd[1]==BR_MANAGEMENT)result=MG_INVALID;
                    else if(cmd[1]==BR_HOTSPOT)badge_wallpaper_hotspot();
                    else if(cmd[1]==BR_SHAKE)badge_ui_motion();
                    if(settings_result!=ESP_OK){state.wallpaper_index=previous_index;state.brightness=previous_brightness;state.reduced_motion=previous_reduced;badge_ui_refresh();result=MG_FAILED;}
                }
                bridge_request=id;bridge_request_crc=crc;bridge_result=result;
            }
            uint8_t ack[5];jx_put32(ack,id);ack[4]=result;send_packet(BR_ACK,ack,5);return;
        }
        /* No remote coordinate/text injection in service mode. */
        if(type==JX_TOUCH||type==JX_TEXT||type==JX_KEY||type==JX_COMMAND)return;
    }
    if(attached&&bridge&&type==JX_WALL_INFO&&n==0){
        char info[400];wallpaper_info(info,sizeof(info));send_packet(JX_WALL_INFO,info,strlen(info));
    }else if(attached&&type==JX_MANAGEMENT&&n==0){
        char info[400];wallpaper_info(info,sizeof(info));send_packet(JX_WALL_INFO,info,strlen(info));
    }else if(attached&&type==JX_WALL_HOTSPOT&&n==0){
        badge_wallpaper_hotspot();char info[400];wallpaper_info(info,sizeof(info));send_packet(JX_WALL_INFO,info,strlen(info));
    }else if(attached&&type>=JX_WALL_BEGIN&&type<=JX_WALL_CANCEL){
        uint32_t session=n>=4?jx_u32(data):0,offset=0;int result=2;
        if(type==JX_WALL_BEGIN&&n>=8){session=0;result=wallpaper_begin_timed(1,jx_u32(data),jx_u32(data+4),data+8,n-8,&session);}
        if(type==JX_WALL_CHUNK&&n>8){offset=jx_u32(data+4);result=wallpaper_chunk(1,session,offset,data+8,n-8);if(!result)offset+=n-8;}
        if(type==JX_WALL_FINISH&&n==4){result=wallpaper_finish_async(session);if(!result)return;}
        if(type==JX_WALL_CANCEL&&n==4){wallpaper_cancel(1,session);result=0;}
        /* Flash work is not host inactivity; start the idle timeout at its ACK. */
        if(bridge)bridge_seen=tick();
        uint8_t ack[10]={type,(uint8_t)result};jx_put32(ack+2,session);jx_put32(ack+6,offset);send_packet(JX_WALL_ACK,ack,sizeof(ack));
    }
}
static void save_settings(void){
    settings_result=ESP_ERR_INVALID_STATE;if(!settings)return;
    settings_result=nvs_set_i32(settings,"brightness",state.brightness);if(settings_result!=ESP_OK)return;
    settings_result=nvs_set_i32(settings,"reduced",state.reduced_motion);if(settings_result!=ESP_OK)return;
    settings_result=nvs_set_i32(settings,"wallpaper",state.wallpaper_index);if(settings_result==ESP_OK)settings_result=nvs_commit(settings);
}
/* Physical touch uses the same storage result as the USB service UI. */
static void local_control(int op,int value){
    if(op==BADGE_APPLY||op==BADGE_DELETE){
        int result=wallpaper_select(value,op==BADGE_DELETE);
        if(result){badge_ui_apply_result(false);badge_ui_notice(result==MG_BUSY?"正在处理，请稍后":"操作失败，请重试");}
    }else if(op==BADGE_SLEEP)badge_ui_sleep(value);
    else if(op==BADGE_BRIGHTNESS)badge_ui_settings(value,state.reduced_motion);
    else if(op==BADGE_REDUCED)badge_ui_settings(state.brightness,value);
}
static void battery_init(void){
    adc_unit_t unit;
    if(adc_oneshot_io_to_channel(8,&unit,&adc_channel)!=ESP_OK)return;
    adc_oneshot_unit_init_cfg_t cfg={.unit_id=unit};
    if(adc_oneshot_new_unit(&cfg,&adc)!=ESP_OK){adc=NULL;return;}
    adc_oneshot_chan_cfg_t channel={.atten=ADC_ATTEN_DB_6,.bitwidth=ADC_BITWIDTH_DEFAULT};
    if(adc_oneshot_config_channel(adc,adc_channel,&channel)!=ESP_OK){adc_oneshot_del_unit(adc);adc=NULL;return;}
    adc_cali_curve_fitting_config_t cal={.unit_id=unit,.chan=adc_channel,.atten=ADC_ATTEN_DB_6,.bitwidth=ADC_BITWIDTH_DEFAULT};
    adc_cali_create_scheme_curve_fitting(&cal,&calibration);
    temperature_sensor_config_t sensor=TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10,80);
    if(temperature_sensor_install(&sensor,&die_sensor)!=ESP_OK||temperature_sensor_enable(die_sensor)!=ESP_OK)die_sensor=NULL;
}
static void health_update(int mv){
    /* Wording sticks to glyphs already in the font subset. */
    char line[96],battery[24]="电量 --",runtime[48],warning[32]="";
    if(mv>=0)snprintf(battery,sizeof(battery),"电量 %.2f V",mv/1000.0);
    unsigned minutes=(unsigned)(esp_timer_get_time()/60000000);
    if(minutes<60)snprintf(runtime,sizeof(runtime),"已运行 %u 分",minutes);
    else snprintf(runtime,sizeof(runtime),"已运行 %u 小时 %u 分",minutes/60,minutes%60);
    unsigned crashes=telemetry_abnormal_count();
    if(crashes)snprintf(warning,sizeof(warning),"异常重启 %u 次",crashes);
    snprintf(line,sizeof(line),"%s · %s",battery,runtime);
    badge_ui_health(line,warning);
}
static void charge_update(int mv){
    float celsius;
    state.die_temp_c=die_sensor&&temperature_sensor_get_celsius(die_sensor,&celsius)==ESP_OK?(int)lroundf(celsius):-100;
    /* Without a die reading the over-temperature guard cannot run, so keep charging off. */
    bool allow=state.die_temp_c>-100&&badge_charge_sample(&charge,mv,state.die_temp_c,tick());
    gpio_set_level(GPIO_NUM_38,allow);
    state.usb_host=usb_serial_jtag_is_connected();
    state.charge_allowed=allow;state.charge_pin=gpio_get_level(GPIO_NUM_38);state.charge_state=charge.state;state.charge_reason=charge.reason;state.charge_delta_mv=charge.delta_mv;
    if(!charge.probing)telemetry_sample(mv,state.die_temp_c,state.usb_host,allow,badge_ui_is_asleep());
    health_update(mv);
    badge_ui_charge_state(charge.state==CHARGE_IDLE&&state.usb_host?CHARGE_USB_ONLY:charge.state);
}
bool wifi_service_rest(bool rest);
bool ble_service_rest(bool rest);
/* Radios stop after two minutes asleep and come back on wake, unless something is using them. */
enum { RADIO_REST_MS=2*60*1000 };
static void radio_rest_poll(void){
    static uint32_t asleep_since;static bool resting,asleep_before;
    bool asleep=badge_ui_is_asleep();uint32_t now=tick();
    if(asleep&&!asleep_before)asleep_since=now;
    asleep_before=asleep;
    if(!asleep){if(resting){wifi_service_rest(false);ble_service_rest(false);resting=false;}return;}
    static uint32_t checked;if(resting||now-asleep_since<RADIO_REST_MS||now-checked<2000||wallpaper_busy())return;
    checked=now;
    bool wifi=wifi_service_rest(true),ble=ble_service_rest(true);
    if(!wifi||!ble){wifi_service_rest(false);ble_service_rest(false);asleep_since=now;return;} /* busy: retry later */
    resting=true;
}
static void battery_update(void){
    if(!adc||!calibration){charge_update(-1);return;}
    int sum=0,raw,mv=-1;
    for(int i=0;i<32;i++){if(adc_oneshot_read(adc,adc_channel,&raw)!=ESP_OK){sum=-1;break;}sum+=raw;}
    /* Frozen R36/R37 divider is 3:1; preserve user-confirmed gain of 1.0. */
    if(sum>=0&&adc_cali_raw_to_voltage(calibration,(sum+16)/32,&mv)==ESP_OK)mv*=3;else mv=-1;
    /* The charge-off probe sample would draw the icon one band low every 20 s. */
    if(!charge.probing){state.battery_mv=mv;badge_ui_battery_sample(mv);}
    charge_update(mv);
}
static void service_poll(lv_timer_t *timer){
    (void)timer;static uint32_t battery_tick;int64_t poll_at=esp_timer_get_time();

        flush_poll();
        int64_t loop_started=esp_timer_get_time();
        int64_t measured=runtime_begin();
        uint8_t incoming[256];int n=usb_serial_jtag_read_bytes(incoming,sizeof(incoming),0);
        if(n>0)jx_feed(parser,incoming,n,receive,NULL);
        runtime_end(MON_USB,measured);
        measured=runtime_begin();wifi_service_poll();runtime_end(MON_WIFI,measured);
        measured=runtime_begin();ble_service_poll();runtime_end(MON_BLE,measured);
        measured=runtime_begin();motion_service_poll();runtime_end(MON_MOTION,measured);
        card_service_poll();
        /* Screen off: thumbnails and app results have no viewer, so 10 Hz keeps uploads and wake responsive. */
        static uint32_t wall_tick;bool wall_due=!badge_ui_is_asleep()||tick()-wall_tick>=100;
        if(wall_due){wall_tick=tick();measured=runtime_begin();wallpaper_service_poll();app_service_poll();runtime_end(MON_WALL,measured);}
        uint32_t finished_session;int finished_result;
        if(wallpaper_finish_result(&finished_session,&finished_result)&&attached){
            uint8_t ack[10]={JX_WALL_FINISH,(uint8_t)finished_result};jx_put32(ack+2,finished_session);send_packet(JX_WALL_ACK,ack,sizeof(ack));
        }
        if(tick()-battery_tick>=2000){measured=runtime_begin();battery_update();runtime_end(MON_BATTERY,measured);battery_tick=tick();}
        radio_rest_poll();
        measured=runtime_begin();management_poll();runtime_end(MON_MANAGEMENT,measured);
        if(bridge&&attached&&tick()-bridge_seen>5000){attached=false;wallpaper_cancel(1,0);}
        if(monitor_scene>=0){if(!attached||tick()-bridge_seen>5000){monitor_scene=-1;badge_ui_probe_restore(0);}else {unsigned elapsed=tick()-monitor_epoch;if(monitor_remaining&&elapsed>=20*monitor_period)monitor_scene=-1;else badge_ui_probe_scene(monitor_scene,elapsed);}}
        probe_poll();runtime_poll();physical_display_backlight(badge_ui_brightness(),badge_ui_is_asleep()||(probing&&!probe_lcd));flush_poll();if(extra&&loop_started){uint32_t us=(uint32_t)(esp_timer_get_time()-loop_started);if(us>extra->loop_max)extra->loop_max=us;}physical_display_backlight(badge_ui_brightness(),badge_ui_is_asleep()||(probing&&!probe_lcd));
    /* One binary JSON aggregate per second; no per-frame console traffic. */
    if(display_perf_transition_report(usb_snapshot,8192,flush_pending)&&attached)send_packet(44,usb_snapshot,strlen(usb_snapshot));
    if(attached)for(int i=0;i<4&&ui_transition_cache_debug_take(usb_snapshot,8192);i++)send_packet(47,usb_snapshot,strlen(usb_snapshot));
    size_t trace_bytes=frame_trace_take(usb_snapshot,8192);if(trace_bytes&&attached)send_packet(45,usb_snapshot,trace_bytes);
    if(display_perf_report(usb_snapshot,8192)&&attached)send_packet(43,usb_snapshot,strlen(usb_snapshot));
    service_poll_us+=esp_timer_get_time()-poll_at;
}
void app_main(void){
    gpio_set_level(GPIO_NUM_1,0);gpio_set_direction(GPIO_NUM_1,GPIO_MODE_OUTPUT);
    gpio_set_direction(GPIO_NUM_38,GPIO_MODE_INPUT);gpio_set_pull_mode(GPIO_NUM_38,GPIO_PULLUP_ONLY);esp_rom_delay_us(2000);state.charge_probe_pullup=gpio_get_level(GPIO_NUM_38);gpio_set_pull_mode(GPIO_NUM_38,GPIO_PULLDOWN_ONLY);esp_rom_delay_us(2000);state.charge_probe_pulldown=gpio_get_level(GPIO_NUM_38);gpio_set_pull_mode(GPIO_NUM_38,GPIO_FLOATING);gpio_set_level(GPIO_NUM_38,0);gpio_set_direction(GPIO_NUM_38,GPIO_MODE_INPUT_OUTPUT);
    if(!esp_psram_is_initialized())return;
    if(nvs_flash_init()==ESP_OK&&nvs_open("badge_ui",NVS_READWRITE,&settings)==ESP_OK){
        int32_t value;
        if(nvs_get_i32(settings,"brightness",&value)==ESP_OK&&value>=10&&value<=100)state.brightness=value;
        if(nvs_get_i32(settings,"reduced",&value)==ESP_OK&&(value==0||value==1))state.reduced_motion=value;
        if(nvs_get_i32(settings,"wallpaper",&value)==ESP_OK&&value>=0&&value<33)state.wallpaper_index=value;
    }
    usb_serial_jtag_driver_config_t usb={.tx_buffer_size=16384,.rx_buffer_size=4096};
    if(usb_serial_jtag_driver_install(&usb)!=ESP_OK)return;
    /* USB protocol storage never goes to LCD DMA; reserve internal RAM for radio/DMA. */
    parser=heap_caps_calloc(1,sizeof(*parser),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    packet=heap_caps_malloc(JX_HEADER+JX_MAX_PAYLOAD,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    usb_snapshot=heap_caps_malloc(8192,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(parser&&packet&&usb_snapshot?ESP_OK:ESP_ERR_NO_MEM);
    physical_display_init();
    esp_lv_adapter_config_t adapter=ESP_LV_ADAPTER_DEFAULT_CONFIG();
    adapter.task_stack_size=12288;adapter.task_core_id=1;adapter.task_priority=4;
    adapter.task_min_delay_ms=1;adapter.task_max_delay_ms=5;
    ESP_ERROR_CHECK(esp_lv_adapter_init(&adapter));
    ESP_ERROR_CHECK(esp_lv_adapter_set_default_display_idf_callback_registration_enabled(false));
    esp_lv_adapter_display_config_t config=ESP_LV_ADAPTER_DISPLAY_SPI_WITH_PSRAM_DEFAULT_CONFIG(
        physical_display_panel(),physical_display_io(),360,360,ESP_LV_ADAPTER_ROTATE_0);
    lv_display_t *display=esp_lv_adapter_register_display(&config);lcd_display=display;
    ESP_ERROR_CHECK(display?ESP_OK:ESP_ERR_NO_MEM);
    physical_display_bind(display);
    /* LVGL 9.4 otherwise busy-spins here; drain official SPI transactions to sleep until DMA completes. */
    lv_display_set_flush_wait_cb(display,flush_wait);
    esp_lv_adapter_draw_bitmap_callbacks_t draw={.custom_draw_bitmap=adapter_draw};
    ESP_ERROR_CHECK(esp_lv_adapter_set_draw_bitmap_callbacks(display,&draw,NULL));
    lv_timer_set_period(lv_display_get_refr_timer(display),16);
    lv_display_add_event_cb(display,probe_event,LV_EVENT_ALL,NULL);
    lv_obj_remove_style_all(lv_screen_active());lv_obj_remove_flag(lv_screen_active(),LV_OBJ_FLAG_SCROLLABLE);
    badge_ui_create(lv_screen_active(),&state,save_settings);management_init(&state);telemetry_init();battery_init();motion_service_init();wifi_service_init(&state);ble_service_init(&state);card_service_init(&state);card_service_ui_init();wallpaper_service_init();app_service_init();timetiles_init();
    physical_touch_init();
    esp_lv_adapter_touch_config_t input=ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(display,&touch_handle);
    input.callbacks.custom_touch_read=adapter_touch;
    physical_input=esp_lv_adapter_register_touch(&input);
    ESP_ERROR_CHECK(physical_input?ESP_OK:ESP_ERR_NO_MEM);
    lv_timer_set_period(lv_indev_get_read_timer(physical_input),PHYSICAL_TOUCH_IDLE_MS);lv_indev_set_scroll_limit(physical_input,10);
    badge_ui_control_bind(local_control);badge_ui_connected(true);
    lv_timer_create(service_poll,5,NULL);
    ESP_ERROR_CHECK(esp_lv_adapter_start());
}
