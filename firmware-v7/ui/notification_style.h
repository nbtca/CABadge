#ifndef CABADGE_NOTIFICATION_STYLE_H
#define CABADGE_NOTIFICATION_STYLE_H
#include <stdint.h>
#include <string.h>

/* Apps without an entry fall back to their ANCS category. */
typedef struct {const char *app,*name;uint32_t color;} notification_style_t;
static inline notification_style_t notification_style(const char *app,int category){
    static const notification_style_t apps[]={
        {"com.tencent.xin","微信",0x07C160},{"com.tencent.mqq","QQ",0x12B7F5},
        {"com.apple.MobileSMS","信息",0x34C759},{"com.apple.mobilephone","电话",0x34C759},
        {"com.apple.facetime","FaceTime",0x34C759},{"com.apple.mobilemail","邮件",0x1A8CFF},
        {"com.apple.mobilecal","日历",0xFF3B30},{"com.apple.reminders","提醒事项",0xFF9500},
    };
    static const notification_style_t categories[]={
        {0,"通知",0x8E8E93},{0,"来电",0x34C759},{0,"未接来电",0xFF3B30},{0,"语音留言",0x34C759},
        {0,"社交",0x5E5CE6},{0,"日程",0xFF3B30},{0,"邮件",0x1A8CFF},{0,"新闻",0xFF2D55},
        {0,"健康",0xFF375F},{0,"财务",0x30B0C7},{0,"位置",0x0A84FF},{0,"娱乐",0xBF5AF2},
    };
    for(unsigned i=0;i<sizeof apps/sizeof *apps;i++)if(!strcmp(app,apps[i].app))return apps[i];
    return categories[category>=0&&category<(int)(sizeof categories/sizeof *categories)?category:0];
}
/* Bytes of the first UTF-8 character, for the monogram in the app disc. */
static inline int notification_initial_bytes(const char *name){
    uint8_t c=(uint8_t)name[0];return !c?0:c<0x80?1:(c>>5)==6?2:(c>>4)==14?3:4;
}
#endif
