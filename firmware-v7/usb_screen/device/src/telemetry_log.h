#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Fixed NVS footprint (about 2 KB): the sample ring overwrites its oldest entries, and abnormal resets
   go to a separate list that routine samples never evict. 160 samples cover about 13 hours unplugged. */
enum { TELEMETRY_RECORDS=160, TELEMETRY_EVENTS=16, TELEMETRY_PERIOD_MS=5*60*1000, TELEMETRY_USB_PERIOD_MS=30*60*1000 };

typedef struct __attribute__((packed)) {
    uint16_t boot;
    uint8_t reset_reason,flags; /* flags: bit0 USB host, bit1 charge allowed, bit2 screen asleep */
    uint32_t uptime_s;
    uint16_t battery_mv;
    int8_t die_c;
    uint8_t reserved;
} telemetry_record_t;

void telemetry_init(void);
void telemetry_sample(int battery_mv,int die_c,bool usb_host,bool charge_allowed,bool asleep);
size_t telemetry_json(char *out,size_t n);
void telemetry_clear(void);
/* Abnormal resets since the log was last cleared. */
unsigned telemetry_abnormal_count(void);
