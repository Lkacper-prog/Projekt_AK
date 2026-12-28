/*
 * uart_comm.c
 *
 * Komunikacja UART2 (ST-Link Virtual COM Port, 115200 8N1).
 */
#include "main.h"
#include "uart_comm.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart2;

#define RX_BUF_SIZE 64u

static volatile uint8_t  rx_buf[RX_BUF_SIZE];
static volatile uint16_t rx_head = 0;
static volatile uint16_t rx_tail = 0;
static uint8_t rx_byte;

void uart_comm_init(void)
{
    rx_head = 0;
    rx_tail = 0;
    HAL_NVIC_SetPriority(USART2_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
}

bool uart_comm_getc(char *c)
{
    if (rx_head == rx_tail)
        return false;
    *c = (char)rx_buf[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1u) % RX_BUF_SIZE);
    return true;
}

void uart_print(const char *s)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)s, (uint16_t)strlen(s), 200);
}

void uart_printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0)
        return;
    if (n >= (int)sizeof(buf))
        n = (int)sizeof(buf) - 1;
    HAL_UART_Transmit(&huart2, (uint8_t *)buf, (uint16_t)n, 200);
}

/* ---------------- Callbacki HAL ---------------- */

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        uint16_t next = (uint16_t)((rx_head + 1u) % RX_BUF_SIZE);
        if (next != rx_tail)            /* jesli bufor pelny - gubimy znak */
        {
            rx_buf[rx_head] = rx_byte;
            rx_head = next;
        }
        HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        /* np. overrun - wznawiamy odbior */
        HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
    }
}
