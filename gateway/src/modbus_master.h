#ifndef MODBUS_MASTER_H
#define MODBUS_MASTER_H

#include <stdint.h>

typedef struct {
    int   uart_fd;
    int   de_re_gpio;
    int   slave_addr;
    int   baudrate;
    int   timeout_ms;
    int   retry_count;
} ModbusMaster_t;

int ModbusMaster_Init(ModbusMaster_t *mb, const char *device, int gpio_pin, int slave, int baud);
int ModbusMaster_ReadHoldingRegisters(ModbusMaster_t *mb, uint16_t start_addr, uint16_t count, uint16_t *out_regs);
int ModbusMaster_WriteSingleRegister(ModbusMaster_t *mb, uint16_t addr, uint16_t value);
void ModbusMaster_Deinit(ModbusMaster_t *mb);

#endif
