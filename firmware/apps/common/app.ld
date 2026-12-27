/* Custom app (custom-only layout, v32): stored at flash 0x60040000 in place of the stock app; the boot program copies
 * 0x3F000 bytes from there to ITCM 0 and calls the reset vector (analysis/boot/README.md "App contract"). */
MEMORY
{
    ITCM (rwx) : ORIGIN = 0x00000000, LENGTH = 0x3F000
    DTCM (rw)  : ORIGIN = 0x20000000, LENGTH = 0x40000
    OCRAM (rw) : ORIGIN = 0x20200000, LENGTH = 0x40000
    SDCODE (rx) : ORIGIN = 0x801C0000, LENGTH = 0x40000    /* build 182: the screens' code (.sdcode), the end of .sdram's 1 MB */
    SDRAM (rw) : ORIGIN = 0x80100000, LENGTH = 0x01F00000  /* 32 MB at 0x80000000 (BR0); the first 1 MB: framebuffer */
    RES (r)    : ORIGIN = 0x600C0000, LENGTH = 0x80000     /* v48: read in place (XIP). v68: after both app slots (the
                                                             one file for every model holds the app at 0x60040000 and
                                                             again at 0x60080000, mkupdate solo); stock tables there.
                                                             Build 201: 512 KB, to 0x60140000 (stock tables too: nothing
                                                             else reads them; the factory presets above stay) */
}
ENTRY(reset_handler)
SECTIONS
{
    .vectors : { KEEP(*(.vectors)) } > ITCM
    /* v74: the main app's read-only data (menu text, labels, parameter tables) goes to the resource area too, read in
     * place, to leave ITCM for code. Nothing an interrupt reads may be there: while a flash command runs (saving), the
     * flash can't be read. What interrupt code needs is marked ITCM_RO (.rodata.itcm.*: kept here); tests/res_check.py
     * checks that no code an interrupt can reach reads the resource area. */
    .text : { *(.text.itcm*) *(EXCLUDE_FILE(*libdrivers.a:ui.o *libdrivers.a:ui_home_custom.o *libdrivers.a:ui_custom_screens.o *libdrivers.a:ui_home_custom_adapter.o *libdrivers.a:lcd_text.o *libdrivers.a:tuner_ui.o
        *v7-ui/main.o *libdsp.a:tuner.o *libdrivers.a:ble.o *libdrivers.a:fxstore.o *libdrivers.a:presets.o *libdrivers.a:folders.o *libdrivers.a:slots.o *libdrivers.a:power.o) .text*) *(.rodata.itcm*) *(EXCLUDE_FILE(*v7-ui/main.o *libdrivers.a:ui.o) .rodata*) . = ALIGN(4); } > ITCM
    /* build 104: code that only the main loop runs and that needn't be fast (Settings, the USB command line: UI_COLD,
     * ui.h, section .res.code) runs in place from here too, and ui.c's read-only data is here. The boot program's MPU
     * region 2 makes the flash executable and cached. Calls to and from it go through linker veneers. The same rule:
     * nothing an interrupt can reach may run or read here (tests/res_check.py checks both). */
    .res : { KEEP(*(.res.hdr)) *(.res*) *v7-ui/main.o(.rodata*) *libdrivers.a:ui.o(.rodata*) . = ALIGN(4); __res_end = .; } > RES     /* v48: the fonts' pixels
                                                                         (lcd_text.c); v74: the app's read-only data */
    .init_array : {
        __init_array_start = .;
        KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array))
        __init_array_end = .;
    } > ITCM
    .data : { __data_start = .; *(.data*) . = ALIGN(4); __data_end = .; } > DTCM AT > ITCM
    __data_load = LOADADDR(.data);
    /* build 182: the screens' code, and since 183 all of the main loop's own, runs from the SDRAM (through the
     * instruction cache), to leave ITCM for the effect modules. It is part of the image the boot program puts in the
     * ITCM, after .data, where the modules' code goes later: startup.c copies it out before main (sdcode_load). Main loop
     * only: nothing an interrupt or the crash screen can reach may be here (ITCM_FN, and UI_ITCM in ui.h, keep a function
     * in the ITCM; tests/res_check.py checks). */
    .sdcode : { __sdcode_start = .; *libdrivers.a:ui.o(.text*) *libdrivers.a:ui_home_custom.o(.text*) *libdrivers.a:ui_custom_screens.o(.text*) *libdrivers.a:ui_home_custom_adapter.o(.text*) *libdrivers.a:lcd_text.o(.text*) *libdrivers.a:tuner_ui.o(.text*)
        /* build 183: the main loop's own code */
        *v7-ui/main.o(.text*) *libdsp.a:tuner.o(.text*) *libdrivers.a:ble.o(.text*) *libdrivers.a:fxstore.o(.text*) *libdrivers.a:presets.o(.text*) *libdrivers.a:folders.o(.text*) *libdrivers.a:slots.o(.text*) *libdrivers.a:power.o(.text*) . = ALIGN(4); __sdcode_end = .; } > SDCODE AT> ITCM
    __sdcode_load = LOADADDR(.sdcode);
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > DTCM
    /* (the controller's queue heads first: they need 2 KB alignment, which after the others left a 1 KB hole) */
    .usbram (NOLOAD) : { __usbram_start = .; *dcd_ci_hs.o(.usbram*) *(.usbram*) . = ALIGN(4); __usbram_end = .; } > OCRAM
    .ocram (NOLOAD) : { . = ALIGN(8); __ocram_start = .; *(.ocram*) . = ALIGN(4); __ocram_end = .; } > OCRAM   /* zeroed at start (build 109) */
    /* build 181: .sdram and .tuner are zeroed at start too (startup.c): a table read before it was filled held garbage
     * at power-on, and crashed (build 179). .looper isn't (25 MB: the looper reads only what it recorded) */
    .sdram (NOLOAD) : { . = ALIGN(8); __sdram_start = .; *(.sdram*) . = ALIGN(4); __sdram_end = .; } > SDRAM
    .tuner 0x80200000 (NOLOAD) : { __tuner_start = .; *(.tuner*) . = ALIGN(4); __tuner_end = .; } > SDRAM     /* v39: its own 1 MB (MPU region 11, write-back) */
    /* v75: 0x80300000 .. 0x80700000 is the effect modules' RAM (drivers/fxmods.h; MPU region 15) */
    .looper 0x80700000 (NOLOAD) : { __looper_start = .; *(.looper*) __looper_end = .; } > SDRAM     /* v45: to the end (MPU region 12, write-back) */
    __image_end = LOADADDR(.data) + SIZEOF(.data);
    /* v75: the rest of the ITCM the boot program fills is the effect modules' code pool (drivers/fxmods.c) */
    __modcode_start = ALIGN(__image_end, 64);
    __modcode_end = ORIGIN(ITCM) + LENGTH(ITCM);
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) }
    __stack_top = ORIGIN(DTCM) + LENGTH(DTCM);
    ASSERT(__bss_end + 0x6000 <= __stack_top, "DTCM: less than 24 KB left for the stack (stack margin)")
    ASSERT(ADDR(.sdram) + SIZEOF(.sdram) <= 0x801C0000, ".sdram: past its 768 KB (.sdcode comes next)")
    ASSERT(__sdcode_load + SIZEOF(.sdcode) <= ORIGIN(ITCM) + LENGTH(ITCM), "the image: more than the boot program copies")
    ASSERT(SIZEOF(.tuner) <= 0x100000, ".tuner: past its 1 MB (MPU region 11)")
    ASSERT(SIZEOF(.looper) <= 0x1900000, ".looper: past the SDRAM's end")
    ASSERT(__modcode_end - __modcode_start >= 0xC000, "ITCM: less than 48 KB left for the effect modules' code")
    ASSERT(__usbram_start == 0x20200000 && __usbram_end <= 0x20202000, "USB DMA buffers: the first 8 KB of OCRAM (uncached, main.c perf_apply)")
}
