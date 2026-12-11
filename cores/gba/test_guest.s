/* Original cartridge for testing controller, video and battery integration. */
.arm
.section .text
.global _start
_start:
    b start
    .space 156                     @ No logo is needed for mGBA's simulated BIOS.
    .ascii "DIGAMMA GBA "
    .ascii "Z2TE01"
    .byte 0x96
    .space 10
    .byte 0xd1                    @ Complement checksum for the cartridge header.
    .space 2
start:
    ldr r0, =0x04000000
    mov r1, #0                    @ Mode 0 with only the backdrop visible.
    strh r1, [r0]
    ldr r0, =0x04000130           @ Active-low keypad input.
    ldr r1, =0x0e000000           @ Battery-backed SRAM.
    ldr r2, =0x05000000           @ Background palette entry 0.
loop:
    ldrh r3, [r0]
    ldrb r4, [r1]
    mov r5, #0x001f              @ Red when idle with empty SRAM.
    cmp r4, #0x3a
    moveq r5, #0x7c00            @ Blue when data survives reload.
    tst r3, #0x01
    bne shoulders
    mov r4, #0x3a                @ A writes a value to SRAM.
    strb r4, [r1]
shoulders:
    tst r3, #0x100
    moveq r5, #0x03e0            @ R produces green.
    tst r3, #0x200
    ldreq r5, =0x7fff            @ L produces white.
    strh r5, [r2]
    b loop
    .ltorg
    .org 1024
