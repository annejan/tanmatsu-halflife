/*
 * SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A game overlay: one image, linked to run at the address of the app's
 * overlay area (hl_overlay_area in port/hl_overlay.c). The link
 * (link_overlay.py) gives that address as __overlay_area and its end as
 * __overlay_area_end, and the app's own symbols with --just-symbols: a call
 * from the game code into the C library goes straight to the app's code.
 * Code, data and .bss are one block, in the order the head describes.
 * After tanmatsu-scummvm's plugin.ld.
 */

EXTERN(hl_overlay_head)

SECTIONS
{
    . = __overlay_area;

    .text : {
        KEEP(*(.hl_overlay_head))
        *(.text.unlikely .text.unlikely.*)
        *(.text .text.* .gnu.linkonce.t.*)
        *(.iram1 .iram1.*)
    }

    .rodata : ALIGN(16) {
        *(.rodata .rodata.* .gnu.linkonce.r.*)
        *(.srodata .srodata.*)
        *(.flash.rodata .flash.rodata.*)
    }

    .init_array : ALIGN(4) {
        __overlay_ctors = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
        KEEP(*(.init_array .ctors))
        __overlay_ctors_end = .;
    }

    .data : ALIGN(16) {
        *(.data .data.* .gnu.linkonce.d.*)
        *(.sdata .sdata.* .sdata2 .sdata2.* .gnu.linkonce.s.*)
        *(.dram1 .dram1.*)
        . = ALIGN(16);
        __overlay_file_end = .;
    }

    .bss (NOLOAD) : ALIGN(16) {
        *(.sbss .sbss.* .gnu.linkonce.sb.*)
        *(.bss .bss.* .gnu.linkonce.b.*)
        *(.ext_ram.bss .ext_ram.bss.*)
        *(COMMON)
        . = ALIGN(16);
    }
    __overlay_end = .;

    ASSERT(__overlay_end <= __overlay_area_end, "The overlay does not fit in the overlay area: make HL_OVERLAY_AREA_KB bigger")

    /* The game code has no exceptions, and nothing unwinds into it. The
     * engine never unloads it: no destructors. */
    /DISCARD/ : {
        *(.eh_frame .eh_frame_hdr .gcc_except_table .gcc_except_table.*)
        *(.fini_array .fini_array.* .dtors .dtors.*)
        *(.comment .note .note.*)
    }
}
