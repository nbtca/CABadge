#include "member_card.h"
#include "card_bundle.h"
#include "ui_transition_cache.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define card_alloc(n) heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)
#else
#define card_alloc(n) malloc(n)
#endif

/* Front layers shift with tilt by their depth, like the card on card.nbtca.space; the back face is one image. */
typedef struct {lv_obj_t *image;lv_image_dsc_t dsc;uint8_t *pixels;int8_t depth;int16_t x,y;uint8_t face;} card_image_t;
static lv_obj_t *page,*faces[2];
static card_image_t images[CARD_LAYERS];
static int count;
static bool loaded,back_shown,flipping;
static float tilt_x,tilt_y,zero_x,zero_y,shown_x,shown_y;
static uint32_t motion_at;

static void release(void){
    for(int i=0;i<count;i++){if(images[i].image)lv_obj_delete(images[i].image);free(images[i].pixels);}
    memset(images,0,sizeof(images));count=0;loaded=false;
}
static lv_obj_t *face(void){
    lv_obj_t *o=lv_obj_create(page);lv_obj_remove_style_all(o);lv_obj_set_size(o,360,360);
    lv_obj_set_style_bg_color(o,lv_color_black(),0);lv_obj_set_style_bg_opa(o,255,0);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);return o;
}
void member_card_create(lv_obj_t *parent){page=parent;faces[0]=face();faces[1]=face();}
void member_card_clear(void){
    release();back_shown=flipping=false;
    for(int f=0;f<2;f++)if(faces[f])lv_obj_add_flag(faces[f],LV_OBJ_FLAG_HIDDEN);
    if(page)ui_transition_cache_invalidate(page);
}
bool member_card_loaded(void){return loaded;}
bool member_card_load(const uint8_t *data,size_t n){
    card_bundle_t b;if(!page||!card_parse(data,n,&b))return false;
    member_card_clear();
    for(int i=0;i<b.count;i++){
        const card_layer_t *l=&b.layers[i];card_image_t *c=&images[count];
        c->pixels=card_alloc(l->raw);
        if(!c->pixels||!card_inflate(data+l->offset,l->zipped,c->pixels,l->raw)){free(c->pixels);c->pixels=NULL;member_card_clear();return false;}
        lv_color_format_t cf=l->format==CARD_RGB565?LV_COLOR_FORMAT_RGB565:l->format==CARD_A8?LV_COLOR_FORMAT_A8:LV_COLOR_FORMAT_RGB565A8;
        c->dsc=(lv_image_dsc_t){.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=cf,.w=l->w,.h=l->h,.stride=l->format==CARD_A8?l->w:l->w*2},.data_size=l->raw,.data=c->pixels};
        c->depth=l->depth;c->x=l->x;c->y=l->y;c->face=l->face;
        c->image=lv_image_create(faces[l->face]);lv_image_set_src(c->image,&c->dsc);lv_obj_set_pos(c->image,l->x,l->y);
        lv_obj_remove_flag(c->image,LV_OBJ_FLAG_CLICKABLE);
        /* A8 layers are masks: the word is drawn white, as on the website. */
        if(l->format==CARD_A8){lv_obj_set_style_image_recolor(c->image,lv_color_white(),0);lv_obj_set_style_image_recolor_opa(c->image,255,0);}
        count++;
    }
    loaded=true;shown_x=shown_y=0;zero_x=tilt_x;zero_y=tilt_y;
    lv_obj_remove_flag(faces[0],LV_OBJ_FLAG_HIDDEN);ui_transition_cache_invalidate(page);
    return true;
}
void member_card_motion(float x,float y,bool available){
    if(!available)return;
    tilt_x=x;tilt_y=y;motion_at=lv_tick_get();
}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
/* Called at 30 Hz while the card page is on screen and still. */
void member_card_step(bool visible,bool reduced_motion){
    if(!loaded||back_shown||flipping)return;
    if(!visible||reduced_motion||lv_tick_get()-motion_at>250){zero_x=tilt_x;zero_y=tilt_y;if(shown_x==0&&shown_y==0)return;}
    /* The rest angle drifts towards how the badge is held, so the card settles flat after about two seconds. */
    zero_x+=(tilt_x-zero_x)*.016f;zero_y+=(tilt_y-zero_y)*.016f;
    float tx=visible&&!reduced_motion?clampf((tilt_x-zero_x)/.35f,-1,1):0,ty=visible&&!reduced_motion?clampf((tilt_y-zero_y)/.35f,-1,1):0;
    shown_x+=(tx-shown_x)*.25f;shown_y+=(ty-shown_y)*.25f;
    if(fabsf(shown_x)<.01f&&fabsf(shown_y)<.01f&&tx==0&&ty==0)shown_x=shown_y=0;
    bool moved=false;
    for(int i=0;i<count;i++){
        card_image_t *c=&images[i];if(c->face!=CARD_FRONT||!c->depth)continue;
        int x=c->x+(int)lroundf(shown_x*c->depth),y=c->y+(int)lroundf(shown_y*c->depth);
        if(lv_obj_get_x(c->image)!=x||lv_obj_get_y(c->image)!=y){lv_obj_set_pos(c->image,x,y);moved=true;}
    }
    if(moved)ui_transition_cache_invalidate(page);
}
/* The flip closes the visible face to a vertical line and opens the other: clipping only, no scaled redraw. */
static void flip_width(void *o,int32_t w){lv_obj_set_width(o,w);lv_obj_set_x(o,(360-w)/2);
    for(int i=0;i<count;i++)if(lv_obj_get_parent(images[i].image)==o)lv_obj_set_x(images[i].image,images[i].x-(360-w)/2);}
static void flip_open(lv_anim_t *a);
static void flip_closed(lv_anim_t *a){
    lv_obj_t *from=a->var;lv_obj_add_flag(from,LV_OBJ_FLAG_HIDDEN);flip_width(from,360);
    back_shown=!back_shown;lv_obj_t *to=faces[back_shown];
    flip_width(to,0);lv_obj_remove_flag(to,LV_OBJ_FLAG_HIDDEN);
    lv_anim_t b;lv_anim_init(&b);lv_anim_set_var(&b,to);lv_anim_set_exec_cb(&b,flip_width);
    lv_anim_set_values(&b,0,360);lv_anim_set_duration(&b,170);lv_anim_set_path_cb(&b,lv_anim_path_ease_out);lv_anim_set_completed_cb(&b,flip_open);lv_anim_start(&b);
}
static void flip_open(lv_anim_t *a){(void)a;flipping=false;ui_transition_cache_invalidate(page);}
bool member_card_flip(bool reduced_motion){
    if(!loaded||flipping)return loaded;
    bool has_back=false;for(int i=0;i<count;i++)has_back|=images[i].face==CARD_BACK;
    if(!has_back)return true;
    if(reduced_motion){
        lv_obj_add_flag(faces[back_shown],LV_OBJ_FLAG_HIDDEN);back_shown=!back_shown;lv_obj_remove_flag(faces[back_shown],LV_OBJ_FLAG_HIDDEN);
        ui_transition_cache_invalidate(page);return true;
    }
    flipping=true;
    for(int i=0;i<count;i++)if(images[i].face==CARD_FRONT)lv_obj_set_pos(images[i].image,images[i].x,images[i].y);
    shown_x=shown_y=0;
    lv_anim_t a;lv_anim_init(&a);lv_anim_set_var(&a,faces[back_shown]);lv_anim_set_exec_cb(&a,flip_width);
    lv_anim_set_values(&a,360,0);lv_anim_set_duration(&a,150);lv_anim_set_path_cb(&a,lv_anim_path_ease_in);lv_anim_set_completed_cb(&a,flip_closed);lv_anim_start(&a);
    return true;
}
void member_card_front(void){
    if(!loaded||!back_shown||flipping)return;
    lv_obj_add_flag(faces[1],LV_OBJ_FLAG_HIDDEN);lv_obj_remove_flag(faces[0],LV_OBJ_FLAG_HIDDEN);back_shown=false;ui_transition_cache_invalidate(page);
}

/* Binding sheet above every page, like the Bluetooth pairing sheet. */
static lv_obj_t *sheet,*sheet_title,*sheet_text,*sheet_code,*sheet_qr,*sheet_buttons[2];
static member_card_action_t action;
static int choice[2];
static lv_obj_t *label(lv_obj_t *p,int y,int w,const lv_font_t *font,uint32_t color){
    lv_obj_t *o=lv_label_create(p);lv_obj_set_width(o,w);lv_obj_set_pos(o,(360-w)/2,y);lv_obj_set_style_text_font(o,font,0);
    lv_obj_set_style_text_color(o,lv_color_hex(color),0);lv_obj_set_style_text_align(o,LV_TEXT_ALIGN_CENTER,0);
    lv_label_set_long_mode(o,LV_LABEL_LONG_MODE_WRAP);lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);return o;
}
static void pressed(lv_event_t *e){int i=(int)(intptr_t)lv_event_get_user_data(e);if(action)action(choice[i]);}
static lv_obj_t *sheet_button(int i){
    lv_obj_t *o=lv_obj_create(sheet);lv_obj_remove_style_all(o);lv_obj_set_size(o,110,48);lv_obj_set_pos(o,i?189:61,262);
    lv_obj_set_style_radius(o,24,0);lv_obj_set_style_bg_opa(o,255,0);lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o,lv_color_hex(i?0xFFFFFF:0x2C2C2E),0);lv_obj_set_style_bg_color(o,lv_color_hex(i?0xD0D0D4:0x48484A),LV_STATE_PRESSED);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_GESTURE_BUBBLE|LV_OBJ_FLAG_EVENT_BUBBLE|LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *l=lv_label_create(o);lv_obj_set_style_text_font(l,&font_notice,0);lv_obj_set_style_text_color(l,lv_color_hex(i?0x000000:0xFFFFFF),0);lv_obj_center(l);
    lv_obj_add_event_cb(o,pressed,LV_EVENT_SHORT_CLICKED,(void*)(intptr_t)i);return o;
}
void member_card_sheet(const member_card_sheet_t *s,member_card_action_t on_action){
    if(!s){if(sheet)lv_obj_add_flag(sheet,LV_OBJ_FLAG_HIDDEN);return;}
    if(!sheet){
        sheet=lv_obj_create(lv_layer_top());lv_obj_remove_style_all(sheet);lv_obj_set_size(sheet,360,360);
        lv_obj_set_style_radius(sheet,LV_RADIUS_CIRCLE,0);lv_obj_set_style_bg_color(sheet,lv_color_black(),0);lv_obj_set_style_bg_opa(sheet,255,0);
        lv_obj_add_flag(sheet,LV_OBJ_FLAG_CLICKABLE);lv_obj_remove_flag(sheet,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_GESTURE_BUBBLE);
        sheet_title=label(sheet,46,200,&font_notice,0x8E8E93);
        /* The white border is the quiet zone phone cameras need around the code. */
        sheet_qr=lv_qrcode_create(sheet);lv_qrcode_set_size(sheet_qr,132);lv_qrcode_set_dark_color(sheet_qr,lv_color_black());lv_qrcode_set_light_color(sheet_qr,lv_color_white());
        lv_obj_set_style_border_color(sheet_qr,lv_color_white(),0);lv_obj_set_style_border_width(sheet_qr,8,0);lv_obj_set_pos(sheet_qr,106,60);
        sheet_code=label(sheet,208,240,&font36,0xFFFFFF);
        sheet_text=label(sheet,100,240,&font_notice,0xC7C7CC);
        sheet_buttons[0]=sheet_button(0);sheet_buttons[1]=sheet_button(1);
    }
    action=on_action;
    /* Two layouts: a QR code with its typed code under it, or a short message. */
    bool qr=s->url&&s->url[0];
    lv_label_set_text(sheet_title,s->title);lv_obj_set_y(sheet_title,qr?34:58);
    if(qr){lv_qrcode_update(sheet_qr,s->url,strlen(s->url));lv_obj_remove_flag(sheet_qr,LV_OBJ_FLAG_HIDDEN);}else lv_obj_add_flag(sheet_qr,LV_OBJ_FLAG_HIDDEN);
    if(qr&&s->code){char text[12];snprintf(text,sizeof(text),"%.4s %.4s",s->code,s->code+4);lv_label_set_text(sheet_code,text);lv_obj_set_y(sheet_code,208);lv_obj_remove_flag(sheet_code,LV_OBJ_FLAG_HIDDEN);}
    else lv_obj_add_flag(sheet_code,LV_OBJ_FLAG_HIDDEN);
    /* Under a QR code without a typed code, the text takes the code's place in a single short line. */
    if(qr&&(s->code||!s->text))lv_obj_add_flag(sheet_text,LV_OBJ_FLAG_HIDDEN);
    else {lv_label_set_text(sheet_text,s->text?s->text:"");lv_obj_set_y(sheet_text,qr?210:100);lv_obj_remove_flag(sheet_text,LV_OBJ_FLAG_HIDDEN);}
    int shown=0;
    for(int i=0;i<2;i++){
        const char *name=s->buttons[i];choice[i]=s->actions[i];
        if(name){lv_label_set_text(lv_obj_get_child(sheet_buttons[i],0),name);lv_obj_remove_flag(sheet_buttons[i],LV_OBJ_FLAG_HIDDEN);shown++;}
        else lv_obj_add_flag(sheet_buttons[i],LV_OBJ_FLAG_HIDDEN);
    }
    for(int i=0;i<2;i++)lv_obj_set_pos(sheet_buttons[i],shown==1?125:i?189:61,qr?262:250);
    lv_obj_remove_flag(sheet,LV_OBJ_FLAG_HIDDEN);lv_obj_move_foreground(sheet);
}
bool member_card_sheet_open(void){return sheet&&!lv_obj_has_flag(sheet,LV_OBJ_FLAG_HIDDEN);}
