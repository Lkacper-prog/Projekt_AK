/*
 * pong.c
 *
 * Gra Ping Pong: gracz (lewa paletka) kontra komputer (prawa paletka).
 *
 * Zasady:
 *  - gracz ma 3 zycia,
 *  - +1 punkt za kazde odbicie pilki,
 *  - +(3 + poziom) punktow, gdy komputer nie odbije pilki -> poziom rosnie
 *    (szybsza pilka i lepszy przeciwnik),
 *  - utrata zycia, gdy gracz nie odbije pilki; po utracie wszystkich zyc koniec gry.
 *
 * Sterowanie:
 *  - UART: W/S lub strzalki gora/dol, P - pauza, Q/ESC - wyjscie,
 *  - przycisk B1: po pierwszym nacisnieciu tryb "jednego przycisku":
 *    przytrzymany -> paletka w gore, puszczony -> paletka w dol.
 *
 * Gra jest aktualizowana co 20 ms (50 FPS).
 */
#include "main.h"
#include "pong.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "uart_comm.h"

#include <stdio.h>
#include <string.h>

#define SCREEN_W          128
#define SCREEN_H          64
#define HUD_LINE_Y        9
#define FIELD_TOP         11
#define FIELD_BOTTOM      63          /* wlacznie */

#define PADDLE_W          2
#define PADDLE_H          14
#define PLAYER_X          2
#define CPU_X             (SCREEN_W - 2 - PADDLE_W)
#define BALL_S            3

#define PLAYER_SPEED      2.2f
#define BALL_START_SPEED  1.4f
#define BALL_MAX_SPEED    3.6f
#define BALL_SPEEDUP      1.06f
#define START_LIVES       3
#define MAX_LEVEL         9
#define SERVE_DELAY       45          /* klatek (~0.9 s) */
#define UART_HOLD_MS      140u

static float ball_x, ball_y, ball_vx, ball_vy, ball_speed;
static float player_y, cpu_y, cpu_err;
static uint8_t  lives, level;
static uint32_t score, hits;
static uint16_t serve_timer;
static bool     paused, over, one_button, btn_armed;
static int8_t   uart_dir;
static uint32_t uart_dir_until;
static uint32_t frame;
static uint32_t rng_state = 0x12345678u;

/* ------------------------------------------------------------------ */

static uint32_t rng(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return x;
}

static float rnd_range(float a, float b)
{
    return a + (b - a) * (float)(rng() % 1001u) / 1000.0f;
}

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float cpu_speed(void)
{
    float s = 0.9f + 0.15f * (float)(level - 1);
    return (s > 2.4f) ? 2.4f : s;
}

static float cpu_error_range(void)
{
    float e = 9.0f - (float)level;
    return (e < 2.0f) ? 2.0f : e;
}

static void serve(int dir)
{
    ball_x = (SCREEN_W - BALL_S) / 2.0f;
    ball_y = (FIELD_TOP + FIELD_BOTTOM + 1 - BALL_S) / 2.0f;
    ball_speed = clampf(BALL_START_SPEED + 0.15f * (float)(level - 1), BALL_START_SPEED, BALL_MAX_SPEED);
    ball_vx = (float)dir * ball_speed;
    ball_vy = rnd_range(-0.7f, 0.7f) * ball_speed;
    serve_timer = SERVE_DELAY;
    cpu_err = rnd_range(-cpu_error_range(), cpu_error_range());
}

static void bounce(float paddle_y, int dir)
{
    float off = ((ball_y + BALL_S / 2.0f) - (paddle_y + PADDLE_H / 2.0f)) / (PADDLE_H / 2.0f);
    off = clampf(off, -1.0f, 1.0f);
    ball_speed = clampf(ball_speed * BALL_SPEEDUP, BALL_START_SPEED, BALL_MAX_SPEED);
    ball_vx = (float)dir * ball_speed;
    ball_vy = off * ball_speed * 0.85f;

    /* unikamy idealnie poziomego lotu pilki (nudna, nieskonczona wymiana) */
    float min_vy = 0.2f * ball_speed;
    if (ball_vy > -min_vy && ball_vy < min_vy)
        ball_vy = (rng() & 1u) ? min_vy : -min_vy;
}

/* prostokat z obcinaniem do ekranu (wspolrzedne moga byc ujemne) */
static void fill_rect(int x, int y, int w, int h)
{
    for (int yy = y; yy < y + h; yy++)
    {
        if (yy < 0 || yy >= SCREEN_H) continue;
        for (int xx = x; xx < x + w; xx++)
        {
            if (xx < 0 || xx >= SCREEN_W) continue;
            ssd1306_DrawPixel((uint8_t)xx, (uint8_t)yy, White);
        }
    }
}

/* ------------------------------------------------------------------ */

void pong_start(void)
{
    rng_state ^= HAL_GetTick() ^ (SysTick->VAL << 8);
    if (rng_state == 0) rng_state = 0xA5A5A5A5u;

    score = 0;
    hits = 0;
    lives = START_LIVES;
    level = 1;
    paused = false;
    over = false;
    one_button = false;
    btn_armed = false;   /* B1 aktywny dopiero po puszczeniu (np. po dlugim nacisnieciu w menu) */
    uart_dir = 0;
    frame = 0;
    player_y = (FIELD_TOP + FIELD_BOTTOM + 1 - PADDLE_H) / 2.0f;
    cpu_y = player_y;
    serve(1);

    uart_print("\r\n[GRA] Start! Sterowanie: W/S lub strzalki, P - pauza, Q - wyjscie.\r\n");
    uart_print("[GRA] Przycisk B1: trzymaj = paletka w gore, pusc = w dol.\r\n");
}

void pong_on_key(const key_event_t *ev)
{
    uint32_t now = HAL_GetTick();
    switch (ev->code)
    {
        case KEY_UP:
            uart_dir = -1;
            uart_dir_until = now + UART_HOLD_MS;
            one_button = false;
            break;
        case KEY_DOWN:
            uart_dir = 1;
            uart_dir_until = now + UART_HOLD_MS;
            one_button = false;
            break;
        case KEY_PAUSE:
            pong_toggle_pause();
            break;
        default:
            break;
    }
}

void pong_toggle_pause(void)
{
    paused = !paused;
    uart_print(paused ? "[GRA] Pauza\r\n" : "[GRA] Wznowiono\r\n");
}

bool pong_update(bool button_held)
{
    if (over)
        return false;

    frame++;
    if (paused)
        return true;

    uint32_t now = HAL_GetTick();

    /* ---- ruch gracza ---- */
    if (!button_held)
        btn_armed = true;
    if (button_held && btn_armed && !one_button)
        one_button = true;

    int dir = 0;
    if (uart_dir != 0 && (int32_t)(uart_dir_until - now) > 0)
        dir = uart_dir;
    else
    {
        uart_dir = 0;
        if (one_button)
            dir = button_held ? -1 : 1;
    }
    player_y = clampf(player_y + (float)dir * PLAYER_SPEED, FIELD_TOP, FIELD_BOTTOM + 1 - PADDLE_H);

    /* ---- ruch komputera ---- */
    float target;
    if (ball_vx > 0.0f && serve_timer == 0)
        target = ball_y + BALL_S / 2.0f - PADDLE_H / 2.0f + cpu_err;
    else
        target = (FIELD_TOP + FIELD_BOTTOM + 1 - PADDLE_H) / 2.0f;

    float d = target - cpu_y;
    float cs = cpu_speed();
    d = clampf(d, -cs, cs);
    cpu_y = clampf(cpu_y + d, FIELD_TOP, FIELD_BOTTOM + 1 - PADDLE_H);

    /* ---- serwis ---- */
    if (serve_timer > 0)
    {
        serve_timer--;
        return true;
    }

    /* ---- ruch pilki ---- */
    float prev_x = ball_x;
    ball_x += ball_vx;
    ball_y += ball_vy;

    if (ball_y < FIELD_TOP)
    {
        ball_y = FIELD_TOP;
        ball_vy = -ball_vy;
    }
    if (ball_y > FIELD_BOTTOM + 1 - BALL_S)
    {
        ball_y = FIELD_BOTTOM + 1 - BALL_S;
        ball_vy = -ball_vy;
    }

    const float player_edge = (float)(PLAYER_X + PADDLE_W);
    const float cpu_edge = (float)CPU_X;

    /* odbicie od paletki gracza */
    if (ball_vx < 0.0f && prev_x >= player_edge && ball_x < player_edge)
    {
        if (ball_y + BALL_S >= player_y && ball_y <= player_y + PADDLE_H)
        {
            ball_x = player_edge;
            bounce(player_y, 1);
            hits++;
            score += 1;
            cpu_err = rnd_range(-cpu_error_range(), cpu_error_range());
            uart_printf("[GRA] Odbicie #%lu, punkty: %lu\r\n", (unsigned long)hits, (unsigned long)score);
        }
    }
    /* odbicie od paletki komputera */
    else if (ball_vx > 0.0f && prev_x + BALL_S <= cpu_edge && ball_x + BALL_S > cpu_edge)
    {
        if (ball_y + BALL_S >= cpu_y && ball_y <= cpu_y + PADDLE_H)
        {
            ball_x = cpu_edge - BALL_S;
            bounce(cpu_y, -1);
        }
    }

    /* pilka za graczem - utrata zycia */
    if (ball_x + BALL_S < 0.0f)
    {
        lives--;
        uart_printf("[GRA] Pilka stracona! Pozostale zycia: %u\r\n", (unsigned)lives);
        if (lives == 0)
        {
            over = true;
            uart_printf("[GRA] KONIEC GRY. Wynik: %lu (poziom %u)\r\n", (unsigned long)score, (unsigned)level);
            return false;
        }
        serve(1);
    }
    /* pilka za komputerem - punkty i wyzszy poziom */
    else if (ball_x > (float)SCREEN_W)
    {
        uint32_t bonus = 3u + level;
        score += bonus;
        if (level < MAX_LEVEL)
            level++;
        uart_printf("[GRA] Punkt! +%lu, wynik: %lu, poziom: %u\r\n",
                    (unsigned long)bonus, (unsigned long)score, (unsigned)level);
        serve(-1);
    }

    return true;
}

void pong_draw(void)
{
    char buf[24];

    ssd1306_Fill(Black);

    /* HUD */
    snprintf(buf, sizeof(buf), "PKT:%lu", (unsigned long)score);
    ssd1306_SetCursor(0, 0);
    ssd1306_WriteString(buf, Font_6x8, White);

    snprintf(buf, sizeof(buf), "LV%u", (unsigned)level);
    ssd1306_SetCursor(58, 0);
    ssd1306_WriteString(buf, Font_6x8, White);

    /* zycia jako male kwadraty w prawym gornym rogu */
    for (uint8_t i = 0; i < lives; i++)
        fill_rect(SCREEN_W - 6 - i * 7, 1, 5, 5);

    ssd1306_Line(0, HUD_LINE_Y, SCREEN_W - 1, HUD_LINE_Y, White);

    /* przerywana linia srodkowa */
    for (int y = FIELD_TOP; y <= FIELD_BOTTOM; y += 4)
        fill_rect(SCREEN_W / 2 - 1, y, 1, 2);

    /* paletki */
    fill_rect(PLAYER_X, (int)player_y, PADDLE_W, PADDLE_H);
    fill_rect(CPU_X, (int)cpu_y, PADDLE_W, PADDLE_H);

    /* pilka (miga podczas serwisu) */
    if (serve_timer == 0 || ((frame / 5u) % 2u) == 0u)
        fill_rect((int)ball_x, (int)ball_y, BALL_S, BALL_S);

    if (paused)
    {
        ssd1306_FillRectangle(34, 26, 93, 42, Black);
        ssd1306_DrawRectangle(34, 26, 93, 42, White);
        ssd1306_SetCursor(47, 30);
        ssd1306_WriteString("PAUZA", Font_7x10, White);
    }

    ssd1306_UpdateScreen();
}

uint32_t pong_get_score(void)
{
    return score;
}

uint8_t pong_get_level(void)
{
    return level;
}
