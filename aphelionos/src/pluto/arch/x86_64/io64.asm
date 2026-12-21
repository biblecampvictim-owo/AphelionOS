bits 64

global x86_outb
global x86_inb
global outb
global inb
global inw
global outw
global inl
global outl

x86_outb:
outb:
    ;rdi = port (uint16_t), sil = value (uint8_t)
    mov dx, di
    mov al, sil
    out dx, al
    ret

x86_inb:
inb:
    ;rdi = port (uint16_t)
    mov dx, di
    xor eax, eax
    in al, dx
    ret

inw:
    ;rdi = port (uint16_t)
    mov dx, di
    xor eax, eax
    in ax, dx
    ret

outw:
    ;rdi = port (uint16_t), si = value (uint16_t)
    mov dx, di
    mov ax, si
    out dx, ax
    ret

inl:
    ;rdi = port (uint16_t)
    mov dx, di
    xor eax, eax
    in eax, dx
    ret

outl:
    ;rdi = port (uint16_t), esi = value (uint32_t) (while theyre out partying btw!!!)
    mov dx, di
    mov eax, esi
    out dx, eax
    ret