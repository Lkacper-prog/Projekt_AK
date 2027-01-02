/*
 * input.c
 *
 * Wejscie: UART (klawiatura PC) + przycisk B1 (PC13, aktywny stanem niskim).
 */
#include "main.h"
#include "input.h"
#include "uart_comm.h"

#define KEYQ_SIZE        16u
#define DEBOUNCE_MS      30u
#define ESC_TIMEOUT_MS   50u

/* ---- kolejka zdarzen klawiatury ---- */
static key_event_t keyq[KEYQ_SIZE];
static uint8_t keyq_head = 0, keyq_tail = 0;

/* ---- parser sekwencji ESC [ A/B/C/D (strzalki w terminalu) ---- */
static uint8_t  esc_state = 0;   /* 0 - brak, 1 - po ESC, 2 - po ESC [ */
static uint32_t esc_tick  = 0;
static char     last_char = 0;

/* ---- przycisk B1 ---- */
static bool        b_stable   = false;
static bool        b_last_raw = false;
static uint32_t    b_change_t = 0;
static uint32_t    b_press_t  = 0;
static bool        b_long_fired = false;
static btn_event_t b_pending  = BTN_NONE;

static void push_key(key_code_t code, char ch)
{
    uint8_t next = (uint8_t)((keyq_head + 1u) % KEYQ_SIZE);
    if (next == keyq_tail)
        return; /* kolejka pelna */
    keyq[keyq_head].code = code;
    keyq[keyq_head].ch = ch;
    keyq_head = next;
}

static void parse_char(char c, uint32_t now)
{
    if (esc_state == 1)
    {
        if (c == '[')
        {
            esc_state = 2;
            return;
        }
        esc_state = 0;
        push_key(KEY_BACK, 0); /* samotny ESC */
        /* dalej przetwarzamy biezacy znak */
    }
    else if (esc_state == 2)
    {
        esc_state = 0;
        switch (c)
        {
            case 'A': push_key(KEY_UP, 0);    break;
            case 'B': push_key(KEY_DOWN, 0);  break;
            case 'C': push_key(KEY_RIGHT, 0); break;
            case 'D': push_key(KEY_LEFT, 0);  break;
            default: break;
        }
        return;
    }

    if (c == 27)
    {
        esc_state = 1;
        esc_tick = now;
        return;
    }

    switch (c)
    {
        case 'w': case 'W': push_key(KEY_UP, c);    break;
        case 's': case 'S': push_key(KEY_DOWN, c);  break;
        case 'a': case 'A': push_key(KEY_LEFT, c);  break;
        case 'd': case 'D': push_key(KEY_RIGHT, c); break;
        case 'q': case 'Q': push_key(KEY_BACK, c);  break;
        case 'p': case 'P': push_key(KEY_PAUSE, c); break;
        case ' ':           push_key(KEY_OK, c);    break;
        case '\r':          push_key(KEY_OK, c);    break;
        case '\n':
            if (last_char != '\r')
                push_key(KEY_OK, c);
            break;
        case 8: case 127:   push_key(KEY_BACKSPACE, c); break;
        default:
            if (c >= 32 && c < 127)
                push_key(KEY_CHAR, c);
            break;
    }
    last_char = c;
}

void input_init(void)
{
    keyq_head = keyq_tail = 0;
    esc_state = 0;
    b_stable = b_last_raw = (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_RESET);
    b_change_t = HAL_GetTick();
    b_long_fired = true; /* nie generuj zdarzen jesli przycisk wcisniety przy starcie */
    b_pending = BTN_NONE;
}

void input_update(void)
{
    uint32_t now = HAL_GetTick();

    /* --- przycisk B1 z eliminacja drgan stykow --- */
    bool raw = (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_RESET);
    if (raw != b_last_raw)
    {
        b_last_raw = raw;
        b_change_t = now;
    }
    if (raw != b_stable && (now - b_change_t) >= DEBOUNCE_MS)
    {
        b_stable = raw;
        if (raw)
        {
            b_press_t = now;
            b_long_fired = false;
        }
        else if (!b_long_fired)
        {
            b_pending = BTN_SHORT;
        }
    }
    if (b_stable && !b_long_fired && (now - b_press_t) >= BTN_LONG_MS)
    {
        b_long_fired = true;
        b_pending = BTN_LONG;
    }

    /* --- UART --- */
    char c;
    while (uart_comm_getc(&c))
        parse_char(c, now);

    if (esc_state == 1 && (now - esc_tick) > ESC_TIMEOUT_MS)
    {
        esc_state = 0;
        push_key(KEY_BACK, 0);
    }
}

bool input_get_key(key_event_t *ev)
{
    if (keyq_head == keyq_tail)
        return false;
    *ev = keyq[keyq_tail];
    keyq_tail = (uint8_t)((keyq_tail + 1u) % KEYQ_SIZE);
    return true;
}

btn_event_t input_get_button(void)
{
    btn_event_t e = b_pending;
    b_pending = BTN_NONE;
    return e;
}

bool input_button_held(void)
{
    return b_stable;
}

void input_flush(void)
{
    char c;
    while (uart_comm_getc(&c))
    {
        /* odrzucamy zalegle znaki z UART (np. autorepetycja klawisza) */
    }
    esc_state = 0;
    keyq_tail = keyq_head;
    b_pending = BTN_NONE;
}
