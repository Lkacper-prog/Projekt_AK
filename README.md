# Ping Pong – STM32 NUCLEO-L476RG + OLED SSD1306

Gra Ping Pong (gracz kontra komputer) na wyświetlaczu OLED 128x64 (SSD1306, SPI)
na płytce laboratoryjnej z modułem **NUCLEO-L476RG**. Projekt dla **STM32CubeIDE**,
oparty na projekcie przykładowym z zajęć (`final_test`).

## Spełnione wymagania

| Ocena | Wymaganie | Realizacja |
|------|-----------|------------|
| 3.0 | Gra działa w sposób elementarny, wykorzystuje peryferia (UART, wyświetlacz) | Gra Pong na OLED SSD1306 (SPI1), sterowanie i log zdarzeń przez **UART2** (115200 8N1, przerwania + bufor kołowy), przycisk **B1** (GPIO) |
| 4.0 | Menu główne: 1. Gra, 2. Autorzy, 3. Opis gry, 4. Najwyższe wyniki | Maszyna stanów w `app.c`, menu na OLED i równolegle w terminalu UART |
| 5.0 | Zapis najwyższych wyników do pamięci nieulotnej | Top 5 (imię 3 znaki + wynik) zapisywane w **wewnętrznej pamięci Flash** (ostatnia strona 2 KB, `0x080FF800`) z sumą kontrolną CRC32 i weryfikacją zapisu |

## Sprzęt

| Element | Interfejs | Piny |
|---------|-----------|------|
| OLED SSD1306 128x64 (DISP1) | SPI1 | SCK PA5, MOSI PA7, CS PB6, DC PC7, RES PA9 |
| UART (ST-Link VCP) | USART2 | TX PA2, RX PA3 |
| Przycisk użytkownika B1 | GPIO | PC13 (aktywny niskim) |
| Pamięć nieulotna | Flash | Bank 2, strona 255 |

## Sterowanie

Terminal szeregowy (PuTTY / TeraTerm / monitor w CubeIDE): port COM ST-Linka, **115200 8N1**.

| Gdzie | UART (klawiatura) | Przycisk B1 |
|-------|-------------------|-------------|
| Menu | `W`/`S` lub strzałki – wybór, `ENTER`/`SPACJA`/`D` – OK, `1`–`4` – skrót | krótko – następna pozycja, długo (>0.6 s) – OK |
| Gra | `W`/`S` lub strzałki – paletka, `P` – pauza, `Q`/`ESC` – koniec | trzymaj – paletka w górę, puść – w dół |
| Ekrany info | `Q`/`ESC`/`ENTER` – powrót, `W`/`S` – strony opisu | dowolne naciśnięcie – dalej/powrót |
| Najwyższe wyniki | `X`, potem `Y` – wyczyszczenie tabeli | powrót |
| Wpisywanie imienia | litery/cyfry wprost, strzałki – zmiana/pozycja, `ENTER` – zapis, `ESC` – pomiń | krótko – następna litera, długo – następna pozycja / zapis |

## Zasady gry

* Lewa paletka – gracz, prawa – komputer.
* **+1** punkt za każde odbicie piłki.
* **+3 + poziom** punktów, gdy komputer nie odbije piłki → rośnie poziom (szybsza piłka, lepszy przeciwnik).
* Gracz ma **3 życia**. Po utracie wszystkich – koniec gry; jeśli wynik mieści się w top 5, wpisuje się imię i wynik trafia do Flash.

## Struktura kodu

```
Core/
├── Inc/ app.h  pong.h  highscore.h  input.h  uart_comm.h  ssd1306*.h  ...
└── Src/
    ├── main.c        – inicjalizacja HAL/peryferiów (CubeMX), wywołanie app_init()/app_loop()
    ├── app.c         – maszyna stanów: menu, gra, autorzy, opis, wyniki, koniec gry, imię
    ├── pong.c        – logika gry (fizyka piłki, AI komputera, punktacja) i rysowanie
    ├── highscore.c   – tabela wyników w pamięci Flash (erase/program/CRC32)
    ├── input.c       – zdarzenia klawiatury z UART (w tym strzałki ANSI) + przycisk B1 (debounce, krótkie/długie)
    ├── uart_comm.c   – UART2: odbiór w przerwaniu (bufor kołowy), printf
    ├── stm32l4xx_it.c– dodany USART2_IRQHandler
    └── ssd1306*.c    – biblioteka wyświetlacza (afiskon/stm32-ssd1306)
STM32L476RGTX_FLASH.ld – FLASH skrócony do 1022K (ostatnia strona zarezerwowana na wyniki)
```

## Kompilacja i uruchomienie

1. STM32CubeIDE → *File → Import → Existing Projects into Workspace* → wskaż ten folder.
2. *Project → Build* (konfiguracja Debug).
3. Podłącz NUCLEO przez USB, *Run → Debug* (`final_test Debug.launch`).
4. Otwórz terminal na porcie COM ST-Linka (115200 8N1).

> Uwaga: nie regeneruj kodu z `final_test.ioc` bez sprawdzenia `main.c` – część konfiguracji
> GPIO dla wyświetlacza jest wpisana ręcznie (tak jak w projekcie przykładowym).
> Przerwanie USART2 jest włączane w `uart_comm_init()`, a `USART2_IRQHandler` dopisany w sekcji
> `USER CODE` pliku `stm32l4xx_it.c` – jeśli włączysz NVIC USART2 w CubeMX, usuń ręczny handler,
> żeby nie było podwójnej definicji.
>
> Tabela wyników przetrwa ponowne wgranie programu z CubeIDE (kasowane są tylko strony z kodem).
> Pełne wyczyszczenie chipu (*Full chip erase* w STM32CubeProgrammer) skasuje też wyniki.

## Autorzy

Uzupełnij w `Core/Src/app.c` (stałe `AUTHOR_1`, `AUTHOR_2`).
