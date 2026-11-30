#ifndef CABADGE_CTS_TIME_H
#define CABADGE_CTS_TIME_H
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Bluetooth Current Time Service. Current Time (0x2A2B) carries local wall time;
   Local Time Information (0x2A0F) gives the offset in 15-minute steps plus DST. */
static inline int cts_zone_minutes(const uint8_t *p,size_t n){
    if(n<2||p[0]==0x80)return INT_MIN;
    int zone=(int8_t)p[0],dst=p[1]==255?0:p[1];
    if(zone< -48||zone>56||(dst!=0&&dst!=2&&dst!=4&&dst!=8))return INT_MIN;
    return (zone+dst)*15;
}
static inline bool cts_local_ms(const uint8_t *p,size_t n,int64_t *out){
    if(n<7)return false;
    int y=p[0]|p[1]<<8,m=p[2],d=p[3],h=p[4],mi=p[5],s=p[6];
    if(y<2024||y>2099||m<1||m>12||d<1||d>31||h>23||mi>59||s>59)return false;
    int yy=y-(m<=2),era=yy/400;unsigned yoe=(unsigned)(yy-era*400);
    unsigned doy=(153u*(unsigned)(m>2?m-3:m+9)+2)/5+(unsigned)d-1,doe=yoe*365+yoe/4-yoe/100+doy;
    int64_t days=(int64_t)era*146097+doe-719468;
    *out=(days*86400+h*3600+mi*60+s)*1000+(n>8?p[8]*1000/256:0); /* p[7] is the weekday */
    return true;
}
#endif
