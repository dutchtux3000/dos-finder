/* Real-mode INT 15h hook. BIOS drops Ctrl+0, Ctrl+1, Ctrl+3, and
 * Ctrl+4 before they reach the keyboard buffer. Ctrl+2 is the one
 * chord it keeps: scan 3, ASCII 0. This stub stores the other four
 * the same way and tells the BIOS to ignore the original scan.
 *
 * Ctrl+[ is scan 0x1A and BIOS would store it as Escape (ASCII 27).
 * Ctrl+] is scan 0x1B and BIOS would store ASCII 29. Those scans with
 * ASCII 0 are Alt+[ and Alt+], so the stub stores 0xD0 and 0xD1
 * instead. getkey reports them as 0x01D0 and 0x01D1.
 *
 * The first four bytes are the previous INT 15h vector (offset,
 * segment). The interrupt enters at kbd_hook_entry. CS is this
 * block, so "jmp far cs:[0]" chains without a relocated address.
 */
.code16
.intel_syntax noprefix
.text

.global kbd_hook_begin
kbd_hook_begin:
    .word 0
    .word 0

.global kbd_hook_entry
kbd_hook_entry:
    /* BIOS enters AH=4Fh with carry set. Preserve the incoming flags
     * for the next handler, including when chaining other services. */
    pushf
    cmp ah, 0x4F
    jne chain
    /* Right bracket is the last make code we handle. Pass Ctrl,
     * extended prefixes and break codes straight through. */
    cmp al, 0x1B
    ja chain

    push ds
    push bx
    push cx
    push dx
    push si
    push ax

    mov bx, 0x0040
    mov ds, bx
    /* 0040:0017 bit 2 is Ctrl. Bits 0, 1, and 3 are the shifts and Alt. */
    test byte ptr [0x0017], 0x04
    jz pop_chain
    test byte ptr [0x0017], 0x0B
    jnz pop_chain

    cmp al, 0x02
    je stuff
    cmp al, 0x04
    je stuff
    cmp al, 0x05
    je stuff
    cmp al, 0x0B
    je stuff
    cmp al, 0x1A
    je prep_left
    cmp al, 0x1B
    je prep_right

pop_chain:
    pop ax
    pop si
    pop dx
    pop cx
    pop bx
    pop ds
chain:
    popf
    /* jmp far cs:[0]. 16-bit FF /5 with r/m disp16, CS prefix.
     * Gas's far-jump syntax assembles this as a 32-bit form. */
    .byte 0x2E, 0xFF, 0x2E, 0x00, 0x00

prep_left:
    mov al, 0xD0
    jmp stuff
prep_right:
    mov al, 0xD1
    jmp stuff

stuff:
    cli
    mov si, [0x0080]
    mov cx, [0x0082]
    cmp si, cx
    jb bounds_ok
    mov si, 0x001E
    mov cx, 0x003E
bounds_ok:
    mov bx, [0x001C]
    mov dx, bx
    add dx, 2
    cmp dx, cx
    jb nowrap
    mov dx, si
nowrap:
    cmp dx, [0x001A]
    je eat
    mov ah, al
    xor al, al
    mov [bx], ax
    mov [0x001C], dx
eat:
    pop ax
    pop si
    pop dx
    pop cx
    pop bx
    pop ds
    add sp, 2                  /* discard saved entry flags */
    push bp
    mov bp, sp
    and word ptr [bp+6], 0xFFFE
    pop bp
    iret

.global kbd_hook_end
kbd_hook_end:
