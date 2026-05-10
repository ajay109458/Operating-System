#ifndef _NOVOS_PRINTK_H_
#define _NOVOS_PRINTK_H_

#include "novos.h"
#include <stdarg.h>

void printk(const char *fmt, ...);
void vprintk(const char *fmt, va_list ap);
void printk_set_loglevel(int level);

/* Log levels (matching KERN_* macros in novos.h) */
#define LOGLEVEL_EMERG  0
#define LOGLEVEL_CRIT   1
#define LOGLEVEL_ERR    2
#define LOGLEVEL_WARN   3
#define LOGLEVEL_INFO   4
#define LOGLEVEL_DEBUG  5

#endif /* _NOVOS_PRINTK_H_ */
