#include "arch/x86_64/vga.h"
#include "arch/x86_64/io.h"

/* VGA text mode buffer: 80 columns × 25 rows, each cell = char + attribute byte.
 * Memory layout at 0xB8000:
 *   [char][attr][char][attr]...  (left to right, top to bottom)
 * Attribute byte: bits[3:0] = foreground color, bits[6:4] = background, bit[7] = blink */

#define VGA_CRTC_ADDR  0x3D4     /* CRT Controller address register */
#define VGA_CRTC_DATA  0x3D5     /* CRT Controller data register    */
#define VGA_CURSOR_HI  0x0E      /* Cursor position high byte register */
#define VGA_CURSOR_LO  0x0F      /* Cursor position low byte register  */

static volatile uint16_t *const vga_buf = (volatile uint16_t *)0xB8000UL;

static int  vga_row;
static int  vga_col;
static uint8_t vga_attr;

static uint16_t vga_entry(char c, uint8_t attr) {
    return (uint16_t)c | ((uint16_t)attr << 8);
}

static void vga_hw_set_cursor(int pos) {
    outb(VGA_CRTC_ADDR, VGA_CURSOR_HI);
    outb(VGA_CRTC_DATA, (uint8_t)(pos >> 8));
    outb(VGA_CRTC_ADDR, VGA_CURSOR_LO);
    outb(VGA_CRTC_DATA, (uint8_t)(pos & 0xFF));
}

static void vga_update_hw_cursor(void) {
    vga_hw_set_cursor(vga_row * VGA_COLS + vga_col);
}

static void vga_scroll(void) {
    /* Move rows 1..24 up by one row */
    for (int r = 0; r < VGA_ROWS - 1; r++) {
        for (int c = 0; c < VGA_COLS; c++) {
            vga_buf[r * VGA_COLS + c] = vga_buf[(r + 1) * VGA_COLS + c];
        }
    }
    /* Clear last row */
    for (int c = 0; c < VGA_COLS; c++) {
        vga_buf[(VGA_ROWS - 1) * VGA_COLS + c] = vga_entry(' ', vga_attr);
    }
}

void vga_init(void) {
    vga_row  = 0;
    vga_col  = 0;
    vga_attr = VGA_DEFAULT_ATTR;
    vga_clear();
}

void vga_clear(void) {
    for (int i = 0; i < VGA_ROWS * VGA_COLS; i++) {
        vga_buf[i] = vga_entry(' ', vga_attr);
    }
    vga_row = 0;
    vga_col = 0;
    vga_update_hw_cursor();
}

void vga_set_color(uint8_t attr) {
    vga_attr = attr;
}

void vga_set_cursor(int row, int col) {
    vga_row = row;
    vga_col = col;
    vga_update_hw_cursor();
}

void vga_get_cursor(int *row, int *col) {
    *row = vga_row;
    *col = vga_col;
}

void vga_write_at(int row, int col, char c, uint8_t attr) {
    vga_buf[row * VGA_COLS + col] = vga_entry(c, attr);
}

void vga_putchar(char c) {
    switch (c) {
        case '\n':
            vga_col = 0;
            vga_row++;
            break;
        case '\r':
            vga_col = 0;
            break;
        case '\t':
            vga_col = ALIGN_UP(vga_col + 1, 8);
            break;
        case '\b':
            if (vga_col > 0) {
                vga_col--;
                vga_buf[vga_row * VGA_COLS + vga_col] = vga_entry(' ', vga_attr);
            }
            break;
        default:
            vga_buf[vga_row * VGA_COLS + vga_col] = vga_entry(c, vga_attr);
            vga_col++;
            break;
    }

    if (vga_col >= VGA_COLS) {
        vga_col = 0;
        vga_row++;
    }
    if (vga_row >= VGA_ROWS) {
        vga_scroll();
        vga_row = VGA_ROWS - 1;
    }
    vga_update_hw_cursor();
}

void vga_puts(const char *s) {
    while (*s) {
        vga_putchar(*s++);
    }
}
