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
; Hand-written 6510 assembly hot layers for llvm-mos (mos-c64-clang):
;   - CS8900A RxTxData burst RX/TX ($DE00/$DE08)
;   - VIC-II 40-col Screen + Color RAM blitter & VBlank sync
;   - Direct KERNAL GETIN ($FFE4)
;

	.zeropage __rc2
	.zeropage __rc3
	.zeropage __rc4
	.zeropage __rc5
	.zeropage __rc6
	.zeropage __rc7
	.zeropage __rc8
	.zeropage __rc9

; ---------------------------------------------------------------------------
; void bs_asm_kernal_bank_on(void) / bs_asm_kernal_bank_off(void)
; Installs IRQ/NMI trampolines at RAM $FFFA-$FFFF and switches $01=$35
; (BASIC+KERNAL banked out, I/O mapped) so .bss can live at $E000-$FFF9.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_kernal_bank_on,"ax",@progbits
	.globl bs_asm_kernal_bank_on
	.type bs_asm_kernal_bank_on,@function
bs_asm_kernal_bank_on:
	sei
#ifdef BREADSURF_VDC
	lda #0
	sta $02A7
	lda $D50B
	cmp #$20
	bne .Lkb_c64
	lda $D505
	and #$40
	bne .Lkb_c64
	lda #$06		; 8 KiB bottom Common RAM ($0000-$1FFF)
	sta $D506
	lda #1
	sta $02A7
	lda #$3E		; Bank 0 RAM ($0000-$CFFF, $E000-$FEFF) + I/O ($D000-$DFFF)
	sta $FF00		; Preserve native C128 $FF17/$FF05 bank IRQ/NMI vectors!
	cli
	rts
.Lkb_c64:
#endif
	lda #<bs_nmi_tramp
	sta $FFFA
	lda #>bs_nmi_tramp
	sta $FFFB
	lda #$E2
	sta $FFFC
	lda #$FC
	sta $FFFD
	lda #<bs_irq_tramp
	sta $FFFE
	lda #>bs_irq_tramp
	sta $FFFF
	lda #$35
	sta $01
	cli
	rts

bs_irq_tramp:
	pha
	txa
	pha
	tya
	pha
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lirqt_c64
	lda #$0E
	sta $FF00
.Lirqt_c64:
#endif
	lda #$36
	sta $01
	lda #>.Lirq_ret
	pha
	lda #<.Lirq_ret
	pha
	lda #$04		; I=1, B=0: KERNAL $FF48 dispatches IRQ ($0314), not BRK!
	pha
	jmp ($FFFE)

bs_nmi_tramp:
	pha
	txa
	pha
	tya
	pha
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lnmit_c64
	lda #$0E
	sta $FF00
.Lnmit_c64:
#endif
	lda #$36
	sta $01
	lda #>.Lirq_ret
	pha
	lda #<.Lirq_ret
	pha
	lda #$04
	pha
	jmp ($FFFA)

.Lirq_ret:
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lirqr_c64
	lda #$3E
	sta $FF00
.Lirqr_c64:
#endif
	lda #$35
	sta $01
	pla
	tay
	pla
	tax
	pla
	rti

	.section .text.bs_asm_kernal_bank_off,"ax",@progbits
	.globl bs_asm_kernal_bank_off
	.type bs_asm_kernal_bank_off,@function
bs_asm_kernal_bank_off:
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lkbo_c64
	lda #$0E
	sta $FF00
.Lkbo_c64:
#endif
	lda #$36
	sta $01
	cli
	rts

#ifdef BREADSURF_VDC
; ---------------------------------------------------------------------------
; void bs_asm_c128_b1_read(uint8_t *common_dst, uint16_t len, uint16_t bank1_addr)
; void bs_asm_c128_b1_write(const uint8_t *common_src, uint16_t len, uint16_t bank1_addr)
; ABI: common_buf=(__rc2,__rc3), len=(A=lo, X=hi; 1..128), bank1_addr=(__rc4,__rc5)
; Copies 25-byte Bank-1 loop into idle VIC Common RAM $0400 and runs it under SEI.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_c128_b1_read,"ax",@progbits
	.globl bs_asm_c128_b1_read
	.type bs_asm_c128_b1_read,@function
bs_asm_c128_b1_read:
	sta __rc6
	ldx #(.Lb1r_end - .Lb1r_stub - 1)
.Lb1r_cp:
	lda .Lb1r_stub,x
	sta $0400,x
	dex
	bpl .Lb1r_cp
	jmp $0400
.Lb1r_stub:
	sei
	lda $FF00
	pha
	lda #$7F
	sta $FF00
	ldy #0
.Lb1r_lp:
	lda (__rc4),y
	sta (__rc2),y
	iny
	cpy __rc6
	bne .Lb1r_lp
	pla
	sta $FF00
	cli
	rts
.Lb1r_end:

	.section .text.bs_asm_c128_b1_write,"ax",@progbits
	.globl bs_asm_c128_b1_write
	.type bs_asm_c128_b1_write,@function
bs_asm_c128_b1_write:
	; Swap (__rc2/__rc3) <-> (__rc4/__rc5) and reuse bs_asm_c128_b1_read!
	sta __rc6
	ldx __rc2
	lda __rc4
	sta __rc2
	stx __rc4
	ldx __rc3
	lda __rc5
	sta __rc3
	stx __rc5
	lda __rc6
	jmp bs_asm_c128_b1_read
#endif

; ---------------------------------------------------------------------------
; void bs_asm_ioram_read(uint8_t *dst, uint16_t len, uint16_t ioram_addr)
; void bs_asm_ioram_write(const uint8_t *src, uint16_t len, uint16_t ioram_addr)
; ABI: buf=(__rc2,__rc3), len=(A=lo, X=hi), ioram_addr=(__rc4,__rc5)
; Copies bytes to/from RAM hidden underneath $D000-$DFFF I/O ($01=$34).
; ---------------------------------------------------------------------------
	.section .text.bs_asm_ioram_read,"ax",@progbits
	.globl bs_asm_ioram_read
	.type bs_asm_ioram_read,@function
bs_asm_ioram_read:
	sta __rc6
	stx __rc7
	ora __rc7
	beq .Lior_done
	sei
	lda $01
	pha
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lior_c64a
	lda $FF00
	pha
	lda #$3F
	sta $FF00
.Lior_c64a:
#endif
	lda #$34
	sta $01
	ldy #0
.Lior_loop:
	lda (__rc4),y
	sta (__rc2),y
	inc __rc2
	bne .Lior_n1
	inc __rc3
.Lior_n1:
	inc __rc4
	bne .Lior_n2
	inc __rc5
.Lior_n2:
	lda __rc6
	bne .Lior_d
	dec __rc7
.Lior_d:
	dec __rc6
	lda __rc6
	ora __rc7
	bne .Lior_loop
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lior_c64b
	pla
	sta $FF00
.Lior_c64b:
#endif
	pla
	sta $01
	cli
.Lior_done:
	rts

	.section .text.bs_asm_ioram_write,"ax",@progbits
	.globl bs_asm_ioram_write
	.type bs_asm_ioram_write,@function
bs_asm_ioram_write:
	sta __rc6
	stx __rc7
	ora __rc7
	beq .Liow_done
	sei
	lda $01
	pha
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Liow_c64a
	lda $FF00
	pha
	lda #$3F
	sta $FF00
.Liow_c64a:
#endif
	lda #$34
	sta $01
	ldy #0
.Liow_loop:
	lda (__rc2),y
	sta (__rc4),y
	inc __rc2
	bne .Liow_n1
	inc __rc3
.Liow_n1:
	inc __rc4
	bne .Liow_n2
	inc __rc5
.Liow_n2:
	lda __rc6
	bne .Liow_d
	dec __rc7
.Liow_d:
	dec __rc6
	lda __rc6
	ora __rc7
	bne .Liow_loop
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Liow_c64b
	pla
	sta $FF00
.Liow_c64b:
#endif
	pla
	sta $01
	cli
.Liow_done:
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_asm_kernal_getin(void)
; Returns next PETSCII key in A (0 if none). Safe under both $01=$35 and $36.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_kernal_getin,"ax",@progbits
	.globl bs_asm_kernal_getin
	.type bs_asm_kernal_getin,@function
bs_asm_kernal_getin:
	lda $01
	pha
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lgi_c64a
	lda $FF00
	pha
	lda #$0E
	sta $FF00
.Lgi_c64a:
#endif
	lda #$36
	sta $01
	cli
	jsr $FFE4
	tay
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lgi_c64b
	pla
	sta $FF00
.Lgi_c64b:
#endif
	pla
	sta $01
	cli
	tya
	rts

; ---------------------------------------------------------------------------
; void bs_asm_wait_vblank(void)
; Waits for clean transition into VIC-II raster line $FF (1 tick per frame).
; ---------------------------------------------------------------------------
	.section .text.bs_asm_wait_vblank,"ax",@progbits
	.globl bs_asm_wait_vblank
	.type bs_asm_wait_vblank,@function
bs_asm_wait_vblank:
.Lwb1:
	lda $D012
	cmp #$FF
	beq .Lwb1
.Lwb2:
	lda $D012
	cmp #$FF
	bne .Lwb2
	rts

; ---------------------------------------------------------------------------
; void bs_asm_fill_row(uint8_t *scr, uint8_t *col, uint8_t scode, uint8_t color)
; ABI: scr=(__rc2,__rc3), col=(__rc4,__rc5), scode=A, color=X
; ---------------------------------------------------------------------------
	.section .text.bs_asm_fill_row,"ax",@progbits
	.globl bs_asm_fill_row
	.type bs_asm_fill_row,@function
bs_asm_fill_row:
	sta __rc6
	stx __rc7
	ldy #39
.Lfr_loop:
	lda __rc6
	sta (__rc2),y
	lda __rc7
	sta (__rc4),y
	dey
	bpl .Lfr_loop
	rts

; ---------------------------------------------------------------------------
; void bs_asm_clear_screen(void)
; Clears 1000 cells of Screen RAM ($0400) to $20 and Color RAM ($D800) to $01.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_clear_screen,"ax",@progbits
	.globl bs_asm_clear_screen
	.type bs_asm_clear_screen,@function
bs_asm_clear_screen:
	ldx #0
.Lcs_loop:
	lda #$20
	sta $0400,x
	sta $0500,x
	sta $0600,x
	sta $06E8,x
	lda #$01
	sta $D800,x
	sta $D900,x
	sta $DA00,x
	sta $DAE8,x
	inx
	bne .Lcs_loop
	rts

; ---------------------------------------------------------------------------
; void bs_asm_cs8900a_read(uint8_t *dst, uint16_t len, uint16_t io_data_addr)
; ABI: dst=(__rc2,__rc3), len=(A=lo, X=hi), io_data_addr=(__rc4,__rc5)
; Reads len bytes (low-byte-first pairs) from CS8900A RxTxData into dst.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_cs8900a_read,"ax",@progbits
	.globl bs_asm_cs8900a_read
	.type bs_asm_cs8900a_read,@function
bs_asm_cs8900a_read:
	sta __rc6		; remaining lo
	stx __rc7		; remaining hi
	ora __rc7
	beq .Lrd_done
.Lrd_loop:
	ldy #0
	lda (__rc4),y
	sta (__rc2),y
	inc __rc2
	bne .Lrd_no_p1
	inc __rc3
.Lrd_no_p1:
	lda __rc6
	bne .Lrd_dec1_lo
	dec __rc7
.Lrd_dec1_lo:
	dec __rc6
	lda __rc6
	ora __rc7
	beq .Lrd_done
	ldy #1
	lda (__rc4),y
	ldy #0
	sta (__rc2),y
	inc __rc2
	bne .Lrd_no_p2
	inc __rc3
.Lrd_no_p2:
	lda __rc6
	bne .Lrd_dec2_lo
	dec __rc7
.Lrd_dec2_lo:
	dec __rc6
	lda __rc6
	ora __rc7
	bne .Lrd_loop
.Lrd_done:
	rts

; ---------------------------------------------------------------------------
; void bs_asm_cs8900a_write(const uint8_t *src, uint16_t len, uint16_t io_data_addr)
; ABI: src=(__rc2,__rc3), len=(A=lo, X=hi), io_data_addr=(__rc4,__rc5)
; Streams len bytes (low-byte-first pairs) to CS8900A RxTxData.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_cs8900a_write,"ax",@progbits
	.globl bs_asm_cs8900a_write
	.type bs_asm_cs8900a_write,@function
bs_asm_cs8900a_write:
	sta __rc6		; remaining lo
	stx __rc7		; remaining hi
	ora __rc7
	beq .Lwr_done
.Lwr_loop:
	ldy #0
	lda (__rc2),y
	sta (__rc4),y
	inc __rc2
	bne .Lwr_no_p1
	inc __rc3
.Lwr_no_p1:
	lda __rc6
	bne .Lwr_dec1_lo
	dec __rc7
.Lwr_dec1_lo:
	dec __rc6
	lda __rc6
	ora __rc7
	beq .Lwr_done
	ldy #0
	lda (__rc2),y
	ldy #1
	sta (__rc4),y
	inc __rc2
	bne .Lwr_no_p2
	inc __rc3
.Lwr_no_p2:
	lda __rc6
	bne .Lwr_dec2_lo
	dec __rc7
.Lwr_dec2_lo:
	dec __rc6
	lda __rc6
	ora __rc7
	bne .Lwr_loop
.Lwr_done:
	rts

; ---------------------------------------------------------------------------
; uint32_t bs_asm_read_jiffy24(void)
; Returns 24-bit big-endian KERNAL jiffy clock ($00A0-$00A2) atomically.
; ABI return: A=bits0..7, X=bits8..15, __rc2=bits16..23, __rc3=0
; ---------------------------------------------------------------------------
	.section .text.bs_asm_read_jiffy24,"ax",@progbits
	.globl bs_asm_read_jiffy24
	.type bs_asm_read_jiffy24,@function
bs_asm_read_jiffy24:
	sei
	lda $00A2
	ldx $00A1
	ldy $00A0
	cli
	sty __rc2
	ldy #0
	sty __rc3
	rts

; ---------------------------------------------------------------------------
; uint16_t bs_asm_kernal_load_file(const char *name, uint8_t name_len,
;                                  uint8_t dev, uint8_t *dst,
;                                  uint16_t max_len)
; ABI: name=(__rc2,__rc3), name_len=A, dev=X, dst=(__rc4,__rc5),
;      max_len=(__rc6,__rc7)
; Reads via KERNAL OPEN/CHKIN/CHRIN with a strict max_len cap so an oversized
; disk file cannot overrun dst. Skips the 2-byte PRG load-address header.
; Returns loaded data byte count in A/X, or 0 on error/missing/oversize.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_kernal_load_file,"ax",@progbits
	.globl bs_asm_kernal_load_file
	.type bs_asm_kernal_load_file,@function
bs_asm_kernal_load_file:
	sta __rc8		; name_len
	stx __rc9		; dev
	lda $0001
	pha
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Llf_c64a
	lda $FF00
	pha
	lda #$0E
	sta $FF00
.Llf_c64a:
#endif
	lda #$36
	sta $0001
	cli
	lda $009D
	pha
	lda #$00
	jsr $FF90		; SETMSG(0): suppress KERNAL messages
	lda #1
	ldx __rc9
	ldy #0			; sequential read channel
	jsr $FFBA		; SETLFS
	lda __rc8
	ldx __rc2
	ldy __rc3
	jsr $FFBD		; SETNAM
	jsr $FFC0		; OPEN
	bcc .Llf_opened
	jmp .Llf_fail_noclose
.Llf_opened:
	ldx #1
	jsr $FFC6		; CHKIN (logical file in X)
	bcc .Llf_chkin_ok
	jmp .Llf_fail_close
.Llf_chkin_ok:
	; Skip 2-byte PRG load-address header (reject truncated <2 B files).
	jsr $FFCF		; CHRIN
	lda $0090
	beq .Llf_hdr1_ok
	jmp .Llf_fail_close
.Llf_hdr1_ok:
	jsr $FFCF
	lda $0090
	beq .Llf_hdr2_ok
	jmp .Llf_fail_close
.Llf_hdr2_ok:
	lda __rc6
	ora __rc7
	bne .Llf_cap_ok
	jmp .Llf_fail_close
.Llf_cap_ok:
	lda __rc4
	sta __rc14		; write ptr lo
	lda __rc5
	sta __rc15		; write ptr hi
	lda #0
	sta __rc10		; count lo
	sta __rc11		; count hi
.Llf_loop:
	jsr $FFCF		; CHRIN
	sta __rc16		; data byte
	lda $0090
	beq .Llf_byte_ok
	cmp #$40		; EOI on last valid byte -> still store it
	beq .Llf_byte_ok
	jmp .Llf_fail_close
.Llf_byte_ok:
	lda __rc10
	cmp __rc6
	bne .Llf_room
	lda __rc11
	cmp __rc7
	beq .Llf_fail_close	; more bytes than max_len -> reject
.Llf_room:
	ldy #0
	lda __rc16
	sta (__rc14),y
	inc __rc14
	bne .Llf_nc
	inc __rc15
.Llf_nc:
	inc __rc10
	bne .Llf_nc2
	inc __rc11
.Llf_nc2:
	lda $0090
	and #$40
	beq .Llf_loop		; no EOI yet -> next byte
	jsr $FFCC		; CLRCHN
	lda #1
	jsr $FFC3		; CLOSE
	pla
	sta $009D
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Llf_c64b
	pla
	sta $FF00
.Llf_c64b:
#endif
	pla
	sta $0001
	cli
	lda __rc10
	ldx __rc11
	rts
.Llf_fail_close:
	jsr $FFCC		; CLRCHN
	lda #1
	jsr $FFC3		; CLOSE
.Llf_fail_noclose:
	pla
	sta $009D
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Llf_c64c
	pla
	sta $FF00
.Llf_c64c:
#endif
	pla
	sta $0001
	cli
	lda #0
	tax
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_asm_kernal_save_file(const char *name, uint8_t name_len,
;                                 uint8_t dev, const uint8_t *src, uint16_t len)
; ABI: name=(__rc2,__rc3), name_len=A, dev=X, src=(__rc4,__rc5), len=(__rc6,__rc7)
; Scratches existing file via cmd channel 15 ("S0:<name>") then calls SAVE.
; Returns 1 on success, 0 on error / write-protect.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_kernal_save_file,"ax",@progbits
	.globl bs_asm_kernal_save_file
	.type bs_asm_kernal_save_file,@function
bs_asm_kernal_save_file:
	sta __rc8		; name_len
	stx __rc9		; dev
	lda $0001
	pha
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lsf_c64a
	lda $FF00
	pha
	lda #$0E
	sta $FF00
.Lsf_c64a:
#endif
	lda #$36
	sta $0001
	cli
	lda $009D
	pha
	lda #$00
	jsr $FF90		; SETMSG(0): suppress KERNAL messages
	; Build "S0:<name>" at $03BC (max 16 chars -> 19 bytes total, strictly below $0400)
	lda #'S'
	sta $03BC
	lda #'0'
	sta $03BD
	lda #':'
	sta $03BE
	ldy #0
.Lsf_cp:
	cpy __rc8
	beq .Lsf_cp_done
	lda (__rc2),y
	sta $03BF,y
	iny
	cpy #16
	bne .Lsf_cp
.Lsf_cp_done:
	sty __rc8		; clamped name_len
	; OPEN 15,dev,15,"S0:<name>" + CLOSE 15 (ignore error if missing)
	lda #15
	ldx __rc9
	ldy #15
	jsr $FFBA		; SETLFS
	clc
	lda __rc8
	adc #3
	ldx #<$03BC
	ldy #>$03BC
	jsr $FFBD		; SETNAM
	jsr $FFC0		; OPEN
	lda #15
	jsr $FFC3		; CLOSE
	; Now SAVE src..src+len using channel 1, dev, SA=1
	lda #1
	ldx __rc9
	ldy #1
	jsr $FFBA		; SETLFS
	lda __rc8
	ldx #<$03BF
	ldy #>$03BF
	jsr $FFBD		; SETNAM
	; Store start ptr in $FB/$FC, end ptr in X/Y
	lda __rc4
	sta $00FB
	lda __rc5
	sta $00FC
	clc
	lda __rc4
	adc __rc6
	tax
	lda __rc5
	adc __rc7
	tay
	lda #$FB
	jsr $FFD8		; SAVE
	bcs .Lsf_err
	pla
	sta $009D
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lsf_c64b
	pla
	sta $FF00
.Lsf_c64b:
#endif
	pla
	sta $0001
	cli
	lda #1
	rts
.Lsf_err:
	pla
	sta $009D
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lsf_c64c
	pla
	sta $FF00
.Lsf_c64c:
#endif
	pla
	sta $0001
	cli
	lda #0
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_asm_chain_load(const char *name, uint8_t name_len, uint8_t dev)
; ABI: name=(__rc2,__rc3), name_len=A, dev=X
; Copies trampoline into $CE00..$CE7F and filename into $03BC..$03CB
; (strictly preserving $0390..$03B5 handoff block, $0340 sprite 0, and BSS!).
; Returns 0 if file missing; never returns on success.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_chain_load,"ax",@progbits
	.globl bs_asm_chain_load
	.type bs_asm_chain_load,@function
bs_asm_chain_load:
	sta __rc4		; name_len
	stx __rc5		; dev
	ldy #0
.Lcl_fn:
	cpy __rc4
	beq .Lcl_fn_done
	lda (__rc2),y
	sta $03BC,y
	iny
	cpy #16
	bne .Lcl_fn
.Lcl_fn_done:
	sty __rc4
	; Copy trampoline code to $CE00 (above .bss, below $D000 soft stack top).
	; Use unsigned countdown (cpx #0 / bne) because BREADSURF_VDC trampoline
	; exceeds 128 bytes, which would exit after 1 byte with signed bpl.
	ldx #(.Lcl_end - .Lcl_tramp)
.Lcl_cp:
	dex
	lda .Lcl_tramp,x
	sta $CE00,x
	cpx #0
	bne .Lcl_cp
	; Patch dev and name_len immediates inside copied trampoline
	lda __rc5
	sta $CE00 + (.Lcl_dev - .Lcl_tramp + 1)
	lda __rc4
	sta $CE00 + (.Lcl_len - .Lcl_tramp + 1)
	jmp $CE00

.Lcl_tramp:
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lcl_c64a
	lda #$0E
	sta $FF00
.Lcl_c64a:
#endif
	lda #$37
	sta $0001
	lda #1
.Lcl_dev:
	ldx #8			; patched with dev
	ldy #1			; SA=1: load to PRG header ($0801)
	jsr $FFBA		; SETLFS
.Lcl_len:
	lda #4			; patched with name_len
	ldx #<$03BC
	ldy #>$03BC
	jsr $FFBD		; SETNAM
	lda #0			; LOAD
	jsr $FFD5
	bcc .Lcl_ok
	lda #$36
	sta $0001
	lda #0
	rts
.Lcl_ok:
	stx $002D		; VARTAB lo
	sty $002E		; VARTAB hi
	ldx #$FF
	txs
	; Scan BASIC stub ($0804..$080F) for $9E (SYS token)
	ldy #4
.Lcl_scan:
	lda $0800,y
	iny
	cmp #$9E
	bne .Lcl_scan
	; Parse ASCII decimal address into $FC/$FD
	lda #0
	sta $00FC
	sta $00FD
.Lcl_dig:
	lda $0800,y
	iny
	cmp #$20
	beq .Lcl_dig
	cmp #$30
	bcc .Lcl_go
	cmp #$3A
	bcs .Lcl_go
	and #$0F
	sta $00FE
	; val = val*10 + digit = (val*4 + val)*2 + digit
	lda $00FC
	sta $00FB
	lda $00FD
	sta $00FF
	asl $00FC
	rol $00FD
	asl $00FC
	rol $00FD
	clc
	lda $00FC
	adc $00FB
	sta $00FC
	lda $00FD
	adc $00FF
	sta $00FD
	asl $00FC
	rol $00FD
	clc
	lda $00FC
	adc $00FE
	sta $00FC
	bcc .Lcl_dig
	inc $00FD
	bne .Lcl_dig
.Lcl_go:
	jmp ($00FC)
.Lcl_end:

; ---------------------------------------------------------------------------
; uint8_t bs_asm_chain_swap_prompt(uint8_t name_len)
; ABI: name_len=A (filename already copied to $03BC.. by bs_asm_chain_load).
; Runs with KERNAL mapped ($01=$36; C128 $FF00=$0E when $02A7!=0).
; Prints clear + "INSERT DISK FOR <NAME>\r[RET] RETRY / [STOP] CANCEL\r"
; via KERNAL CHROUT ($FFD2), then waits on GETIN ($FFE4):
;   RETURN ($0D) / SPACE ($20) -> returns 1 (retry)
;   RUN/STOP ($03) / ESC ($1B) -> returns 0 (cancel)
; ---------------------------------------------------------------------------
	.section .rodata.bs_asm_chain_swap_prompt,"a",@progbits
.Lsp_hdr:
	.byte $93,$0D
	.ascii "INSERT DISK: "
	.byte 0
.Lsp_ftr:
	.byte $0D
	.ascii "[RET] OK [STOP] ESC"
	.byte $0D,0

	.section .text.bs_asm_chain_swap_prompt,"ax",@progbits
	.globl bs_asm_chain_swap_prompt
	.type bs_asm_chain_swap_prompt,@function
bs_asm_chain_swap_prompt:
	sta __rc4		; name_len
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lsp_c64a
	lda $FF00
	pha
	lda #$0E
	sta $FF00
	lda #0
	sta $00D0		; flush C128 key queue before prompt
.Lsp_c64a:
#endif
	lda #$36
	sta $0001
	lda #0
	sta $00C6		; flush C64 key queue before prompt
	cli
	ldx #0
.Lsp_p1:
	lda .Lsp_hdr,x
	beq .Lsp_pfn
	jsr $FFD2
	inx
	bne .Lsp_p1
.Lsp_pfn:
	ldx #0
.Lsp_pfn_lp:
	cpx __rc4
	beq .Lsp_p2init
	lda $03BC,x
	jsr $FFD2
	inx
	bne .Lsp_pfn_lp
.Lsp_p2init:
	ldx #0
.Lsp_p2:
	lda .Lsp_ftr,x
	beq .Lsp_wait
	jsr $FFD2
	inx
	bne .Lsp_p2
.Lsp_wait:
	jsr $FFE4
	cmp #$0D
	beq .Lsp_retry
	cmp #$20
	beq .Lsp_retry
	cmp #$03
	beq .Lsp_cancel
	cmp #$1B
	beq .Lsp_cancel
	bne .Lsp_wait
.Lsp_retry:
	lda #1
	bne .Lsp_done
.Lsp_cancel:
	lda #0
.Lsp_done:
#ifdef BREADSURF_VDC
	tax
	lda $02A7
	beq .Lsp_c64b
	pla
	sta $FF00
.Lsp_c64b:
	txa
#endif
	rts

; ---------------------------------------------------------------------------
; void bs_asm_render_cursor(uint8_t *dst64, uint8_t mode, uint8_t frame)
; ABI: dst64=(__rc2,__rc3), mode=A, frame=X
; Renders 12x15 arrow (mode=0) or 8-frame emptying + 180-deg CW rotating
; hourglass (mode!=0, frames 0..4 upright drain, 5=45deg, 6=90deg, 7=135deg).
; Lives in its own text/rodata sections so DHCP.PRG garbage-collects it.
; ---------------------------------------------------------------------------
	.section .rodata.bs_asm_render_cursor,"a",@progbits
kAsmArrowB0:
	.byte $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF,$FF,$F8,$DC,$8C,$06,$06,$03
kAsmHgHalfB0:
	.byte $FF,$40,$40,$20,$10,$08,$05
kAsmHgHalfB1:
	.byte $F8,$10,$10,$20,$40,$80,$00
kAsmSandMaskB0:
	.byte $00,$02,$07,$0F,$1F
kAsmSandMaskB1:
	.byte $00,$00,$00,$80,$C0
kAsmSandLvl:
	.byte $43,$21,$10,$00,$00
	.byte $03,$21,$11,$00,$12
	.byte $00,$21,$10,$10,$23
	.byte $00,$01,$11,$02,$34
	.byte $00,$00,$00,$12,$34
kAsmHgTilt45B0:
	.byte $01,$03,$04,$08,$08,$04,$06,$23,$DD,$6E,$36,$1D,$0E,$04
kAsmHgTilt45B1:
	.byte $00,$80,$C0,$60,$30,$18,$20,$00,$00,$80,$80,$00,$00,$00
kAsmHgHorizB0:
	.byte $80,$E0,$B0,$B8,$B7,$B0
kAsmHgHorizB1:
	.byte $08,$38,$48,$88,$08,$08
; 7x9 mini spinning hourglass for BS_CURSOR_LOADING (Byte 2, rows 10..18).
kAsmMiniHg:
	.byte $7F,$7F,$3E,$1C,$08,$14,$22,$41,$7F ; frame 0
	.byte $7F,$5D,$3E,$1C,$08,$1C,$22,$49,$7F ; frame 1
	.byte $7F,$41,$3E,$1C,$08,$1C,$2A,$5D,$7F ; frame 2
	.byte $7F,$41,$22,$1C,$08,$1C,$3E,$5D,$7F ; frame 3
	.byte $7F,$41,$22,$14,$08,$1C,$3E,$7F,$7F ; frame 4
	.byte $0C,$12,$22,$44,$38,$22,$44,$48,$30 ; frame 5 (45 deg CW)
	.byte $00,$41,$63,$55,$49,$55,$63,$41,$00 ; frame 6 (90 deg horiz)
kAsmMiniOff:
	.byte 0,9,18,27,36,45,54,53

	.section .text.bs_asm_render_cursor,"ax",@progbits
	.globl bs_asm_render_cursor
	.type bs_asm_render_cursor,@function
bs_asm_render_cursor:
	pha
	txa
	and #$07
	sta __rc4		; __rc4 = frame & 7
	ldy #63
	lda #0
.Lcur_clr:
	sta (__rc2),y
	dey
	bpl .Lcur_clr
	pla
	cmp #2
	beq .Lcur_busy
	pha
	ldx #0
	ldy #0
.Lcur_arr:
	lda kAsmArrowB0,x
	sta (__rc2),y
	iny
	iny
	iny
	inx
	cpx #15
	bne .Lcur_arr
	ldy #25
	lda #$80
	sta (__rc2),y
	pla
	beq .Lcur_done
	; BS_CURSOR_LOADING (1): overlay 7x9 mini hourglass in Byte 2 rows 10..18.
	ldx __rc4
	lda kAsmMiniOff,x
	tax			; X = start index in kAsmMiniHg
	ldy #32			; Sprite row 10, byte 2
	lda #9
	sta __rc5
.Lcur_m_loop:
	lda kAsmMiniHg,x
	sta (__rc2),y
	lda __rc4
	cmp #7
	beq .Lcur_m_rev
	inx
	bne .Lcur_m_next
.Lcur_m_rev:
	dex
.Lcur_m_next:
	iny
	iny
	iny
	dec __rc5
	bne .Lcur_m_loop
.Lcur_done:
	rts

.Lcur_busy:
	lda __rc4
	cmp #5
	bcc .Lcur_upright
	cmp #6
	beq .Lcur_horiz
	; Frame 5 (45 deg CW) or Frame 7 (135 deg CW vertical mirror)
	lda #0
	ldy #3
	ldx __rc4
	cpx #5
	beq .Lcur_t_go
	lda #39
	ldy #$FD
.Lcur_t_go:
	sta __rc5
	sty __rc6
	ldx #0
.Lcur_t_loop:
	ldy __rc5
	lda kAsmHgTilt45B0,x
	sta (__rc2),y
	iny
	lda kAsmHgTilt45B1,x
	sta (__rc2),y
	clc
	lda __rc5
	adc __rc6
	sta __rc5
	inx
	cpx #14
	bne .Lcur_t_loop
	rts

.Lcur_horiz:
	ldx #0
	lda #3
	sta __rc5
	lda #36
	sta __rc6
.Lcur_h_loop:
	ldy __rc5
	lda kAsmHgHorizB0,x
	sta (__rc2),y
	iny
	lda kAsmHgHorizB1,x
	sta (__rc2),y
	ldy __rc6
	lda kAsmHgHorizB0,x
	sta (__rc2),y
	iny
	lda kAsmHgHorizB1,x
	sta (__rc2),y
	clc
	lda __rc5
	adc #3
	sta __rc5
	sec
	lda __rc6
	sbc #3
	sta __rc6
	inx
	cpx #6
	bne .Lcur_h_loop
	rts

.Lcur_upright:
	ldx #0
	lda #0
	sta __rc5
	lda #36
	sta __rc6
.Lcur_u_loop:
	ldy __rc5
	lda kAsmHgHalfB0,x
	sta (__rc2),y
	iny
	lda kAsmHgHalfB1,x
	sta (__rc2),y
	ldy __rc6
	lda kAsmHgHalfB0,x
	sta (__rc2),y
	iny
	lda kAsmHgHalfB1,x
	sta (__rc2),y
	clc
	lda __rc5
	adc #3
	sta __rc5
	sec
	lda __rc6
	sbc #3
	sta __rc6
	inx
	cpx #7
	bne .Lcur_u_loop
	lda __rc4
	asl a
	asl a
	clc
	adc __rc4
	sta __rc7
	lda #6
	sta __rc5
	lda #5
	sta __rc8
.Lcur_s_loop:
	ldx __rc7
	lda kAsmSandLvl,x
	pha
	lsr a
	lsr a
	lsr a
	lsr a
	jsr .Lcur_or_sand
	pla
	and #$0F
	jsr .Lcur_or_sand
	inc __rc7
	dec __rc8
	bne .Lcur_s_loop
	rts

.Lcur_or_sand:
	tax
	ldy __rc5
	lda (__rc2),y
	ora kAsmSandMaskB0,x
	sta (__rc2),y
	iny
	lda (__rc2),y
	ora kAsmSandMaskB1,x
	sta (__rc2),y
	clc
	lda __rc5
	adc #3
	sta __rc5
	rts

#ifndef BREADSURF_80COL
; ---------------------------------------------------------------------------
; uint8_t bs_asm_load_bsov_reu(const char *name, uint8_t dev, uint8_t reu_hi)
; ABI: name=(__rc2,__rc3), dev=A, reu_hi=X
; Streams raw "BSOV" file from IEC dev into REU bank 2 at (reu_hi << 8),
; checking magic, length (1..8180), load_addr ($6800), and 16-bit checksum.
; Uses $C000 (40-col) / $C100 (C128) as 256-byte bounce page.
; Returns overlay ID on success, $FF on failure.
; ---------------------------------------------------------------------------
#define BS_OVL_BOUNCE_HI $C1
#define BS_OVL_BOUNCE_ADDR $C100
	.section .text.bs_asm_load_bsov_reu,"ax",@progbits
	.globl bs_asm_load_bsov_reu
	.type bs_asm_load_bsov_reu,@function
bs_asm_load_bsov_reu:
	sta __rc4		; dev
	stx __rc5		; current REU hi page (reu_hi..)
	; Copy NUL-terminated name into $03BC..$03CB
	ldy #0
.Lbo_fn:
	lda (__rc2),y
	beq .Lbo_fn_done
	sta $03BC,y
	iny
	cpy #16
	bne .Lbo_fn
.Lbo_fn_done:
	sty __rc6		; name_len
	; Switch to KERNAL ROM + I/O visible
	lda $0001
	pha
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lbo_c64a
	lda $FF00
	pha
	lda #$0E
	sta $FF00
.Lbo_c64a:
#endif
	lda #$36
	sta $0001
	cli
	lda $009D
	pha
	lda #$00
	jsr $FF90		; SETMSG(0)
	lda #1
	ldx __rc4
	ldy #0
	jsr $FFBA		; SETLFS(1, dev, 0)
	lda __rc6
	ldx #<$03BC
	ldy #>$03BC
	jsr $FFBD		; SETNAM
	jsr $FFC0		; OPEN
	bcc .Lbo_open_ok
	jmp .Lbo_fail_noclose
.Lbo_open_ok:
	ldx #1
	jsr $FFC6		; CHKIN(1)
	bcc .Lbo_chkin_ok
	jmp .Lbo_fail_close
.Lbo_chkin_ok:
	; Read 12-byte "BSOV" header into $03BC..$03C7
	ldy #0
.Lbo_hdr:
	sty __rc7
	jsr $FFCF		; CHRIN
	ldy __rc7
	sta $03BC,y
	lda $0090
	beq .Lbo_hdr_ok
	jmp .Lbo_fail_close
.Lbo_hdr_ok:
	iny
	cpy #12
	bne .Lbo_hdr
	; Verify magic "BSOV" & load_addr == $6800
	lda $03BC
	cmp #'B'
	bne .Lbo_bad
	lda $03BD
	cmp #'S'
	bne .Lbo_bad
	lda $03BE
	cmp #'O'
	bne .Lbo_bad
	lda $03BF
	cmp #'V'
	bne .Lbo_bad
	lda $03C6		; load_addr lo == $00
	bne .Lbo_bad
	lda $03C7		; load_addr hi == $68
	cmp #$68
	bne .Lbo_bad
	; Verify 1 <= plen <= 8180 ($1FF4)
	lda $03C2
	ora $03C3
	beq .Lbo_bad
	lda $03C3
	cmp #$20
	bcs .Lbo_bad
	; Init running count (__rc8/__rc9), page idx (__rc10), checksum s1/s2 (__rc11/__rc12)
	lda #0
	sta __rc8
	sta __rc9
	sta __rc10
	lda #$A5
	sta __rc11		; s1
	lda #$5A
	sta __rc12		; s2
.Lbo_loop:
	jsr $FFCF		; CHRIN
	sta __rc13		; byte
	lda $0090
	beq .Lbo_bok
	cmp #$40
	beq .Lbo_bok
.Lbo_bad:
	jmp .Lbo_fail_close
.Lbo_bok:
	; Reject payload > 8180 bytes ($1FF4)
	lda __rc9
	cmp #$1F
	bcc .Lbo_room
	bne .Lbo_bad
	lda __rc8
	cmp #$F4
	bcs .Lbo_bad
.Lbo_room:
	; Store in bounce page & update checksum
	ldy __rc10
	lda __rc13
	sta BS_OVL_BOUNCE_ADDR,y
	clc
	adc __rc11
	sta __rc11
	eor __rc12
	sta __rc12
	inc __rc8
	bne .Lbo_nc
	inc __rc9
.Lbo_nc:
	inc __rc10
	bne .Lbo_chk_eoi
	; Full 256-byte page ready -> REU STASH (256 B)
	lda #0
	ldx #1
	jsr .Lbo_stash
	inc __rc5
.Lbo_chk_eoi:
	lda $0090
	and #$40
	beq .Lbo_loop
	; Flush partial trailing page if __rc10 != 0
	lda __rc10
	beq .Lbo_verify
	ldx #0
	jsr .Lbo_stash
.Lbo_verify:
	jsr $FFCC		; CLRCHN
	lda #1
	jsr $FFC3		; CLOSE
	; Check total_read == plen && s1 == hdr[8] && s2 == hdr[9]
	lda __rc8
	cmp $03C2
	bne .Lbo_mismatch
	lda __rc9
	cmp $03C3
	bne .Lbo_mismatch
	lda __rc11
	cmp $03C4
	bne .Lbo_mismatch
	lda __rc12
	cmp $03C5
	bne .Lbo_mismatch
	lda $03C0		; overlay ID
	jmp .Lbo_exit
.Lbo_fail_close:
	jsr $FFCC
	lda #1
	jsr $FFC3
.Lbo_fail_noclose:
.Lbo_mismatch:
	lda #$FF
.Lbo_exit:
	sta __rc13
	pla
	sta $009D
	sei
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lbo_c64b
	pla
	sta $FF00
.Lbo_c64b:
#endif
	pla
	sta $0001
	cli
	lda __rc13
	rts

; Helper: REU STASH A/X bytes from bounce page -> bank 2 : (__rc5 << 8)
.Lbo_stash:
	sta $DF07
	stx $DF08
	lda #0
	sta $DF0B		; Segment 0 (safe on <=16M & 64M REU)
	sta $DF02
	sta $DF04
	sta $DF09
	sta $DF0A
	lda #BS_OVL_BOUNCE_HI
	sta $DF03
	lda __rc5
	sta $DF05
	lda #2			; REU bank 2 (slot 4)
	sta $DF06
	lda #$90		; STASH (C64 -> REU)
	sta $DF01
	rts

; ---------------------------------------------------------------------------
; void bs_asm_run_reu_ovl(uint8_t reu_hi, void *stage_ptr)
; ABI: reu_hi=A, stage_ptr=(__rc2,__rc3)
; Copies swap trampoline to $CE80 (strictly outside $6800-$87FF), saves ZP
; ($0002-$008F) & resident $6800-$87FF to REU bank 2, loads overlay into
; $6800, calls ($6806) with stage_ptr in (__rc2,__rc3), and restores both.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_run_reu_ovl,"ax",@progbits
	.globl bs_asm_run_reu_ovl
	.type bs_asm_run_reu_ovl,@function
bs_asm_run_reu_ovl:
	sta __rc4		; reu_hi
	ldx #(.Lrov_end - .Lrov_tramp)
.Lrov_cp:
	dex
	lda .Lrov_tramp,x
	sta $CE80,x
	cpx #0
	bne .Lrov_cp
	lda __rc4
	sta $CE80 + (.Lrov_hi - .Lrov_tramp + 1)
	lda __rc2
	sta $CE80 + (.Lrov_slo - .Lrov_tramp + 1)
	lda __rc3
	sta $CE80 + (.Lrov_shi - .Lrov_tramp + 1)
	jmp $CE80

.Lrov_tramp:
	sei
	lda #0
	sta $DF0B		; Segment 0
	sta $DF09
	sta $DF0A
	; 1. Save ZP $0002-$008F (142 B) -> REU bank 2 : $7000
	lda #$90
	jsr $CE80 + (.Lrov_dma_zp - .Lrov_tramp)
	; 2. Save resident $6800-$91FF (10,752 B = 8K ovl + 2.5K scratch) -> bank 2 : $0000
	lda #$00
	ldx #$90
	ldy #$2A
	jsr $CE80 + (.Lrov_dma_ovl - .Lrov_tramp)
	; 3. Fetch overlay REU bank 2 : (reu_hi << 8) (8,192 B) -> $6800
.Lrov_hi:
	lda #$30		; patched: reu_hi ($30 CSS.OVL / $50 JS.OVL)
	ldx #$91
	ldy #$20
	jsr $CE80 + (.Lrov_dma_ovl - .Lrov_tramp)
	; 4. Call overlay entry apply_stage(stage_ptr) via ($6806)
.Lrov_slo:
	lda #$00		; patched: stage_ptr lo
	sta __rc2
.Lrov_shi:
	lda #$C1		; patched: stage_ptr hi
	sta __rc3
	jsr $CE80 + (.Lrov_call - .Lrov_tramp)
	; 5. Restore resident $6800-$91FF (10,752 B) <- REU bank 2 : $0000
	lda #0
	sta $DF0B
	sta $DF09
	sta $DF0A
	lda #$00
	ldx #$91
	ldy #$2A
	jsr $CE80 + (.Lrov_dma_ovl - .Lrov_tramp)
	; 6. Restore ZP $0002-$008F <- REU bank 2 : $7000
	lda #$91
	jsr $CE80 + (.Lrov_dma_zp - .Lrov_tramp)
	cli
	rts

.Lrov_call:
	jmp ($6806)

; A = cmd ($90 STASH / $91 FETCH) for ZP $0002 (142 B) <-> bank 2:$7000
.Lrov_dma_zp:
	ldx #2
	stx $DF02
	stx $DF06
	ldx #0
	stx $DF03
	stx $DF04
	stx $DF08
	ldx #$70
	stx $DF05
	ldx #$8E
	stx $DF07
	sta $DF01
	rts

; A = reu_hi ($00/$30/$50), X = cmd ($90/$91), Y = len_hi ($2A/$20) for $6800 <-> bank 2
.Lrov_dma_ovl:
	sta $DF05
	lda #0
	sta $DF02
	sta $DF04
	sta $DF07
	lda #$68
	sta $DF03
	lda #2
	sta $DF06
	sty $DF08
	stx $DF01
	rts
.Lrov_end:
#endif /* !BREADSURF_80COL */
