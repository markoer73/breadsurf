;
; BreadSurf 64 - Standalone C64/C128/GEOS Tabbed Network Browser
;
; Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
;
; Licensed under the Apache License, Version 2.0 (the "License");
; you may not use this file except in compliance with the License.
; You may obtain a copy of the License at
;
; http://www.apache.org/licenses/LICENSE-2.0
;
; Unless required by applicable law or agreed to in writing, software
; distributed under the License is distributed on an "AS IS" BASIS,
; WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
; See the License for the specific language governing permissions and
; limitations under the License.
;
; Hand-written 6510 assembly VIC-II Bank 3 Hi-Res (320x200, 80-col) blitter:
;   - Bitmap RAM: $E000-$FF3F (8,000 B under KERNAL ROM; STA writes through)
;   - Screen RAM: $C800-$CBE7 (1,000 B per-cell (fg<<4)|bg color attributes)
;

	.zeropage __rc2
	.zeropage __rc3
	.zeropage __rc4
	.zeropage __rc5
	.zeropage __rc6
	.zeropage __rc7
	.zeropage __rc8

; 8-byte combined cell buffer (even col high nibble | odd col low nibble).
	.section .bss.bs_hires_cell_buf,"aw",@nobits
	.globl bs_hires_cell_buf
bs_hires_cell_buf:
	.space 8

; 8-byte single-glyph buffer (low nibble bits 3..0) for RMW half-cell edits.
	.section .bss.bs_hires_glyph_rows,"aw",@nobits
	.globl bs_hires_glyph_rows
bs_hires_glyph_rows:
	.space 8

; Lookup tables for 25 text rows ($E000 + row*320 and $C800 + row*40).
	.section .rodata.bs_hires_row_tables,"a",@progbits
kRowBmpLo:
	.byte 0x00,0x40,0x80,0xC0,0x00,0x40,0x80,0xC0,0x00,0x40,0x80,0xC0,0x00
	.byte 0x40,0x80,0xC0,0x00,0x40,0x80,0xC0,0x00,0x40,0x80,0xC0,0x00
kRowBmpHi:
	.byte 0xE0,0xE1,0xE2,0xE3,0xE5,0xE6,0xE7,0xE8,0xEA,0xEB,0xEC,0xED,0xEF
	.byte 0xF0,0xF1,0xF2,0xF4,0xF5,0xF6,0xF7,0xF9,0xFA,0xFB,0xFC,0xFE
kRowScrLo:
	.byte 0x00,0x28,0x50,0x78,0xA0,0xC8,0xF0,0x18,0x40,0x68,0x90,0xB8,0xE0
	.byte 0x08,0x30,0x58,0x80,0xA8,0xD0,0xF8,0x20,0x48,0x70,0x98,0xC0
kRowScrHi:
	.byte 0xC8,0xC8,0xC8,0xC8,0xC8,0xC8,0xC8,0xC9,0xC9,0xC9,0xC9,0xC9,0xC9
	.byte 0xCA,0xCA,0xCA,0xCA,0xCA,0xCA,0xCA,0xCB,0xCB,0xCB,0xCB,0xCB

; ---------------------------------------------------------------------------
; void bs_asm_hires_clear(uint8_t attr)
; Clears bitmap $E000-$FF3F (8,000 B) and fills Screen RAM $C800-$CBE7 with attr.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_hires_clear,"ax",@progbits
	.globl bs_asm_hires_clear
	.type bs_asm_hires_clear,@function
bs_asm_hires_clear:
	sta __rc2          ; save attr

	; Clear 31 full pages $E000..$FEFF (pure STA writes through KERNAL ROM).
	lda #$00
	sta __rc4
	lda #$E0
	sta __rc5
	ldx #31
	ldy #0
.Lclr_bmp_pg:
	sta (__rc4),y
	iny
	bne .Lclr_bmp_pg
	inc __rc5
	dex
	bne .Lclr_bmp_pg

	; Clear trailing 64 bytes $FF00..$FF3F.
	ldy #63
.Lclr_bmp_tail:
	sta (__rc4),y
	dey
	bpl .Lclr_bmp_tail

	; Fill Screen RAM $C800..$CBE7 (1,000 B) with attr.
	lda __rc2
	ldy #0
.Lclr_scr_pg:
	sta $C800,y
	sta $C900,y
	sta $CA00,y
	iny
	bne .Lclr_scr_pg
	ldy #231           ; $CB00..$CBE7 = 232 bytes
.Lclr_scr_tail:
	sta $CB00,y
	dey
	bpl .Lclr_scr_tail
	rts

; ---------------------------------------------------------------------------
; void bs_asm_hires_fill_row(uint8_t row, uint8_t attr, uint8_t fill_byte)
; A = row (0..24), X = attr, __rc2 = fill_byte.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_hires_fill_row,"ax",@progbits
	.globl bs_asm_hires_fill_row
	.type bs_asm_hires_fill_row,@function
bs_asm_hires_fill_row:
	cmp #25
	bcs .Lfill_done
	stx __rc3          ; save attr
	tax                ; X = row

	lda kRowBmpLo,x
	sta __rc4
	lda kRowBmpHi,x
	sta __rc5

	lda kRowScrLo,x
	sta __rc6
	lda kRowScrHi,x
	sta __rc7

	; Fill 320 bytes of bitmap RAM with fill_byte (__rc2).
	lda __rc2
	ldy #0
.Lfill_bmp_256:
	sta (__rc4),y
	iny
	bne .Lfill_bmp_256
	inc __rc5
	ldy #63
.Lfill_bmp_64:
	sta (__rc4),y
	dey
	bpl .Lfill_bmp_64

	; Fill 40 bytes of Screen RAM with attr (__rc3).
	lda __rc3
	ldy #39
.Lfill_scr_40:
	sta (__rc6),y
	dey
	bpl .Lfill_scr_40
.Lfill_done:
	rts

; ---------------------------------------------------------------------------
; void bs_asm_hires_blit_pair(uint8_t cell40, uint8_t row, uint8_t attr)
; Writes 8 bytes from bs_hires_cell_buf into (cell40, row) using pure STA
; (zero KERNAL ROM read conflict, zero SEI needed) and stores attr in $C800.
; A = cell40 (0..39), X = row (0..24), __rc2 = attr.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_hires_blit_pair,"ax",@progbits
	.globl bs_asm_hires_blit_pair
	.type bs_asm_hires_blit_pair,@function
bs_asm_hires_blit_pair:
	cmp #40
	bcs .Lbp_done
	cpx #25
	bcs .Lbp_done
	sta __rc3          ; cell40

	; Screen RAM write: row_scr[row] + cell40
	lda kRowScrLo,x
	sta __rc4
	lda kRowScrHi,x
	sta __rc5
	ldy __rc3
	lda __rc2
	sta (__rc4),y

	; Compute 16-bit offset = cell40 << 3 in (__rc6, __rc7).
	lda __rc3
	sta __rc6
	lda #0
	sta __rc7
	asl __rc6
	rol __rc7
	asl __rc6
	rol __rc7
	asl __rc6
	rol __rc7

	; Bitmap address = row_bmp[row] + (cell40 << 3).
	clc
	lda kRowBmpLo,x
	adc __rc6
	sta __rc4
	lda kRowBmpHi,x
	adc __rc7
	sta __rc5

	ldy #7
.Lbp_loop:
	lda bs_hires_cell_buf,y
	sta (__rc4),y
	dey
	bpl .Lbp_loop
.Lbp_done:
	rts

; ---------------------------------------------------------------------------
; void bs_asm_hires_blit80(uint8_t col80, uint8_t row, uint8_t attr)
; Single half-cell RMW blit from bs_hires_glyph_rows[0..7] (low nibble).
; Safely toggles $01=$34 under SEI so LDA reads underlying bitmap RAM
; rather than KERNAL ROM ($E000-$FFFF).
; A = col80 (0..79), X = row (0..24), __rc2 = attr.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_hires_blit80,"ax",@progbits
	.globl bs_asm_hires_blit80
	.type bs_asm_hires_blit80,@function
bs_asm_hires_blit80:
	cmp #80
	bcc .Lb8_col_ok
	rts
.Lb8_col_ok:
	cpx #25
	bcc .Lb8_row_ok
	rts
.Lb8_row_ok:
	sta __rc8          ; save col80
	lsr                ; A = cell40 = col80 >> 1
	sta __rc3          ; cell40

	; Update Screen RAM attribute byte.
	lda kRowScrLo,x
	sta __rc4
	lda kRowScrHi,x
	sta __rc5
	ldy __rc3
	lda __rc2
	sta (__rc4),y

	; Compute bitmap address = row_bmp[row] + (cell40 << 3).
	lda __rc3
	sta __rc6
	lda #0
	sta __rc7
	asl __rc6
	rol __rc7
	asl __rc6
	rol __rc7
	asl __rc6
	rol __rc7

	clc
	lda kRowBmpLo,x
	adc __rc6
	sta __rc4
	lda kRowBmpHi,x
	adc __rc7
	sta __rc5

	lda __rc8
	and #1
	bne .Lb8_odd

	; Even col80: write high nibble (preserve low nibble).
	sei
	lda #$34
	sta $01
	ldy #7
.Lb8_even_loop:
	lda bs_hires_glyph_rows,y
	asl
	asl
	asl
	asl
	sta __rc6
	lda (__rc4),y
	and #$0F
	ora __rc6
	sta (__rc4),y
	dey
	bpl .Lb8_even_loop
	lda #$36
	sta $01
	cli
	rts

.Lb8_odd:
	; Odd col80: write low nibble (preserve high nibble).
	sei
	lda #$34
	sta $01
	ldy #7
.Lb8_odd_loop:
	lda bs_hires_glyph_rows,y
	and #$0F
	sta __rc6
	lda (__rc4),y
	and #$F0
	ora __rc6
	sta (__rc4),y
	dey
	bpl .Lb8_odd_loop
	lda #$36
	sta $01
	cli
.Lb8_done:
	rts
