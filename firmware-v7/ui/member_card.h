#ifndef CABADGE_MEMBER_CARD_H
#define CABADGE_MEMBER_CARD_H
#include "badge_ui.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void member_card_create(lv_obj_t *page);
/* Decodes the bundle into PSRAM images; data may be unmapped once this returns. */
bool member_card_load(const uint8_t *data,size_t n);
void member_card_clear(void);
bool member_card_loaded(void);
void member_card_motion(float x,float y,bool available);
void member_card_step(bool visible,bool reduced_motion);
/* Returns false when no card is loaded, so the caller can offer binding instead. */
bool member_card_flip(bool reduced_motion);
void member_card_front(void);

typedef void (*member_card_action_t)(int action);
typedef struct {const char *title,*text,*code,*url;const char *buttons[2];int actions[2];} member_card_sheet_t;
/* NULL hides the sheet. */
void member_card_sheet(const member_card_sheet_t *sheet,member_card_action_t on_action);
bool member_card_sheet_open(void);
#endif
