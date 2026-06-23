/*
 * my_modbus_crc.h
 *
 *  Created on: Jun 5, 2026
 *      Author: mikhail
 */

#ifndef INC_MY_MODBUS_CRC_H_
#define INC_MY_MODBUS_CRC_H_

#include <stdint.h>

//(Modbus‑полином 0xA001)
uint16_t Modbus_CRC16(const uint8_t *buf, uint16_t len);

#endif /* INC_MY_MODBUS_CRC_H_ */
