/*
 * pong.h
 *
 * Logika i rysowanie gry Ping Pong (gracz vs komputer) na wyswietlaczu OLED 128x64.
 */
#ifndef INC_PONG_H_
#define INC_PONG_H_

#include <stdint.h>
#include <stdbool.h>
#include "input.h"

void     pong_start(void);
void     pong_on_key(const key_event_t *ev);
bool     pong_update(bool button_held);   /* false = koniec gry */
void     pong_draw(void);
void     pong_toggle_pause(void);
uint32_t pong_get_score(void);
uint8_t  pong_get_level(void);

#endif /* INC_PONG_H_ */
