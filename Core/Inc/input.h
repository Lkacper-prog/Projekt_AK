/*
 * input.h
 *
 * Obsluga wejscia:
 *  - klawiatura komputera przez UART (W/S/A/D, strzalki, ENTER, SPACJA, Q, ESC, P, cyfry, litery),
 *  - przycisk uzytkownika B1 (PC13) na plytce Nucleo: krotkie / dlugie nacisniecie, przytrzymanie.
 */
#ifndef INC_INPUT_H_
#define INC_INPUT_H_

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    KEY_NONE = 0,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_OK,
    KEY_BACK,
    KEY_PAUSE,
    KEY_BACKSPACE,
    KEY_CHAR
} key_code_t;

typedef struct
{
    key_code_t code;
    char ch;            /* oryginalny znak (0 dla strzalek / ESC) */
} key_event_t;

typedef enum
{
    BTN_NONE = 0,
    BTN_SHORT,
    BTN_LONG
} btn_event_t;

#define BTN_LONG_MS     600u

void        input_init(void);
void        input_update(void);              /* wywolywac jak najczesciej w petli glownej */
bool        input_get_key(key_event_t *ev);  /* pobiera zdarzenie klawiatury z kolejki   */
btn_event_t input_get_button(void);          /* pobiera zdarzenie przycisku B1           */
bool        input_button_held(void);         /* B1 aktualnie wcisniety                   */
void        input_flush(void);               /* czysci zalegle zdarzenia                 */

#endif /* INC_INPUT_H_ */
