/*
 * highscore.c
 *
 * Zapis / odczyt tabeli wynikow w wewnetrznej pamieci Flash.
 *
 * Format strony:
 *   magic (4B) | wersja (4B) | 5 x {imie 4B, wynik 4B} | crc32 (4B) | wypelnienie (4B)
 * Razem 56 B = 7 podwojnych slow (STM32L4 programuje Flash po 64 bity).
 */
#include "main.h"
#include "highscore.h"
#include "uart_comm.h"

#include <string.h>
#include <stddef.h>

#define HS_MAGIC    0x504F4E47u  /* "PONG" */
#define HS_VERSION  1u

typedef struct
{
    uint32_t   magic;
    uint32_t   version;
    hs_entry_t e[HS_COUNT];
    uint32_t   crc;
    uint32_t   pad;
} hs_store_t;

_Static_assert((sizeof(hs_store_t) % 8u) == 0u, "hs_store_t musi miec rozmiar wielokrotnosci 8 B");

static hs_store_t store;
static bool loaded = false;

static uint32_t crc32_calc(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++)
    {
        crc ^= data[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static uint32_t store_crc(const hs_store_t *s)
{
    return crc32_calc((const uint8_t *)s, offsetof(hs_store_t, crc));
}

static void set_defaults(void)
{
    memset(&store, 0, sizeof(store));
    store.magic = HS_MAGIC;
    store.version = HS_VERSION;
    for (uint8_t i = 0; i < HS_COUNT; i++)
    {
        memcpy(store.e[i].name, "---", 4);
        store.e[i].score = 0;
    }
}

/* Odczyt z pamieci Flash bajt po bajcie (volatile - bez ostrzezen GCC o stalym adresie) */
static void flash_read(void *dst, uint32_t addr, size_t len)
{
    const volatile uint8_t *src = (const volatile uint8_t *)addr;
    uint8_t *d = (uint8_t *)dst;
    for (size_t i = 0; i < len; i++)
        d[i] = src[i];
}

static bool flash_save(void)
{
    HAL_StatusTypeDef st;
    uint32_t page_error = 0;
    FLASH_EraseInitTypeDef erase = {0};

    store.magic = HS_MAGIC;
    store.version = HS_VERSION;
    store.pad = 0xFFFFFFFFu;
    store.crc = store_crc(&store);

    uint32_t offset = HS_FLASH_ADDR - FLASH_BASE;

    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.Banks     = (offset < FLASH_BANK_SIZE) ? FLASH_BANK_1 : FLASH_BANK_2;
    erase.Page      = (offset % FLASH_BANK_SIZE) / FLASH_PAGE_SIZE;
    erase.NbPages   = 1;

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

    st = HAL_FLASHEx_Erase(&erase, &page_error);

    if (st == HAL_OK)
    {
        const uint8_t *src = (const uint8_t *)&store;
        for (uint32_t i = 0; i < sizeof(store); i += 8u)
        {
            uint64_t dw;
            memcpy(&dw, src + i, sizeof(dw));
            st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, HS_FLASH_ADDR + i, dw);
            if (st != HAL_OK)
                break;
        }
    }

    HAL_FLASH_Lock();

    /* weryfikacja */
    hs_store_t check;
    flash_read(&check, HS_FLASH_ADDR, sizeof(check));
    bool ok = (st == HAL_OK) && (memcmp(&check, &store, sizeof(store)) == 0);
    uart_printf("[FLASH] Zapis tabeli wynikow: %s\r\n", ok ? "OK" : "BLAD");
    return ok;
}

void hs_init(void)
{
    hs_store_t tmp;
    flash_read(&tmp, HS_FLASH_ADDR, sizeof(tmp));

    if (tmp.magic == HS_MAGIC && tmp.version == HS_VERSION && tmp.crc == store_crc(&tmp))
    {
        store = tmp;
        for (uint8_t i = 0; i < HS_COUNT; i++)
            store.e[i].name[HS_NAME_LEN] = '\0';
        loaded = true;
        uart_print("[FLASH] Wczytano tabele wynikow z pamieci nieulotnej.\r\n");
    }
    else
    {
        set_defaults();
        loaded = false;
        uart_print("[FLASH] Brak poprawnych danych - tabela domyslna.\r\n");
    }
}

const hs_entry_t *hs_get(uint8_t idx)
{
    if (idx >= HS_COUNT)
        return NULL;
    return &store.e[idx];
}

int hs_position(uint32_t score)
{
    if (score == 0)
        return -1;
    for (uint8_t i = 0; i < HS_COUNT; i++)
    {
        if (score > store.e[i].score)
            return (int)i;
    }
    return -1;
}

bool hs_insert(const char *name, uint32_t score)
{
    int pos = hs_position(score);
    if (pos < 0)
        return false;

    for (int i = (int)HS_COUNT - 1; i > pos; i--)
        store.e[i] = store.e[i - 1];

    memset(store.e[pos].name, 0, sizeof(store.e[pos].name));
    for (uint8_t i = 0; i < HS_NAME_LEN && name[i] != '\0'; i++)
        store.e[pos].name[i] = name[i];
    store.e[pos].score = score;

    return flash_save();
}

bool hs_clear(void)
{
    set_defaults();
    return flash_save();
}

bool hs_loaded_from_flash(void)
{
    return loaded;
}

void hs_print_uart(void)
{
    uart_print("\r\n----- NAJWYZSZE WYNIKI -----\r\n");
    for (uint8_t i = 0; i < HS_COUNT; i++)
        uart_printf("  %u. %-3s  %6lu\r\n", (unsigned)(i + 1), store.e[i].name,
                    (unsigned long)store.e[i].score);
    uart_print("----------------------------\r\n");
}
