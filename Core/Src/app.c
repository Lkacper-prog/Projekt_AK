/*
 * app.c
 *
 * Maszyna stanow aplikacji gry Ping Pong.
 *
 * Menu glowne:
 *   1. Graj
 *   2. Autorzy
 *   3. Opis gry
 *   4. Najwyzsze wyniki
 *
 * Nawigacja:
 *   UART : W/S lub strzalki - wybor, ENTER/SPACJA/D - zatwierdz, 1-4 - skrot, Q/ESC - powrot
 *   B1   : krotko - nastepna pozycja, dlugo (>0.6 s) - zatwierdz
 */
#include "main.h"
#include "app.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "input.h"
#include "uart_comm.h"
#include "pong.h"
#include "highscore.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#define FRAME_MS            20u
#define GAMEOVER_LOCK_MS    1000u
#define MENU_ITEMS          4u

/* ===================== Teksty do uzupelnienia ===================== */
#define AUTHOR_1    "Kacper Lapinski"
#define AUTHOR_2    "Imie Nazwisko"
#define COURSE      "Systemy wbudowane"
#define YEAR_TXT    "STM32L476RG  2026"
/* ================================================================== */

typedef enum
{
    ST_MENU = 0,
    ST_GAME,
    ST_AUTHORS,
    ST_DESC,
    ST_HISCORES,
    ST_GAMEOVER,
    ST_NAME
} app_state_t;

static const char *const menu_items[MENU_ITEMS] =
{
    "1. Graj",
    "2. Autorzy",
    "3. Opis gry",
    "4. Najwyzsze wyniki"
};

/* Opis gry - strony po 5 linii (max 21 znakow w linii, font 6x8) */
#define DESC_PAGES  3u
#define DESC_LINES  5u
static const char *const desc_title[DESC_PAGES] = { "OPIS GRY", "PUNKTACJA", "STEROWANIE" };
static const char *const desc_text[DESC_PAGES][DESC_LINES] =
{
    {
        "Klasyczny Ping Pong.",
        "Ty: lewa paletka,",
        "komputer: prawa.",
        "Odbijaj pilke i nie",
        "daj jej uciec!"
    },
    {
        "+1  za odbicie",
        "+3+poziom gdy CPU",
        "    nie odbije",
        "Masz 3 zycia.",
        "Poziom = szybsza gra"
    },
    {
        "UART: W/S, strzalki",
        "P-pauza  Q-wyjscie",
        "B1 trzymaj: gora",
        "B1 pusc   : dol",
        "Menu: B1 dlugo = OK"
    }
};

static app_state_t state;
static uint8_t  menu_sel;
static uint8_t  desc_page;
static uint32_t frame;
static uint32_t last_tick;
static uint32_t state_tick;
static uint32_t final_score;
static uint8_t  final_level;
static int      record_pos;
static char     name_buf[HS_NAME_LEN + 1];
static uint8_t  name_pos;
static bool     clear_confirm;

/* ===================== Pomocnicze funkcje rysowania ===================== */

static void draw_text(uint8_t x, uint8_t y, const char *s, const SSD1306_Font_t *f)
{
    ssd1306_SetCursor(x, y);
    ssd1306_WriteString((char *)s, *f, White);
}

static void draw_center(uint8_t y, const char *s, const SSD1306_Font_t *f)
{
    size_t w = strlen(s) * f->width;
    uint8_t x = (w < SSD1306_WIDTH) ? (uint8_t)((SSD1306_WIDTH - w) / 2u) : 0u;
    draw_text(x, y, s, f);
}

static void draw_title(const char *s)
{
    draw_center(0, s, &Font_6x8);
    ssd1306_Line(0, 9, SSD1306_WIDTH - 1, 9, White);
}

/* ===================== UART - komunikaty ===================== */

static void uart_menu(void)
{
    uart_print("\r\n==============================\r\n");
    uart_print("      PING PONG - STM32L476\r\n");
    uart_print("==============================\r\n");
    for (uint8_t i = 0; i < MENU_ITEMS; i++)
    {
        uart_print("  ");
        uart_print(menu_items[i]);
        uart_print("\r\n");
    }
    uart_print("W/S lub strzalki - wybor, ENTER - OK, 1-4 - skrot\r\n");
    uart_print("B1: krotko - dalej, dlugo - OK\r\n");
}

static void uart_authors(void)
{
    uart_print("\r\n----- AUTORZY -----\r\n");
    uart_print("  " AUTHOR_1 "\r\n");
    uart_print("  " AUTHOR_2 "\r\n");
    uart_print("  " COURSE " / " YEAR_TXT "\r\n");
    uart_print("Q/ESC/B1 - powrot\r\n");
}

static void uart_desc(void)
{
    uart_print("\r\n----- OPIS GRY -----\r\n");
    for (uint8_t p = 0; p < DESC_PAGES; p++)
    {
        uart_printf("[%s]\r\n", desc_title[p]);
        for (uint8_t l = 0; l < DESC_LINES; l++)
            uart_printf("  %s\r\n", desc_text[p][l]);
    }
    uart_print("W/S - strony, Q/ESC - powrot\r\n");
}

/* ===================== Przejscia miedzy stanami ===================== */

static void enter_state(app_state_t s)
{
    state = s;
    state_tick = HAL_GetTick();
    input_flush();

    switch (s)
    {
        case ST_MENU:
            uart_menu();
            break;
        case ST_GAME:
            pong_start();
            break;
        case ST_AUTHORS:
            uart_authors();
            break;
        case ST_DESC:
            desc_page = 0;
            uart_desc();
            break;
        case ST_HISCORES:
            clear_confirm = false;
            hs_print_uart();
            uart_print("Q/ESC/B1 - powrot, X - wyczysc tabele\r\n");
            break;
        case ST_GAMEOVER:
            final_score = pong_get_score();
            final_level = pong_get_level();
            record_pos = hs_position(final_score);
            if (record_pos >= 0)
                uart_printf("[GRA] NOWY REKORD! Miejsce %d w tabeli.\r\n", record_pos + 1);
            uart_print("ENTER/B1 - dalej\r\n");
            break;
        case ST_NAME:
            memcpy(name_buf, "AAA", HS_NAME_LEN + 1);
            name_pos = 0;
            uart_print("\r\nWpisz imie (3 znaki) i nacisnij ENTER.\r\n");
            uart_print("Strzalki gora/dol - zmiana litery, lewo/prawo - pozycja.\r\n");
            break;
    }
}

static void menu_select(uint8_t idx)
{
    switch (idx)
    {
        case 0: enter_state(ST_GAME);     break;
        case 1: enter_state(ST_AUTHORS);  break;
        case 2: enter_state(ST_DESC);     break;
        case 3: enter_state(ST_HISCORES); break;
        default: break;
    }
}

/* ===================== Obsluga stanow ===================== */

static void handle_menu(void)
{
    key_event_t ev;
    while (input_get_key(&ev))
    {
        switch (ev.code)
        {
            case KEY_UP:    menu_sel = (uint8_t)((menu_sel + MENU_ITEMS - 1u) % MENU_ITEMS); break;
            case KEY_DOWN:  menu_sel = (uint8_t)((menu_sel + 1u) % MENU_ITEMS); break;
            case KEY_OK:
            case KEY_RIGHT: menu_select(menu_sel); return;
            case KEY_CHAR:
                if (ev.ch >= '1' && ev.ch <= '4')
                {
                    menu_sel = (uint8_t)(ev.ch - '1');
                    menu_select(menu_sel);
                    return;
                }
                break;
            default: break;
        }
    }

    btn_event_t b = input_get_button();
    if (b == BTN_SHORT)
        menu_sel = (uint8_t)((menu_sel + 1u) % MENU_ITEMS);
    else if (b == BTN_LONG)
        menu_select(menu_sel);
}

static void draw_menu(void)
{
    ssd1306_Fill(Black);
    draw_center(0, "PING PONG", &Font_7x10);
    ssd1306_Line(0, 11, SSD1306_WIDTH - 1, 11, White);

    for (uint8_t i = 0; i < MENU_ITEMS; i++)
    {
        uint8_t y = (uint8_t)(15u + i * 12u);
        draw_text(4, y, menu_items[i], &Font_6x8);
        if (i == menu_sel)
            ssd1306_InvertRectangle(0, (uint8_t)(y - 2u), SSD1306_WIDTH - 1, (uint8_t)(y + 9u));
    }
    ssd1306_UpdateScreen();
}

static void handle_game(void)
{
    key_event_t ev;
    while (input_get_key(&ev))
    {
        if (ev.code == KEY_BACK)
        {
            uart_print("[GRA] Przerwano gre.\r\n");
            enter_state(ST_GAMEOVER);
            return;
        }
        pong_on_key(&ev);
    }
    (void)input_get_button(); /* w grze B1 dziala przez przytrzymanie */

    if (!pong_update(input_button_held()))
    {
        pong_draw();
        HAL_Delay(600);
        enter_state(ST_GAMEOVER);
        return;
    }
    pong_draw();
}

static bool back_pressed(void)
{
    key_event_t ev;
    bool back = false;
    while (input_get_key(&ev))
    {
        if (ev.code == KEY_BACK || ev.code == KEY_OK || ev.code == KEY_LEFT)
            back = true;
    }
    if (input_get_button() != BTN_NONE)
        back = true;
    return back;
}

static void handle_authors(void)
{
    if (back_pressed())
    {
        enter_state(ST_MENU);
        return;
    }

    ssd1306_Fill(Black);
    draw_title("AUTORZY");
    draw_center(15, AUTHOR_1, &Font_6x8);
    draw_center(26, AUTHOR_2, &Font_6x8);
    draw_center(41, COURSE, &Font_6x8);
    draw_center(52, YEAR_TXT, &Font_6x8);
    ssd1306_UpdateScreen();
}

static void handle_desc(void)
{
    key_event_t ev;
    while (input_get_key(&ev))
    {
        switch (ev.code)
        {
            case KEY_UP:
            case KEY_LEFT:
                if (desc_page > 0) desc_page--;
                break;
            case KEY_DOWN:
            case KEY_RIGHT:
            case KEY_OK:
                if (desc_page + 1u < DESC_PAGES)
                    desc_page++;
                else if (ev.code == KEY_OK)
                {
                    enter_state(ST_MENU);
                    return;
                }
                break;
            case KEY_BACK:
                enter_state(ST_MENU);
                return;
            default:
                break;
        }
    }

    btn_event_t b = input_get_button();
    if (b == BTN_SHORT)
    {
        if (desc_page + 1u < DESC_PAGES)
            desc_page++;
        else
        {
            enter_state(ST_MENU);
            return;
        }
    }
    else if (b == BTN_LONG)
    {
        enter_state(ST_MENU);
        return;
    }

    char buf[24];
    ssd1306_Fill(Black);
    snprintf(buf, sizeof(buf), "%s %u/%u", desc_title[desc_page],
             (unsigned)(desc_page + 1u), (unsigned)DESC_PAGES);
    draw_title(buf);
    for (uint8_t l = 0; l < DESC_LINES; l++)
        draw_text(0, (uint8_t)(13u + l * 10u), desc_text[desc_page][l], &Font_6x8);
    ssd1306_UpdateScreen();
}

static void handle_hiscores(void)
{
    key_event_t ev;
    while (input_get_key(&ev))
    {
        if (ev.code == KEY_BACK || ev.code == KEY_OK || ev.code == KEY_LEFT)
        {
            enter_state(ST_MENU);
            return;
        }
        if (ev.code == KEY_CHAR && (ev.ch == 'x' || ev.ch == 'X'))
        {
            clear_confirm = true;
            uart_print("Na pewno wyczyscic tabele? (Y/N)\r\n");
        }
        else if (clear_confirm && ev.code == KEY_CHAR && (ev.ch == 'y' || ev.ch == 'Y'))
        {
            clear_confirm = false;
            hs_clear();
            hs_print_uart();
        }
        else if (clear_confirm)
        {
            clear_confirm = false;
            uart_print("Anulowano.\r\n");
        }
    }
    if (input_get_button() != BTN_NONE)
    {
        enter_state(ST_MENU);
        return;
    }

    char buf[24];
    ssd1306_Fill(Black);
    draw_title("NAJWYZSZE WYNIKI");
    for (uint8_t i = 0; i < HS_COUNT; i++)
    {
        const hs_entry_t *e = hs_get(i);
        snprintf(buf, sizeof(buf), "%u. %-3s %8lu", (unsigned)(i + 1u), e->name, (unsigned long)e->score);
        draw_text(8, (uint8_t)(14u + i * 10u), buf, &Font_6x8);
    }
    ssd1306_UpdateScreen();
}

static void handle_gameover(void)
{
    bool go = false;
    key_event_t ev;
    while (input_get_key(&ev))
    {
        if (ev.code == KEY_OK || ev.code == KEY_BACK)
            go = true;
    }
    if (input_get_button() != BTN_NONE)
        go = true;

    if (go && (HAL_GetTick() - state_tick) >= GAMEOVER_LOCK_MS)
    {
        if (record_pos >= 0)
            enter_state(ST_NAME);
        else
            enter_state(ST_MENU);
        return;
    }

    char buf[24];
    ssd1306_Fill(Black);
    draw_center(2, "KONIEC GRY", &Font_11x18);
    snprintf(buf, sizeof(buf), "Wynik: %lu", (unsigned long)final_score);
    draw_center(25, buf, &Font_6x8);
    snprintf(buf, sizeof(buf), "Poziom: %u", (unsigned)final_level);
    draw_center(35, buf, &Font_6x8);
    if (record_pos >= 0 && ((frame / 15u) % 2u) == 0u)
    {
        snprintf(buf, sizeof(buf), "NOWY REKORD! #%d", record_pos + 1);
        draw_center(45, buf, &Font_6x8);
    }
    draw_center(56, "ENTER / B1 - dalej", &Font_6x8);
    ssd1306_UpdateScreen();
}

static void name_confirm(void)
{
    uart_printf("[FLASH] Zapisywanie wyniku %lu dla '%s'...\r\n", (unsigned long)final_score, name_buf);
    hs_insert(name_buf, final_score);
    enter_state(ST_HISCORES);
}

static char next_char(char c, int dir)
{
    static const char charset[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    const int n = (int)(sizeof(charset) - 1);
    const char *p = strchr(charset, c);
    int idx = p ? (int)(p - charset) : 0;
    idx = (idx + dir + n) % n;
    return charset[idx];
}

static void handle_name(void)
{
    key_event_t ev;
    while (input_get_key(&ev))
    {
        /* bezposrednio wpisane litery/cyfry */
        if (ev.ch != 0 && isalnum((unsigned char)ev.ch))
        {
            name_buf[name_pos] = (char)toupper((unsigned char)ev.ch);
            if (name_pos < HS_NAME_LEN - 1u)
                name_pos++;
            continue;
        }
        switch (ev.code)
        {
            case KEY_UP:    name_buf[name_pos] = next_char(name_buf[name_pos], 1);  break;
            case KEY_DOWN:  name_buf[name_pos] = next_char(name_buf[name_pos], -1); break;
            case KEY_RIGHT: if (name_pos < HS_NAME_LEN - 1u) name_pos++; break;
            case KEY_LEFT:
            case KEY_BACKSPACE:
                if (name_pos > 0) name_pos--;
                break;
            case KEY_OK:
                name_confirm();
                return;
            case KEY_BACK:
                uart_print("Pominieto zapis wyniku.\r\n");
                enter_state(ST_MENU);
                return;
            default:
                break;
        }
    }

    btn_event_t b = input_get_button();
    if (b == BTN_SHORT)
        name_buf[name_pos] = next_char(name_buf[name_pos], 1);
    else if (b == BTN_LONG)
    {
        if (name_pos < HS_NAME_LEN - 1u)
            name_pos++;
        else
        {
            name_confirm();
            return;
        }
    }

    char buf[24];
    ssd1306_Fill(Black);
    draw_center(0, "NOWY REKORD!", &Font_7x10);
    snprintf(buf, sizeof(buf), "Wynik: %lu  #%d", (unsigned long)final_score, record_pos + 1);
    draw_center(13, buf, &Font_6x8);

    for (uint8_t i = 0; i < HS_NAME_LEN; i++)
    {
        uint8_t x = (uint8_t)(31u + i * 24u);
        char s[2] = { name_buf[i], '\0' };
        draw_text(x, 25, s, &Font_11x18);
        if (i == name_pos && ((frame / 10u) % 2u) == 0u)
            ssd1306_FillRectangle(x, 45, (uint8_t)(x + 10u), 46, White);
    }
    draw_center(55, "ENTER/B1 dlugo = OK", &Font_6x8);
    ssd1306_UpdateScreen();
}

/* ===================== API ===================== */

static void splash(void)
{
    ssd1306_Fill(Black);
    draw_center(8, "PING", &Font_16x26);
    ssd1306_DrawRectangle(0, 0, SSD1306_WIDTH - 1, SSD1306_HEIGHT - 1, White);
    draw_center(38, "PONG", &Font_11x18);
    ssd1306_UpdateScreen();
    HAL_Delay(1500);
}

void app_init(void)
{
    uart_comm_init();
    input_init();
    ssd1306_Init();

    uart_print("\r\n\r\n*** PING PONG STM32 - start ***\r\n");
    hs_init();

    splash();

    menu_sel = 0;
    frame = 0;
    last_tick = HAL_GetTick();
    enter_state(ST_MENU);
}

void app_loop(void)
{
    input_update();

    uint32_t now = HAL_GetTick();
    if ((now - last_tick) < FRAME_MS)
        return;
    last_tick = now;
    frame++;

    switch (state)
    {
        case ST_MENU:     handle_menu(); if (state == ST_MENU) draw_menu(); break;
        case ST_GAME:     handle_game();     break;
        case ST_AUTHORS:  handle_authors();  break;
        case ST_DESC:     handle_desc();     break;
        case ST_HISCORES: handle_hiscores(); break;
        case ST_GAMEOVER: handle_gameover(); break;
        case ST_NAME:     handle_name();     break;
        default:          enter_state(ST_MENU); break;
    }
}
