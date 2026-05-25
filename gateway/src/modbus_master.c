#include "modbus_master.h"
#include "modbus_crc.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <string.h>
#include <sys/select.h>

static int uart_open(const char *device, int baud) {
    int fd = open(device, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) return -1;

    struct termios tty;
    memset(&tty, 0, sizeof(tty));
    if (tcgetattr(fd, &tty) != 0) return -1;

    cfsetospeed(&tty, baud);
    cfsetispeed(&tty, baud);

    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;
    tty.c_cflag &= ~PARENB;
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CRTSCTS;

    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY | INLCR | ICRNL | IGNCR);
    tty.c_oflag &= ~OPOST;

    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 2;

    tcsetattr(fd, TCSANOW, &tty);
    return fd;
}

static void gpio_set(int gpio, int value) {
    char path[64];
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", gpio);

    int fd = open(path, O_WRONLY);
    if (fd < 0) {
        snprintf(path, sizeof(path), "/sys/class/gpio/export");
        fd = open(path, O_WRONLY);
        if (fd < 0) return;
        char buf[16];
        int n = snprintf(buf, sizeof(buf), "%d", gpio);
        write(fd, buf, n);
        close(fd);

        snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/direction", gpio);
        fd = open(path, O_WRONLY);
        if (fd < 0) return;
        write(fd, "out", 3);
        close(fd);

        snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", gpio);
        fd = open(path, O_WRONLY);
        if (fd < 0) return;
    }
    dprintf(fd, "%d", value);
    close(fd);
}

int ModbusMaster_Init(ModbusMaster_t *mb, const char *device, int gpio_pin, int slave, int baud) {
    int speed;
    switch (baud) {
        case 9600:   speed = B9600;   break;
        case 19200:  speed = B19200;  break;
        case 38400:  speed = B38400;  break;
        case 57600:  speed = B57600;  break;
        case 115200: speed = B115200; break;
        default:     speed = B9600;
    }

    mb->uart_fd = uart_open(device, speed);
    if (mb->uart_fd < 0) return -1;

    mb->de_re_gpio = gpio_pin;
    mb->slave_addr = slave;
    mb->baudrate = baud;
    mb->timeout_ms = 200;
    mb->retry_count = 3;

    gpio_set(gpio_pin, 0);
    return 0;
}

int ModbusMaster_ReadHoldingRegisters(ModbusMaster_t *mb,
                                      uint16_t start_addr,
                                      uint16_t count,
                                      uint16_t *out_regs) {
    uint8_t req[8];
    req[0] = (uint8_t)mb->slave_addr;
    req[1] = 0x03;
    req[2] = (uint8_t)(start_addr >> 8);
    req[3] = (uint8_t)(start_addr & 0xFF);
    req[4] = (uint8_t)(count >> 8);
    req[5] = (uint8_t)(count & 0xFF);
    uint16_t crc = ModbusCRC_Calc(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    for (int attempt = 0; attempt < mb->retry_count; attempt++) {
        gpio_set(mb->de_re_gpio, 1);
        usleep(1000);

        write(mb->uart_fd, req, 8);
        tcdrain(mb->uart_fd);

        gpio_set(mb->de_re_gpio, 0);

        int resp_len = 5 + count * 2;
        uint8_t resp[256];
        int total = 0;
        struct timeval tv;
        fd_set fds;

        while (total < resp_len) {
            FD_ZERO(&fds);
            FD_SET(mb->uart_fd, &fds);
            tv.tv_sec = mb->timeout_ms / 1000;
            tv.tv_usec = (mb->timeout_ms % 1000) * 1000;

            int rv = select(mb->uart_fd + 1, &fds, NULL, NULL, &tv);
            if (rv <= 0) break;

            int n = read(mb->uart_fd, resp + total, resp_len - total);
            if (n <= 0) break;
            total += n;
        }

        if (total >= 3 && resp[0] == mb->slave_addr && resp[1] == 0x03) {
            if (ModbusCRC_Check(resp, total) == 0) {
                for (int i = 0; i < count; i++)
                    out_regs[i] = (uint16_t)resp[3 + i*2] << 8 | resp[4 + i*2];
                return count;
            }
        }
        usleep(50000);
    }
    return -1;
}

int ModbusMaster_WriteSingleRegister(ModbusMaster_t *mb,
                                     uint16_t addr,
                                     uint16_t value) {
    uint8_t req[8];
    req[0] = (uint8_t)mb->slave_addr;
    req[1] = 0x06;
    req[2] = (uint8_t)(addr >> 8);
    req[3] = (uint8_t)(addr & 0xFF);
    req[4] = (uint8_t)(value >> 8);
    req[5] = (uint8_t)(value & 0xFF);
    uint16_t crc = ModbusCRC_Calc(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    for (int attempt = 0; attempt < mb->retry_count; attempt++) {
        gpio_set(mb->de_re_gpio, 1);
        usleep(1000);
        write(mb->uart_fd, req, 8);
        tcdrain(mb->uart_fd);
        gpio_set(mb->de_re_gpio, 0);

        uint8_t resp[8];
        int total = 0;
        struct timeval tv;
        fd_set fds;

        while (total < 8) {
            FD_ZERO(&fds);
            FD_SET(mb->uart_fd, &fds);
            tv.tv_sec = mb->timeout_ms / 1000;
            tv.tv_usec = (mb->timeout_ms % 1000) * 1000;
            int rv = select(mb->uart_fd + 1, &fds, NULL, NULL, &tv);
            if (rv <= 0) break;
            int n = read(mb->uart_fd, resp + total, 8 - total);
            if (n <= 0) break;
            total += n;
        }
        if (total == 8 && resp[0] == mb->slave_addr && resp[1] == 0x06) {
            if (ModbusCRC_Check(resp, 8) == 0) return 0;
        }
        usleep(50000);
    }
    return -1;
}

void ModbusMaster_Deinit(ModbusMaster_t *mb) {
    if (mb->uart_fd >= 0) close(mb->uart_fd);
    gpio_set(mb->de_re_gpio, 0);
}
