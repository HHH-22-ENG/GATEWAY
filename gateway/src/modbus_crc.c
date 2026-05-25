#include "modbus_crc.h"

uint16_t ModbusCRC_Calc(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x0001)
                crc = (crc >> 1) ^ 0xA001;
            else
                crc >>= 1;
        }
    }
    return crc;
}

int ModbusCRC_Check(const uint8_t *frame, size_t len) {
    if (len < 2) return -1;
    uint16_t expected = ModbusCRC_Calc(frame, len - 2);
    uint16_t received = (uint16_t)frame[len - 2] | ((uint16_t)frame[len - 1] << 8);
    return (expected == received) ? 0 : -1;
}
