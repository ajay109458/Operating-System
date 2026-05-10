# NovOS Physical Memory Map

Standard physical memory layout when NovOS boots on a 512MB QEMU virtual machine.

## Early Boot Layout (before PMM init)

```
Physical Address        Size        Contents
────────────────────────────────────────────────────────────────
0x00000000 – 0x000003FF  1 KB       Interrupt Vector Table (IVT) — Real Mode
0x00000400 – 0x000004FF  256 B      BIOS Data Area (BDA)
0x00000500 – 0x00007BFF  ~30 KB     Free (used for Stage2 stack)
0x00007C00 – 0x00007DFF  512 B      Stage 1 MBR (loaded by BIOS)
0x00007E00 – 0x00009FFF  ~8 KB      Stage 2 loader (loaded by Stage 1)
0x0000A000 – 0x0000BFFF  8 KB       E820 memory map (at 0x8000)
0x000A0000 – 0x000BFFFF  128 KB     VGA framebuffer (MMIO)
0x000C0000 – 0x000FFFFF  256 KB     BIOS ROM + Option ROMs
0x00001000 – 0x00006FFF  24 KB      Page tables (PML4/PDPT/PDs set by Stage2)
0x00100000 – kernel_end   ~1 MB     Kernel ELF (text+data+bss)
kernel_end – RAM_end       rest      Available for PMM
```

## Kernel Virtual Address Space

```
Virtual Address                     Mapping
──────────────────────────────────────────────────────────────────────────
0x0000000000000000 – 0x00007FFFFFFFFFFF  User space (128 TB)
0x0000800000000000 – 0xFFFF7FFFFFFFFFFF  Non-canonical (invalid, causes #GP)
0xFFFF800000000000 – 0xFFFFFFFF7FFFFFFF  Future use (direct physical map)
0xFFFFFFFF80000000 – 0xFFFFFFFF9FFFFFFF  Kernel code/data (512 MB)
0xFFFFFFFF90000000 – 0xFFFFFFFFC0000000  Kernel heap (768 MB limit)
0xFFFFFFFFC0000000 – 0xFFFFFFFFFFFFFFFF  Kernel page tables, percpu data
```

## PMM Reserved Regions

The PMM bitmap marks these as *used* and never allocates from them:

| Region | Reason |
|--------|--------|
| 0x000000 – 0x0FFFFF (1 MB) | BIOS + Legacy hardware |
| 0x100000 – kernel_end | Kernel itself |
| Page table region (0x1000–0x6FFF) | Boot-time page tables |
| PMM bitmap | The bitmap itself |

## Page Table Region

NovOS uses 4-level paging (PML4):

```
CR3 → PML4[512 entries × 8B = 4KB]
        └→ PDPT[512 entries × 8B = 4KB]  (one per PML4 entry)
              └→ PD[512 entries × 8B = 4KB]   (one per PDPT entry)
                    └→ PT[512 entries × 8B = 4KB]    (one per PD entry, for 4KB pages)
                          └→ Physical page (4KB)
```

Virtual address bit decomposition for 4KB pages:

```
Bit 63   48 47  39 38  30 29  21 20  12 11      0
    ├──────┤ ├────┤ ├────┤ ├────┤ ├────┤ ├────────┤
    sign ext  PML4   PDPT   PD     PT     Offset
    (16 bits) (9b)   (9b)   (9b)   (9b)   (12b)
```

## VGA Text Buffer Layout

```
0xB8000 – 0xB8F9F (4000 bytes = 80 cols × 25 rows × 2 bytes)

Each cell: [character byte][attribute byte]
Attribute: bits[3:0]=foreground color, bits[6:4]=background, bit[7]=blink
```

## UART COM1 I/O Ports

```
0x3F8 + 0  THR/RBR   Transmit/Receive buffer
0x3F8 + 1  IER       Interrupt Enable Register
0x3F8 + 2  FCR/IIR   FIFO Control / Interrupt ID
0x3F8 + 3  LCR       Line Control (baud, parity, stop bits)
0x3F8 + 4  MCR       Modem Control
0x3F8 + 5  LSR       Line Status (TX empty, RX ready)
```

## 8259 PIC I/O Ports (after remapping)

```
Port 0x20 (master CMD)  Port 0x21 (master DATA)
Port 0xA0 (slave CMD)   Port 0xA1 (slave DATA)

IRQ → Vector mapping (after remap):
  IRQ0  (PIT timer)     → Vector 0x20 (32)
  IRQ1  (keyboard)      → Vector 0x21 (33)
  IRQ2  (cascade)       → Vector 0x22 (34)
  IRQ8  (RTC)           → Vector 0x28 (40)
  IRQ12 (mouse)         → Vector 0x2C (44)
  IRQ14 (ATA primary)   → Vector 0x2E (46)
```
