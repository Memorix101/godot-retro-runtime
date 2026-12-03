/* The output functions of xbox_log.h: standard output and standard error go to the first
 * serial port (COM1 of a debug kit's Super I/O chip, which xemu has as the device
 * lpc47m157); other files are written as usual. Only built with make LOG=1. */
#define XBOX_LOG_IMPLEMENTATION
#include "xbox_log.h"

#include <stdarg.h>
#include <stdint.h>

#define COM1        0x3F8u
#define LINE_STATUS (COM1 + 5u)

/* nxdk's C library prints no floating-point numbers; stb_sprintf does, and the OpenGL ES
 * port has it built in. */
int stbsp_vsnprintf(char *buffer, int size, const char *format, va_list args);

static inline uint8_t port_in(uint16_t port)
{
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void port_out(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static void serial_write(const char *text, size_t length)
{
    size_t i;

    for (i = 0; i < length; i++) {
        int wait = 100000;
        /* Until the transmitter has room; a console without the chip reads all ones. */
        while ((port_in(LINE_STATUS) & 0x20u) == 0 && --wait > 0) {
        }
        if (text[i] == '\n') {
            port_out(COM1, '\r');
        }
        port_out(COM1, (uint8_t)text[i]);
    }
}

static int log_vprintf(FILE *stream, const char *format, va_list args)
{
    char text[1024];
    int  length;

    if (stream != stdout && stream != stderr) {
        return vfprintf(stream, format, args);
    }
    length = stbsp_vsnprintf(text, (int)sizeof(text), format, args);
    if (length > 0) {
        serial_write(text, (size_t)length < sizeof(text) ? (size_t)length : sizeof(text) - 1u);
    }
    return length;
}

int xbox_log_printf(const char *format, ...)
{
    va_list args;
    int     length;

    va_start(args, format);
    length = log_vprintf(stdout, format, args);
    va_end(args);
    return length;
}

int xbox_log_fprintf(FILE *stream, const char *format, ...)
{
    va_list args;
    int     length;

    va_start(args, format);
    length = log_vprintf(stream, format, args);
    va_end(args);
    return length;
}

int xbox_log_fputs(const char *text, FILE *stream)
{
    size_t length = 0;

    if (stream != stdout && stream != stderr) {
        return fputs(text, stream);
    }
    while (text[length] != '\0') {
        length++;
    }
    serial_write(text, length);
    return 0;
}

int xbox_log_fputc(int c, FILE *stream)
{
    const char ch = (char)c;

    if (stream != stdout && stream != stderr) {
        return fputc(c, stream);
    }
    serial_write(&ch, 1);
    return (unsigned char)c;
}
