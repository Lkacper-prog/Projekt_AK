/*
 * uart_comm.h
 *
 * Komunikacja UART2 (ST-Link Virtual COM Port, 115200 8N1).
 *  - odbior znakow w przerwaniu do bufora kolowego,
 *  - wysylanie tekstu / printf (blokujaco).
 */
#ifndef INC_UART_COMM_H_
#define INC_UART_COMM_H_

#include <stdint.h>
#include <stdbool.h>

void uart_comm_init(void);
bool uart_comm_getc(char *c);
void uart_print(const char *s);
void uart_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif /* INC_UART_COMM_H_ */
