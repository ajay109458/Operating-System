#ifndef _NOVOS_VGA_H_
#define _NOVOS_VGA_H_

#include "novos.h"

#define VGA_COLS   80
#define VGA_ROWS   25
#define VGA_BASE   0xB8000UL

/* VGA color attribute codes */
typedef enum {
    VGA_COLOR_BLACK         = 0,
    VGA_COLOR_BLUE          = 1,
    VGA_COLOR_GREEN         = 2,
    VGA_COLOR_CYAN          = 3,
    VGA_COLOR_RED           = 4,
    VGA_COLOR_MAGENTA       = 5,
    VGA_COLOR_BROWN         = 6,
    VGA_COLOR_LIGHT_GREY    = 7,
    VGA_COLOR_DARK_GREY     = 8,
    VGA_COLOR_LIGHT_BLUE    = 9,
    VGA_COLOR_LIGHT_GREEN   = 10,
    VGA_COLOR_LIGHT_CYAN    = 11,
    VGA_COLOR_LIGHT_RED     = 12,
    VGA_COLOR_LIGHT_MAGENTA = 13,
    VGA_COLOR_YELLOW        = 14,
    VGA_COLOR_WHITE         = 15,
} vga_color_t;

#define VGA_ATTR(fg, bg)  (((bg) << 4) | (fg))
#define VGA_DEFAULT_ATTR  VGA_ATTR(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK)
#define VGA_PANIC_ATTR    VGA_ATTR(VGA_COLOR_WHITE, VGA_COLOR_RED)

void vga_init(void);
void vga_clear(void);
void vga_set_color(uint8_t attr);
void vga_putchar(char c);
void vga_puts(const char *s);
void vga_set_cursor(int row, int col);
void vga_get_cursor(int *row, int *col);
void vga_write_at(int row, int col, char c, uint8_t attr);

#endif /* _NOVOS_VGA_H_ */
