#ifndef UCRT_PRINTF_H
#define UCRT_PRINTF_H
#include <stdint.h>
/* Formata com o fmt (UTF-8) e a va_list do guest; devolve UTF-8 (malloc). */
char *rt_format_guest(const char *fmt, uint64_t va, int wide_fn, uint64_t options);
#endif
