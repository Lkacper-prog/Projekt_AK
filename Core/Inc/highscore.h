/*
 * highscore.h
 *
 * Tabela najlepszych wynikow zapisywana w pamieci nieulotnej (wewnetrzna Flash STM32L476).
 * Wykorzystywana jest ostatnia strona Flash (2 KB, Bank 2, strona 255, adres 0x080FF800),
 * ktora jest wylaczona z obszaru programu w skrypcie linkera (STM32L476RGTX_FLASH.ld).
 */
#ifndef INC_HIGHSCORE_H_
#define INC_HIGHSCORE_H_

#include <stdint.h>
#include <stdbool.h>

#define HS_COUNT        5u
#define HS_NAME_LEN     3u
#define HS_FLASH_ADDR   0x080FF800u

typedef struct
{
    char     name[HS_NAME_LEN + 1]; /* 3 znaki + '\0' */
    uint32_t score;
} hs_entry_t;

void              hs_init(void);                     /* odczyt z Flash (lub wartosci domyslne) */
const hs_entry_t *hs_get(uint8_t idx);
int               hs_position(uint32_t score);       /* miejsce 0..HS_COUNT-1 lub -1 */
bool              hs_insert(const char *name, uint32_t score);
bool              hs_clear(void);
bool              hs_loaded_from_flash(void);
void              hs_print_uart(void);

#endif /* INC_HIGHSCORE_H_ */
