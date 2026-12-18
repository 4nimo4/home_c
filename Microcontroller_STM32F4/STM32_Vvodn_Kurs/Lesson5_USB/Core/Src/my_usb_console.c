/*
 * my_usb_console.c
 *
 *  Created on: Jun 11, 2026
 *      Author: mikhail
 *
 *  Простой "консольный" обработчик команд, приходящих по USB CDC.
 *  Здесь разбираются текстовые строки от ПК и выполняются команды:
 *    - help
 *    - get_hex <addr_hex> <bytes_dec>
 */

#include "my_usb_console.h"
#include "usbd_cdc_if.h"
#include "intel_hex.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/*
 * Отправка произвольной текстовой строки по USB CDC.
 * ВАЖНО: функция неблокирующая — мы просто один раз вызываем CDC_Transmit_FS.
 * Если стек в этот момент BUSY, данные могут не уйти (для help/ошибок этого достаточно).
 */
static void usb_send_str(const char *s)
{
    uint16_t len = (uint16_t)strlen(s);
    if (!len) return;

    // ВАЖНО: без циклов while/ожиданий, чтобы не зависнуть в обработчике USB.
    CDC_Transmit_FS((uint8_t*)s, len);
}

/*
 * Отправка строки + CRLF (удобно для ответов вида "ERR: ..." и т.п.).
 */
static void usb_send_line(const char *s)
{
    usb_send_str(s);
    usb_send_str("\r\n");
}

/*
 * Основная функция обработки одной завершённой строки от ПК.
 * Вызывается из usbd_cdc_if.c → CDC_Receive_FS(), когда пришла команда по USB.
 *
 * buf, len — содержимое строки БЕЗ завершающего '\0' (мы завершаем сами).
 */
void USBConsole_OnLine(uint8_t *buf, uint16_t len)
{
    // Убираем хвостовые \r или \n (на случай CR, LF, CRLF)
    while (len && (buf[len-1] == '\r' || buf[len-1] == '\n'))
        buf[--len] = '\0';

    if (!len)
        return; // пустая строка — нечего обрабатывать

    // Копируем в локальный буфер char[] для удобства работы с строковыми функциями
    char line[256];
    if (len >= sizeof(line))
        len = sizeof(line) - 1;
    memcpy(line, buf, len);
    line[len] = '\0';

    // Разбор команды: ожидаем формат
    //   get_hex <addr_hex> <bytes_dec>
    char cmd[16] = {0};
    char addr_str[32] = {0};
    unsigned int bytes = 0;

    // sscanf вернёт количество успешно считанных элементов
    int scanned = sscanf(line, "%15s %31s %u", cmd, addr_str, &bytes);

    // Команда get_hex ...
    if (scanned >= 1 && strcmp(cmd, "get_hex") == 0)
    {
        // Должно быть ровно 3 параметра: команда, адрес и количество байт
        if (scanned != 3)
        {
            usb_send_str("ERR: usage: get_hex <addr_hex> <bytes_dec>\r\n");
            return;
        }

        // Разбираем адрес как HEX:
        // допускаем как "8000000", так и "0x08000000"
        uint32_t addr;
        if (addr_str[0] == '0' && (addr_str[1] == 'x' || addr_str[1] == 'X'))
            addr = (uint32_t)strtoul(addr_str + 2, NULL, 16);
        else
            addr = (uint32_t)strtoul(addr_str, NULL, 16);

        // Проверяем количество байт
        if (bytes == 0)
        {
            usb_send_str("ERR: bytes must be > 0\r\n");
            return;
        }

        // Небольшое ограничение для защиты выходного буфера Intel HEX
        // (у нас он фиксированного размера).
        if (bytes > 64)
            bytes = 64;

        // Формируем и отправляем блок Intel HEX с заданного адреса
        IntelHex_SendMemory(addr, bytes);
        return;
    }
    // Команда help
    else if (strcmp(line, "help") == 0)
    {
        const char *txt =
            "Commands:\r\n"
            "  get_hex <addr_hex> <bytes_dec>\r\n"
            "    ex: get_hex 8000000 2\r\n";

        usb_send_str(txt);
        return;
    }
    // Любая другая строка — неизвестная команда
    else
    {
        usb_send_str("Unknown cmd: ");
        usb_send_line(line);
    }
}

