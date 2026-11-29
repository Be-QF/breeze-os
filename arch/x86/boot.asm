/* Breeze stage-1 boot image.
 *
 * The firmware (El Torito no-emulation) loads these 2048 bytes at 0x7C00 and
 * jumps to the first byte.  Stage 1 then
 *   1. captures the BIOS E820 memory map,
 *   2. reads the kernel from the CD with INT 13h/AH=42h,
 *   3. enables A20, switches to 32-bit protected mode,
 *   4. copies the kernel to 0x100000 and jumps to its entry point.
 *
 * tools/mkiso.py patches kernel LBA / sector count / byte count at 0x7E0.
 */
    .section .text
    .code16
    .global _start

_start:
    cli
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw $0x7C00, %sp
    sti

    movb %dl, boot_drive

    /* no VBE header until a mode switch actually happened */
    xorw %ax, %ax
    movw %ax, 0x2000
    movw %ax, 0x2002

    /* COM1: 9600 8N1 through the BIOS so early boot is visible on serial. */
    xorw %dx, %dx
    movw $0x00E3, %ax
    int $0x14

    movw $msg_boot, %si
    call puts16

    /* ---- E820 memory map: count at 0x0500, entries at 0x0508 ---- */
    xorw %ax, %ax
    movw %ax, %ds
    movw $0x0508, %di
    xorl %ebx, %ebx
    xorw %bp, %bp
e820_next:
    xorw %ax, %ax
    movw %ax, %es
    movl $0xE820, %eax
    movl $0x534D4150, %edx
    movl $24, %ecx
    int $0x15
    jc e820_done
    cmpl $0x534D4150, %eax
    jne e820_done
    addw $24, %di
    incw %bp
    testl %ebx, %ebx
    jz e820_done
    cmpw $32, %bp
    jb e820_next
e820_done:
    movw %bp, %ax
    movw %ax, 0x0500
    movw $0, 0x0502

    /* ---- read the kernel from the boot CD ---- */
    xorw %ax, %ax
    movw %ax, %ds
    movw kernel_sectors, %ax
    testw %ax, %ax
    jz disk_error
    movw %ax, remaining
    movw $0x1000, %ax
    movw %ax, dap_segment
    movw $0, %ax
    movw %ax, dap_offset
    movw $0, %ax
    movw %ax, retries

    movw kernel_lba, %ax
    movw %ax, lba32
    movw kernel_lba+2, %ax
    movw %ax, lba32+2

read_loop:
    movw remaining, %ax
    testw %ax, %ax
    jz read_done
    cmpw $31, %ax
    jbe 1f
    movw $31, %ax
1:
    movw %ax, dap_count
    movw lba32, %ax
    movw %ax, dap_lba
    movw lba32+2, %ax
    movw %ax, dap_lba+2

    xorw %ax, %ax
    movw %ax, %ds
    movb boot_drive, %dl
    movw $dap, %si
    movw $0x4200, %ax
    int $0x13
    jnc 2f

    /* retry a few times after resetting the drive */
    incw retries
    cmpw $3, retries
    ja disk_error
    movb boot_drive, %dl
    xorw %ax, %ax
    int $0x13
    jmp read_loop
2:
    movw dap_count, %ax
    subw %ax, remaining
    addw %ax, lba32
    adcw $0, lba32+2
    movw dap_count, %ax
    shlw $7, %ax
    addw %ax, dap_segment
    jmp read_loop

read_done:
    /* ---- try to switch to a 32/24 bpp VBE linear framebuffer ---- */
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw $mode_list, %si
vbe_try:
    movw (%si), %cx
    testw %cx, %cx
    jz vbe_done
    addw $2, %si
    pushw %si
    movw %cx, vbe_mode

    movw $0x2200, %di
    xorw %ax, %ax
    movw %ax, %es
    movw %ax, %ds
    movw $0x4F01, %ax
    int $0x10
    xorw %dx, %dx
    movw %dx, %ds
    cmpw $0x004F, %ax
    jne vbe_next

    movw 0x2200, %ax          /* ModeAttributes */
    testw $0x0001, %ax
    jz vbe_next
    testw $0x0080, %ax        /* linear framebuffer available */
    jz vbe_next
    movb 0x2219, %al          /* BitsPerPixel: accept 24 or 32 */
    cmpb $24, %al
    je vbe_bpp_ok
    cmpb $32, %al
    jne vbe_next
vbe_bpp_ok:
    movw 0x2228, %ax          /* PhysBasePtr must not be zero */
    movw 0x222A, %dx
    orw %dx, %ax
    jz vbe_next

    movw vbe_mode, %bx
    orw $0x4000, %bx          /* request linear framebuffer */
    movw $0x4F02, %ax
    int $0x10
    xorw %dx, %dx
    movw %dx, %ds
    cmpw $0x004F, %ax
    jne vbe_next

    /* mode is active: publish a small header for the kernel at 0x2000 */
    movw $0x4256, 0x2000      /* magic 0x31454256 */
    movw $0x3145, 0x2002
    movw 0x2228, %ax          /* framebuffer low 16 bits */
    movw %ax, 0x2004
    movw 0x222A, %ax          /* framebuffer high 16 bits */
    movw %ax, 0x2006
    movw 0x2210, %ax          /* BytesPerScanLine */
    movw %ax, 0x2008
    movw 0x2212, %ax          /* XResolution */
    movw %ax, 0x200A
    movw 0x2214, %ax          /* YResolution */
    movw %ax, 0x200C
    movb 0x2219, %al          /* BitsPerPixel */
    movb %al, 0x200E
    jmp vbe_done

vbe_next:
    popw %si
    jmp vbe_try

vbe_done:
    xorw %ax, %ax
    movw %ax, %ds
    movw $msg_ok, %si
    call puts16

    /* ---- enable A20 ---- */
    inb $0x92, %al
    orb $0x02, %al
    andb $0xFE, %al
    outb %al, $0x92

    cli
    .byte 0x66
    lgdt gdt_desc

    movl %cr0, %eax
    orl $0x00000001, %eax
    movl %eax, %cr0

    .byte 0x66, 0xEA
    .long pm32
    .word 0x0008

disk_error:
    movw $msg_err, %si
    call puts16
    cli
3:  hlt
    jmp 3b

/* ------------------------------------------------------------------ */
/* Real mode helpers                                                   */
/* ------------------------------------------------------------------ */

/* puts16: print the NUL terminated string at DS:SI to screen and serial */
puts16:
    lodsb
    testb %al, %al
    jz 4f
    pushw %ax
    movb $0x0E, %ah
    xorw %bx, %bx
    int $0x10
    popw %ax
    pushw %ax
    pushw %dx
    xorw %dx, %dx
    movb $0x01, %ah
    int $0x14
    popw %dx
    popw %ax
    jmp puts16
4:
    ret

/* ------------------------------------------------------------------ */
/* 32-bit protected mode                                               */
/* ------------------------------------------------------------------ */
    .code32
pm32:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss
    movl $0x90000, %esp
    cld

    movl $0x10000, %esi
    movl $0x100000, %edi
    movl kernel_bytes, %ecx
    addl $3, %ecx
    shrl $2, %ecx
    rep movsl

    movl $0x100000, %eax
    jmp *%eax

/* ------------------------------------------------------------------ */
/* Data                                                                */
/* ------------------------------------------------------------------ */
    .code16
    .align 4
dap:
    .byte 0x10
    .byte 0x00
dap_count:
    .word 0
dap_offset:
    .word 0
dap_segment:
    .word 0x1000
dap_lba:
    .long 0
    .long 0

lba32:
    .long 0
remaining:
    .word 0
retries:
    .word 0
boot_drive:
    .byte 0

mode_list:
    .word 0x0143          /* 1024x768x32 (Bochs/QEMU extension) */
    .word 0x0118          /* 1024x768x24 (VESA) */
    .word 0x0142          /*  800x600x32 */
    .word 0x0115          /*  800x600x24 */
    .word 0x0141          /*  640x480x32 */
    .word 0x0112          /*  640x480x24 */
    .word 0x0000
vbe_mode:
    .word 0

    .align 8
gdt_start:
    .quad 0x0000000000000000
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
gdt_end:
gdt_desc:
    .word gdt_end - gdt_start - 1
    .long gdt_start

msg_boot:
    .asciz "Breeze: booting from CD...\r\n"
msg_ok:
    .asciz "Breeze: kernel loaded, entering protected mode\r\n"
msg_err:
    .asciz "Breeze: fatal: cannot read kernel from CD!\r\n"

/* Patch area, filled in by tools/mkiso.py */
    .org 0x7E0
kernel_lba:
    .long 0xDEADBEEF
kernel_sectors:
    .long 0
kernel_bytes:
    .long 0
patch_magic:
    .long 0xB002B002

    .org 0x800
