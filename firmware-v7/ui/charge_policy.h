#pragma once
#include <stdbool.h>
#include <stdint.h>

/* CHRG/STDBY only drive LEDs on c7c59dff, so charging is inferred by briefly
   disabling the TP4056 and measuring how far the battery terminal voltage falls. */
enum { CHARGE_UNKNOWN, CHARGE_IDLE, CHARGE_ACTIVE, CHARGE_FULL, CHARGE_PAUSED, CHARGE_USB_ONLY };
enum { CHARGE_PAUSE_NONE, CHARGE_PAUSE_VOLTAGE, CHARGE_PAUSE_TEMPERATURE, CHARGE_PAUSE_TIMER };
enum {
    CHARGE_ACTIVE_DELTA_MV=30, CHARGE_FULL_MV=4100, CHARGE_OVER_MV=4350, CHARGE_RESUME_MV=4100,
    CHARGE_HOT_C=70, CHARGE_COOL_C=60, CHARGE_PROBE_MS=20000, CHARGE_FULL_PROBE_MS=300000,
    CHARGE_FIRST_PROBE_MS=4000, CHARGE_TIMEOUT_MS=4*3600*1000
};

typedef struct {
    int state,reason,candidate,on_mv,delta_mv;
    bool started,probing;
    uint32_t next_probe,active_since;
} badge_charge_t;

static inline bool badge_charge_valid(int mv){return mv>=1000&&mv<=4500;}

/* Called once per battery sample; returns the CHG_ALLOW level until the next sample. */
static inline bool badge_charge_sample(badge_charge_t *c,int mv,int temp_c,uint32_t now){
    if(!c->started){c->started=true;c->next_probe=now+CHARGE_FIRST_PROBE_MS;}
    if(c->state==CHARGE_PAUSED){
        bool clear=c->reason==CHARGE_PAUSE_VOLTAGE?badge_charge_valid(mv)&&mv<CHARGE_RESUME_MV:
                   c->reason==CHARGE_PAUSE_TEMPERATURE?temp_c<CHARGE_COOL_C:false;
        if(!clear)return false;
        c->state=CHARGE_UNKNOWN;c->reason=CHARGE_PAUSE_NONE;c->candidate=CHARGE_UNKNOWN;c->probing=false;c->next_probe=now+CHARGE_FIRST_PROBE_MS;
    }
    int pause=temp_c>=CHARGE_HOT_C?CHARGE_PAUSE_TEMPERATURE:
              !c->probing&&badge_charge_valid(mv)&&mv>=CHARGE_OVER_MV?CHARGE_PAUSE_VOLTAGE:
              c->state==CHARGE_ACTIVE&&(uint32_t)(now-c->active_since)>=CHARGE_TIMEOUT_MS?CHARGE_PAUSE_TIMER:CHARGE_PAUSE_NONE;
    if(pause){c->state=CHARGE_PAUSED;c->reason=pause;c->probing=false;return false;}
    if(c->probing){
        c->probing=false;c->next_probe=now+CHARGE_PROBE_MS;
        if(!badge_charge_valid(mv)||!badge_charge_valid(c->on_mv)){c->state=CHARGE_UNKNOWN;c->candidate=CHARGE_UNKNOWN;return true;}
        c->delta_mv=c->on_mv-mv;
        int seen=c->delta_mv>=CHARGE_ACTIVE_DELTA_MV?CHARGE_ACTIVE:mv>=CHARGE_FULL_MV?CHARGE_FULL:CHARGE_IDLE;
        /* Two matching probes keep radio load steps from flipping the state. */
        if(seen==c->candidate&&seen!=c->state){
            if(seen==CHARGE_ACTIVE)c->active_since=now;
            c->state=seen;
        }
        c->candidate=seen;
        if(c->state==CHARGE_FULL)c->next_probe=now+CHARGE_FULL_PROBE_MS;
        return true;
    }
    if((int32_t)(now-c->next_probe)>=0){
        c->on_mv=mv;c->probing=true;
        return false;
    }
    return true;
}
