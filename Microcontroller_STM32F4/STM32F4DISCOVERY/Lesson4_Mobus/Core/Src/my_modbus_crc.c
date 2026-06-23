/*
 * my_modbus_crc.c
 *
 *  Created on: Jun 5, 2026
 *      Author: mikhail
 */

#include <stdint.h>
#include "my_modbus_crc.h"

// CRC16 Modbus: полином 0xA001, начальное значение 0xFFFF
uint16_t Modbus_CRC16(const uint8_t *buf, uint16_t len)
{
    uint16_t crc = 0xFFFF;

    for (uint16_t i = 0; i < len; i++)
    {
        crc ^= (uint16_t)buf[i];

        for (uint8_t j = 0; j < 8; j++)
        {
            if (crc & 0x0001)
            {
                crc >>= 1;
                crc ^= 0xA001;
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    return crc;
}
