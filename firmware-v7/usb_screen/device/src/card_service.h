#ifndef CABADGE_CARD_SERVICE_H
#define CABADGE_CARD_SERVICE_H
#include "ui/badge_ui.h"
#include <stddef.h>
#include <stdint.h>

typedef enum { CARD_IDLE, CARD_PAIRING, CARD_WAITING, CARD_EXPIRED, CARD_SYNCING, CARD_FAILED } card_phase_t;
/* error: HTTP status, or negative for local faults; generation changes whenever the stored card does. */
typedef struct {card_phase_t phase;int error;bool bound;char code[9],url[96];uint32_t generation;} card_status_t;

void card_service_init(badge_state_t *state);
void card_service_status(card_status_t *out);
void card_service_pair(void);
void card_service_forget(void);
void card_service_sync(void);
/* Maps the stored bundle read-only; handle must hold an esp_partition_mmap_handle_t. */
const uint8_t *card_service_map(size_t *size,void *handle);
void card_service_unmap(void *handle);
/* NimBLE host task: one write on the card characteristic; returns the length of a reply to notify. */
size_t card_service_ble_write(const uint8_t *data,size_t n,uint8_t out[6]);
void card_service_ble_closed(void);
/* Implemented by ble_service: notifies the phone from any task. */
void ble_service_card_notify(const uint8_t *data,size_t n);
/* GUI task only. */
void card_service_ui_init(void);
void card_service_poll(void);
int card_service_load_result(void);
void card_service_sheet(bool open);
void card_service_rx(uint32_t *got,uint32_t *size);
/* esp_err_t of the last failed open, the esp-tls error and the mbedTLS verification flags. */
void card_service_net_error(int out[3]);
#endif
