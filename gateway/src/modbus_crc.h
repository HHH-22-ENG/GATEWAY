#ifndef MODBUS_CRC_H
#define MODBUS_CRC_H

#include <stdint.h>
#include <stddef.h>

uint16_t ModbusCRC_Calc(const uint8_t *data, size_t len);
int      ModbusCRC_Check(const uint8_t *frame, size_t len);

#endif
