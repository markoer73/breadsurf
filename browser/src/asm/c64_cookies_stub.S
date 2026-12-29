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
; Tiny resident trampoline for REU/GeoRAM-loaded COOKIES.OVL ($D000-$D5EF).
; On Stock 64K (g_cookies_ovl_ready == 0), every call returns 0 immediately.
;

	.zeropage __rc2
	.zeropage __rc3
	.zeropage __rc4
	.zeropage __rc5
	.zeropage __rc16
	.zeropage __rc17
	.zeropage __rc18
	.zeropage __rc19

	.section .bss.g_cookies_ovl_ready,"aw",@nobits
	.globl g_cookies_ovl_ready
g_cookies_ovl_ready:
	.zero 1

; ---------------------------------------------------------------------------
; void bs_asm_copy_to_d000(const uint8_t *src, uint16_t len)
; ABI: src=(__rc2,__rc3), len=A/X (A=lo, X=hi)
; Copies verified COOKIES.OVL payload into RAM under I/O at $D000 ($01=$34).
; ---------------------------------------------------------------------------
	.section .text.bs_asm_copy_to_d000,"ax",@progbits
	.globl bs_asm_copy_to_d000
	.type bs_asm_copy_to_d000,@function
bs_asm_copy_to_d000:
	sta __rc16		; len lo
	stx __rc17		; len hi
	lda #$00
	sta __rc18
	lda #$D0
	sta __rc19
	php
	sei
	lda $01
	pha
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lcp_c64a
	lda $FF00
	pha
	lda #$3F
	sta $FF00
.Lcp_c64a:
#endif
	lda #$34
	sta $01
	ldy #0
.Lcp_full:
	lda __rc17
	beq .Lcp_tail
.Lcp_pg:
	lda (__rc2),y
	sta (__rc18),y
	iny
	bne .Lcp_pg
	inc __rc3
	inc __rc19
	dec __rc17
	bne .Lcp_full
.Lcp_tail:
	ldy #0
.Lcp_tl:
	cpy __rc16
	beq .Lcp_done
	lda (__rc2),y
	sta (__rc18),y
	iny
	bne .Lcp_tl
.Lcp_done:
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lcp_c64b
	pla
	sta $FF00
.Lcp_c64b:
#endif
	pla
	sta $01
	plp
	rts

; ---------------------------------------------------------------------------
; Shared trampoline: Y = jump-table offset at $D000 (0,3,6,9,12,15).
; Preserves incoming A, X, __rc2..__rc7 and callee-saved __rc20..__rc31.
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_stub,"ax",@progbits
.Lck_tramp:
	sty __rc18
	ldy g_cookies_ovl_ready
	bne .Lck_go
	lda #0
	rts
.Lck_go:
	sta __rc16		; preserve incoming A across $01 switch
	lda #$D0
	sta __rc19
	php
	sei
	lda $01
	pha
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lck_c64a
	lda $FF00
	pha
	lda #$3F
	sta $FF00
.Lck_c64a:
#endif
	lda #$34
	sta $01
	lda __rc16		; restore incoming A for callee
	jsr .Lck_ind
	sta __rc16		; preserve return A across $01 restore
#ifdef BREADSURF_VDC
	lda $02A7
	beq .Lck_c64b
	pla
	sta $FF00
.Lck_c64b:
#endif
	pla
	sta $01
	plp
	lda __rc16
	rts
.Lck_ind:
	jmp (__rc18)

	.globl bs_cookie_ram_init
	.type bs_cookie_ram_init,@function
bs_cookie_ram_init:
	ldy #0
	jmp .Lck_tramp

#ifdef BREADSURF_80COL
	.globl bs_cookie_init
	.type bs_cookie_init,@function
bs_cookie_init:
	lda #0
	sta __rc2
	sta __rc3
	ldy #0
	jmp .Lck_tramp
#endif

	.globl bs_cookie_count
	.type bs_cookie_count,@function
bs_cookie_count:
	ldy #3
	jmp .Lck_tramp

#ifdef BREADSURF_80COL
	.globl bs_cookie_set
	.type bs_cookie_set,@function
bs_cookie_set:
	ldy #6
	jmp .Lck_tramp

	.globl bs_cookie_ingest_header
	.type bs_cookie_ingest_header,@function
bs_cookie_ingest_header:
	ldy #9
	jmp .Lck_tramp

	.globl bs_cookie_build_header
	.type bs_cookie_build_header,@function
bs_cookie_build_header:
	ldy #12
	jmp .Lck_tramp
#else
	.globl bs_cookie_ram_set
	.type bs_cookie_ram_set,@function
bs_cookie_ram_set:
	ldy #6
	jmp .Lck_tramp

	.globl bs_cookie_ram_ingest_header
	.type bs_cookie_ram_ingest_header,@function
bs_cookie_ram_ingest_header:
	ldy #9
	jmp .Lck_tramp

	.globl bs_cookie_ram_build_header
	.type bs_cookie_ram_build_header,@function
bs_cookie_ram_build_header:
	ldy #12
	jmp .Lck_tramp

	.globl bs_cookie_ram_build_spill
	.type bs_cookie_ram_build_spill,@function
bs_cookie_ram_build_spill:
	ldy #18
	jmp .Lck_tramp
#endif

	.globl bs_asm_cookie_export
	.type bs_asm_cookie_export,@function
bs_asm_cookie_export:
	ldy #15
	jmp .Lck_tramp
