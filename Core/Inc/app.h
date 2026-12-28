/*
 * app.h
 *
 * Maszyna stanow aplikacji: ekran startowy, menu glowne, gra, autorzy,
 * opis gry, najwyzsze wyniki, koniec gry, wpisywanie imienia.
 */
#ifndef INC_APP_H_
#define INC_APP_H_

void app_init(void);   /* wywolac raz po inicjalizacji peryferiow */
void app_loop(void);   /* wywolywac w petli while(1) */

#endif /* INC_APP_H_ */
