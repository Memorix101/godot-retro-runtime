/* Test builds (make LOG=1): what the program prints goes to the first serial port, which
 * an emulator can write into a file (see the Makefile). nxdk's C library sends standard
 * output nowhere, so the output functions the runtime uses are replaced in every file of
 * it: the Makefile puts this header in front of each. */
#ifndef XBOX_LOG_H
#define XBOX_LOG_H

#include <stdio.h>

int xbox_log_printf(const char *format, ...);
int xbox_log_fprintf(FILE *stream, const char *format, ...);
int xbox_log_fputs(const char *text, FILE *stream);
int xbox_log_fputc(int c, FILE *stream);

#ifndef XBOX_LOG_IMPLEMENTATION
#define printf(...)       xbox_log_printf(__VA_ARGS__)
#define fprintf(...)      xbox_log_fprintf(__VA_ARGS__)
#define fputs(text, file) xbox_log_fputs(text, file)
#define fputc(c, file)    xbox_log_fputc(c, file)
#endif

#endif
