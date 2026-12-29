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
; Compact clean-room 6510 Cookie & Client-Storage Vault ($D600-$D7FF).
; Linked as COOKIES.OVL at $D000-$D5EF (entered via resident stub with
; interrupts disabled and $01=$34 ALL RAM). g_ck_evict resides at $D5FF.
; Preserves callee-saved __rc20..__rc31 across all exported functions.
;
; Vault slot layout (4 x 128 B = 512 B at $D600-$D7FF; $D800-$DDFF is color
; RAM / CIA / VDC space on real hardware and must never hold vault data):
;   0: flags (bit0=USED, bit1=STORAGE, bit2=SECURE)
;   1..39: host[39] | 40..63: key[24] | 64..127: val[64]
; COOKIES.DAT payload is this raw 2,048 B vault; validation/checksum live in
; resident cookies.c and import uses bs_cookie_set_impl.
;

	.zeropage __rc2
	.zeropage __rc3
	.zeropage __rc4
	.zeropage __rc5
	.zeropage __rc6
	.zeropage __rc7
	.zeropage __rc8
	.zeropage __rc9
	.zeropage __rc10
	.zeropage __rc11
	.zeropage __rc12
	.zeropage __rc13
	.zeropage __rc14
	.zeropage __rc15
	.zeropage __rc16
	.zeropage __rc17
	.zeropage __rc18
	.zeropage __rc19

	.section .ovl_header,"ax",@progbits
	.globl bs_cookies_ovl_entry
bs_cookies_ovl_entry:
	jmp bs_cookie_init_impl
	jmp bs_cookie_count_impl
	jmp bs_cookie_set_impl
	jmp bs_cookie_ingest_header_impl
	jmp bs_cookie_build_header_impl
	jmp bs_asm_cookie_export_impl
	jmp bs_cookie_build_spill_impl

	.section .rodata.ck_attrs,"a",@progbits
kAttrStr:
	.ascii "secure"		; offset 0, len 6
	.ascii "max-age="	; offset 6, len 8
	.ascii "domain="	; offset 14, len 7

; ---------------------------------------------------------------------------
; void bs_cookie_init_impl(void)
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_init,"ax",@progbits
	.globl bs_cookie_init_impl
	.type bs_cookie_init_impl,@function
bs_cookie_init_impl:
	lda __rc2
	sta $D5F6		; evict_dst lo (g_ck_scratch, or 0 on 80-col)
	lda __rc3
	sta $D5F7		; evict_dst hi
	lda #0
	sta g_ck_evict
	sta $D5FD		; build_header output pos
	sta __rc12
	lda #$D6
	sta __rc13
	lda #0
	tay
	ldx #2
.Lci_l:
	sta (__rc12),y
	iny
	bne .Lci_l
	inc __rc13
	dex
	bne .Lci_l
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_cookie_count_impl(void)
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_count,"ax",@progbits
	.globl bs_cookie_count_impl
	.type bs_cookie_count_impl,@function
bs_cookie_count_impl:
	ldx #0
	lda #0
	sta __rc11
.Lcc_l:
	lda __rc11
	jsr .Lck_slot_ptr
	ldy #0
	lda (__rc12),y
	and #$01
	beq .Lcc_n
	inx
.Lcc_n:
	inc __rc11
	lda __rc11
	cmp #4
	bne .Lcc_l
	txa
	rts

; ---------------------------------------------------------------------------
; Shared helpers
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_core,"ax",@progbits

.Lck_capture_evict:		; Copy victim slot (__rc12,__rc13) to ($D5F6) if set
	lda $D5F6
	ora $D5F7
	beq .Lce_r
	lda $D5F6
	sta __rc16
	lda $D5F7
	sta __rc17
	ldy #127
.Lce_cp:
	lda (__rc12),y
	sta (__rc16),y
	dey
	bpl .Lce_cp
.Lce_r:
	rts

.Lck_slot_ptr:			; A=slot -> (__rc12,__rc13)=$D600+(slot<<7)
	lsr a
	tay
	lda #0
	ror a
	sta __rc12
	tya
	clc
	adc #$D6
	sta __rc13
	rts

.Lck_low:			; Lowercase ASCII in A
	cmp #$41
	bcc .Lcl_r
	cmp #$5B
	bcs .Lcl_r
	ora #$20
.Lcl_r:
	rts

.Lck_skip_ws_rc4:		; Advance Y over ' '/'\t' in (__rc4),y
	lda (__rc4),y
	cmp #$20
	beq .Lsw4
	cmp #$09
	bne .Lsw_r
.Lsw4:
	iny
	bne .Lck_skip_ws_rc4
.Lsw_r:
	rts

.Lck_skip_ws_rc12:		; Advance Y over ' '/'\t' in (__rc12),y (Y < __rc18)
	cpy __rc18
	beq .Lsw_r
	lda (__rc12),y
	cmp #$20
	beq .Lsw12
	cmp #$09
	bne .Lsw_r
.Lsw12:
	iny
	bne .Lck_skip_ws_rc12
	rts

.Lck_attr_eq:			; Compare (__rc12),0..A-1 (CI) with kAttrStr[X..]. Z=1 match.
	sta __rc11
	ldy #0
.Lae_l:
	lda (__rc12),y
	jsr .Lck_low
	cmp kAttrStr,x
	bne .Lae_r
	inx
	iny
	cpy __rc11
	bne .Lae_l
	lda #0
.Lae_r:
	rts

.Lck_val_byte:			; Validate A: C=0 if <$20, $7F, ';', or ('=' when X!=0)
	cmp #$20
	bcc .Lvb_b
	cmp #$7F
	beq .Lvb_b
	cmp #$3B
	beq .Lvb_b
	cpx #0
	beq .Lvb_g
	cmp #$3D
	beq .Lvb_b
.Lvb_g:
	sec
	rts
.Lvb_b:
	clc
	rts

.Lck_strlen_rc16:		; Returns length of (__rc16) in Y
	ldy #0
.Lsl_l:
	lda (__rc16),y
	beq .Lsl_r
	iny
	bne .Lsl_l
.Lsl_r:
	rts

.Lck_host_match:		; Exact CI match (__rc2,__rc3) vs (__rc12,__rc13)+1. Z=1 match.
	ldy #0
.Lhm_l:
	lda (__rc2),y
	jsr .Lck_low
	sta __rc18
	iny
	lda (__rc12),y
	jsr .Lck_low
	cmp __rc18
	bne .Lhm_r
	cmp #0
	beq .Lhm_r
	cpy #39
	bne .Lhm_l
	lda #1
.Lhm_r:
	rts

.Lck_cp_to_slot:		; Copy min(__rc18, A) bytes from (__rc16) to (__rc12)+X
	cmp __rc18
	bcs .Lcts_c
	sta __rc18
.Lcts_c:
	stx __rc19
	ldy #0
.Lcts_l:
	cpy __rc18
	beq .Lcts_r
	lda (__rc16),y
	pha
	tya
	clc
	adc __rc19
	tay
	pla
	sta (__rc12),y
	tya
	sec
	sbc __rc19
	tay
	iny
	bne .Lcts_l
.Lcts_r:
	rts

.Lck_find:			; Assumes $01=$34. Finds matching slot -> C=1, __rc11, (__rc12).
	lda #$FF
	sta __rc14
	lda #0
	sta __rc11
.Lcf_l:
	lda __rc11
	jsr .Lck_slot_ptr
	ldy #0
	lda (__rc12),y
	tax
	and #$01
	bne .Lcf_u
	lda __rc14
	cmp #$FF
	bne .Lcf_n
	lda __rc11
	sta __rc14
	bpl .Lcf_n
.Lcf_u:
	txa
	eor __rc8
	and #$02
	bne .Lcf_n
	jsr .Lck_host_match
	bne .Lcf_n
	ldy #0
	sty __rc18
.Lcf_k:
	ldy __rc18
	cpy __rc9
	beq .Lcf_ke
	lda (__rc4),y
	sta __rc19
	tya
	clc
	adc #40
	tay
	lda (__rc12),y
	cmp __rc19
	bne .Lcf_n
	inc __rc18
	bne .Lcf_k
.Lcf_ke:
	lda __rc9
	clc
	adc #40
	tay
	lda (__rc12),y
	bne .Lcf_n
	sec
	rts
.Lcf_n:
	inc __rc11
	lda __rc11
	cmp #4
	bne .Lcf_l
	clc
	rts

.Lck_store_span:		; host=__rc2, key=__rc4/__rc9, val=__rc6/__rc10, flags=__rc8
	lda __rc2
	ora __rc3
	beq .Lcs_f
	ldy #0
	ldx #1
.Lcs_vh:
	lda (__rc2),y
	beq .Lcs_vhe
	jsr .Lck_val_byte
	bcc .Lcs_f
	iny
	bne .Lcs_vh
.Lcs_vhe:
	cpy #0
	beq .Lcs_f
	lda __rc9
	beq .Lcs_f
	ldy #0
.Lcs_vk:
	lda (__rc4),y
	jsr .Lck_val_byte
	bcc .Lcs_f
	iny
	cpy __rc9
	bne .Lcs_vk
	ldx #0
	ldy #0
.Lcs_vv:
	cpy __rc10
	beq .Lcs_ok
	lda (__rc6),y
	jsr .Lck_val_byte
	bcc .Lcs_f
	iny
	bne .Lcs_vv
.Lcs_f:
	lda #0
	rts
.Lcs_ok:
	jsr .Lck_find
	bcs .Lcs_h
	lda __rc14
	cmp #$FF
	bne .Lcs_ua
	lda g_ck_evict
	sta __rc14
	clc
	adc #1
	and #$03
	sta g_ck_evict
	lda __rc14
	jsr .Lck_slot_ptr
	jsr .Lck_capture_evict
	jmp .Lcs_h
.Lcs_ua:
	jsr .Lck_slot_ptr
.Lcs_h:
	ldy #127
	lda #0
.Lcs_z:
	sta (__rc12),y
	dey
	bpl .Lcs_z
	lda __rc8
	and #$06
	ora #$01
	ldy #0
	sta (__rc12),y
	; Copy lowercased host (max 38) to offset 1
.Lcs_ch:
	cpy #38
	beq .Lcs_chd
	lda (__rc2),y
	beq .Lcs_chd
	jsr .Lck_low
	iny
	sta (__rc12),y
	bne .Lcs_ch
.Lcs_chd:
	; Copy key (max 23) to offset 40
	lda __rc4
	sta __rc16
	lda __rc5
	sta __rc17
	lda __rc9
	sta __rc18
	ldx #40
	lda #23
	jsr .Lck_cp_to_slot
	; Copy val (max 63) to offset 64
	lda __rc6
	sta __rc16
	lda __rc7
	sta __rc17
	lda __rc10
	sta __rc18
	ldx #64
	lda #63
	jsr .Lck_cp_to_slot
	lda #1
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_cookie_set_impl(host, key, val, flags)
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_set,"ax",@progbits
	.globl bs_cookie_set_impl
	.type bs_cookie_set_impl,@function
bs_cookie_set_impl:
	sta __rc8
	lda __rc4
	ora __rc5
	beq .Lbs_f
	lda __rc6
	ora __rc7
	beq .Lbs_f
	lda __rc4
	sta __rc16
	lda __rc5
	sta __rc17
	jsr .Lck_strlen_rc16
	sty __rc9
	lda __rc6
	sta __rc16
	lda __rc7
	sta __rc17
	jsr .Lck_strlen_rc16
	sty __rc10
	jmp .Lck_store_span
.Lbs_f:
	lda #0
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_cookie_ingest_header_impl(host, set_cookie_val)
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_ingest_header,"ax",@progbits
	.globl bs_cookie_ingest_header_impl
	.type bs_cookie_ingest_header_impl,@function
bs_cookie_ingest_header_impl:
	lda __rc2
	ora __rc3
	beq .Lin_f
	ldy #0
	lda (__rc2),y
	beq .Lin_f
	lda __rc4
	ora __rc5
	beq .Lin_f
.Lin_v:
	lda (__rc4),y
	beq .Lin_vo
	cmp #$20
	bcc .Lin_f
	cmp #$7F
	beq .Lin_f
	iny
	cpy #255
	bne .Lin_v
.Lin_f:
	lda #0
	rts
.Lin_vo:
	ldy #0
	jsr .Lck_skip_ws_rc4
	tya
	clc
	adc __rc4
	sta __rc16
	lda __rc5
	adc #0
	sta __rc17
	sty __rc18
.Lin_ke:
	lda (__rc4),y
	beq .Lin_f
	cmp #$3B
	beq .Lin_f
	cmp #$3D
	beq .Lin_kd
	iny
	bne .Lin_ke
.Lin_kd:
	sty __rc19
	tya
	sec
	sbc __rc18
	beq .Lin_f
	sta __rc9
.Lin_kt:
	ldy __rc9
	beq .Lin_f
	dey
	lda (__rc16),y
	cmp #$20
	beq .Lin_ktd
	cmp #$09
	bne .Lin_kto
.Lin_ktd:
	dec __rc9
	bpl .Lin_kt
.Lin_kto:
	ldy __rc19
	iny
	jsr .Lck_skip_ws_rc4
	tya
	clc
	adc __rc4
	sta __rc6
	lda __rc5
	adc #0
	sta __rc7
	sty __rc18
.Lin_ve:
	lda (__rc4),y
	beq .Lin_vd
	cmp #$3B
	beq .Lin_vd
	iny
	bne .Lin_ve
.Lin_vd:
	sty __rc19
	tya
	sec
	sbc __rc18
	sta __rc10
.Lin_vt:
	ldy __rc10
	beq .Lin_vto
	dey
	lda (__rc6),y
	cmp #$20
	beq .Lin_vtd
	cmp #$09
	bne .Lin_vto
.Lin_vtd:
	dec __rc10
	bpl .Lin_vt
.Lin_vto:
	lda __rc19
	clc
	adc __rc4
	sta __rc12
	lda __rc5
	adc #0
	sta __rc13
	lda __rc16
	sta __rc4
	lda __rc17
	sta __rc5
	lda #0
	sta __rc8
	sta __rc15
.Lin_al:
	ldy #0
	lda (__rc12),y
	cmp #$3B
	beq .Lin_as
	jmp .Lin_ap
.Lin_as:
	inc __rc12
	bne .Lin_as1
	inc __rc13
.Lin_as1:
	lda (__rc12),y
	cmp #$20
	beq .Lin_as
	cmp #$09
	beq .Lin_as
	ldy #0
.Lin_ae:
	lda (__rc12),y
	beq .Lin_aed
	cmp #$3B
	beq .Lin_aed
	iny
	bne .Lin_ae
.Lin_aed:
	sty __rc19
.Lin_at:
	cpy #0
	bne .Lin_at_c
	jmp .Lin_adv
.Lin_at_c:
	dey
	lda (__rc12),y
	cmp #$20
	beq .Lin_at
	cmp #$09
	beq .Lin_at
	iny
	sty __rc18
	; Check "secure" (len 6, kAttrStr+0)
	cpy #6
	bne .Lin_cm
	ldx #0
	lda #6
	jsr .Lck_attr_eq
	bne .Lin_cm
	lda __rc8
	ora #$04
	sta __rc8
	bne .Lin_adv
.Lin_cm:
	; Check "max-age=" (len >= 9, kAttrStr+6)
	lda __rc18
	cmp #9
	bcc .Lin_cd
	ldx #6
	lda #8
	jsr .Lck_attr_eq
	bne .Lin_cd
	ldy #8
	jsr .Lck_skip_ws_rc12
	cpy __rc18
	beq .Lin_adv
	lda (__rc12),y
	cmp #$2D
	beq .Lin_sd
	cmp #$30
	bne .Lin_adv
	iny
	cpy __rc18
	bne .Lin_adv
.Lin_sd:
	lda #1
	sta __rc15
	bne .Lin_adv
.Lin_cd:
	; Check "domain=" (len >= 8, kAttrStr+14)
	lda __rc18
	cmp #8
	bcc .Lin_adv
	ldx #14
	lda #7
	jsr .Lck_attr_eq
	bne .Lin_adv
	ldy #7
	jsr .Lck_skip_ws_rc12
	cpy __rc18
	beq .Lin_adv
	lda (__rc12),y
	cmp #$2E
	bne .Lin_dcc
	iny
	cpy __rc18
	beq .Lin_adv
.Lin_dcc:
	sty __rc16
	lda #0
	sta __rc17
.Lin_dcl:
	ldy __rc16
	cpy __rc18
	beq .Lin_dce
	lda (__rc12),y
	jsr .Lck_low
	sta __rc11
	ldy __rc17
	lda (__rc2),y
	jsr .Lck_low
	cmp __rc11
	bne .Lin_fj
	inc __rc16
	inc __rc17
	bne .Lin_dcl
.Lin_dce:
	ldy __rc17
	lda (__rc2),y
	beq .Lin_adv
.Lin_fj:
	lda #0
	rts
.Lin_adv:
	lda __rc19
	clc
	adc __rc12
	sta __rc12
	lda __rc13
	adc #0
	sta __rc13
	jmp .Lin_al
.Lin_ap:
	lda __rc15
	beq .Lin_st
	jsr .Lck_find
	bcc .Lin_dd
	ldy #0
	tya
	sta (__rc12),y
.Lin_dd:
	lda #1
	rts
.Lin_st:
	jmp .Lck_store_span

; ---------------------------------------------------------------------------
; uint8_t bs_cookie_build_header_impl(host, is_https, out_buf, max_len)
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_build_header,"ax",@progbits
	.globl bs_cookie_build_header_impl
	.type bs_cookie_build_header_impl,@function
bs_cookie_build_header_impl:
	sta __rc8
	stx __rc9
	stx $D5FC		; save max_len for spill pass
	lda __rc2
	sta $D5F8		; save host lo/hi for spill pass
	lda __rc3
	sta $D5F9
	lda __rc4
	sta $D5FA		; save out_buf lo/hi for spill pass
	lda __rc5
	sta $D5FB
	lda __rc4
	ora __rc5
	beq .Lbh_z
	lda __rc9
	beq .Lbh_z
	ldy #0
	tya
	sta (__rc4),y
	lda __rc2
	ora __rc3
	beq .Lbh_z
	lda (__rc2),y
	bne .Lbh_g
.Lbh_z:
	lda #0
	sta $D5FD
	rts
.Lbh_g:
	lda #0
	sta __rc10
	sta __rc11
.Lbh_l:
	lda __rc11
	jsr .Lck_slot_ptr
	ldy #0
	lda (__rc12),y
	tax
	and #$01
	beq .Lbh_sk
	txa
	and #$02
	bne .Lbh_sk
	txa
	and #$04
	beq .Lbh_ch
	lda __rc8
	beq .Lbh_sk
.Lbh_ch:
	jsr .Lck_host_match
	beq .Lbh_ok
.Lbh_sk:
	jmp .Lbh_n
.Lbh_ok:
	jsr .Lbh_emit_slot
	bcs .Lbh_d
.Lbh_n:
	inc __rc11
	lda __rc11
	cmp #4
	beq .Lbh_d
	jmp .Lbh_l
.Lbh_d:
	lda __rc10
	sta $D5FD
	rts
.Lbh_emit_slot:			; Emit (__rc12) into (__rc4)+__rc10. C=1 if buffer full.
	; Measure klen @40 (__rc14) and vlen @64 (__rc15)
	lda #40
	jsr .Lbh_flen
	sty __rc14
	lda #64
	jsr .Lbh_flen
	sty __rc15
	; Check pos + (pos?2:0) + klen + 1 + vlen < max_len
	lda __rc10
	beq .Lbh_ns
	clc
	adc #2
	bcs .Lbh_full
.Lbh_ns:
	clc
	adc __rc14
	bcs .Lbh_full
	adc #1
	bcs .Lbh_full
	adc __rc15
	bcs .Lbh_full
	cmp __rc9
	bcs .Lbh_full
	ldy __rc10
	beq .Lbh_ek
	lda #$3B
	sta (__rc4),y
	iny
	lda #$20
	sta (__rc4),y
	iny
	sty __rc10
.Lbh_ek:
	ldx #40
	jsr .Lbh_ef
	ldy __rc10
	lda #$3D
	sta (__rc4),y
	inc __rc10
	ldx #64
	jsr .Lbh_ef
	ldy __rc10
	lda #0
	sta (__rc4),y
	clc
	rts
.Lbh_full:
	sec
	rts
.Lbh_flen:			; A=offset -> Y=strlen((__rc12)+A)
	clc
	adc __rc12
	sta __rc16
	lda __rc13
	adc #0
	sta __rc17
	jmp .Lck_strlen_rc16
.Lbh_ef:			; Emit NUL-terminated string from (__rc12)+X to (__rc4)+__rc10
	stx __rc18
.Lbef_l:
	ldy __rc18
	lda (__rc12),y
	beq .Lbef_r
	ldy __rc10
	sta (__rc4),y
	inc __rc10
	inc __rc18
	bne .Lbef_l
.Lbef_r:
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_cookie_build_spill_impl(void)
; Uses entry pointer in ($D5F6/$D5F7) and host/out_buf/max_len/pos saved by
; bs_cookie_build_header_impl in $D5F8-$D5FD. Caller has already validated
; entry flags, Secure/HTTP gating, and NUL-terminated clean fields.
; Checks exact CI host match, suppresses working-set and out_buf duplicates,
; and appends to out_buf. Returns updated length in A.
; ---------------------------------------------------------------------------
	.section .text.bs_cookie_build_spill,"ax",@progbits
	.globl bs_cookie_build_spill_impl
	.type bs_cookie_build_spill_impl,@function
bs_cookie_build_spill_impl:
	lda $D5F6
	sta __rc6
	sta __rc12
	lda $D5F7
	sta __rc7
	sta __rc13
	lda $D5F8
	sta __rc2		; host lo
	lda $D5F9
	sta __rc3		; host hi
	lda $D5FD
	sta __rc10		; current out_buf pos
	jsr .Lck_host_match
	bne .Lbsp_done
	; Skip if (host, key) is live in the 4-slot RAM working set ($D600-$D7FF)
	lda #40
	jsr .Lbh_flen
	lda __rc16
	sta __rc4
	lda __rc17
	sta __rc5
	sty __rc9
	lda #0
	sta __rc8
	jsr .Lck_find
	bcs .Lbsp_done
	; Load out_buf/max_len and restore entry pointer for out_buf dedup + emit
	lda $D5FA
	sta __rc4		; out_buf lo
	lda $D5FB
	sta __rc5		; out_buf hi
	lda $D5FC
	sta __rc9		; max_len
	lda __rc6
	sta __rc12
	lda __rc7
	sta __rc13
	lda #0
	sta __rc11
.Lbsp_dupl:
	lda __rc11
	cmp __rc10
	bcs .Lbsp_emit
	ldx #40
	ldy __rc11
.Lbsp_dupc:
	lda (__rc4),y
	sta __rc18
	stx __rc19
	txa
	tay
	lda (__rc12),y
	beq .Lbsp_dupkend
	cmp __rc18
	bne .Lbsp_dupnext
	inc __rc19
	ldx __rc19
	inc __rc11
	ldy __rc11
	cpy __rc10
	bcc .Lbsp_dupc
	bcs .Lbsp_emit
.Lbsp_dupkend:
	lda __rc18
	cmp #$3D
	beq .Lbsp_done
.Lbsp_dupnext:
	ldy __rc11
.Lbsp_dupsk:
	cpy __rc10
	bcs .Lbsp_emit
	lda (__rc4),y
	iny
	cmp #$3B
	bne .Lbsp_dupsk
	iny
	sty __rc11
	jmp .Lbsp_dupl
.Lbsp_emit:
	jsr .Lbh_emit_slot
.Lbsp_done:
	lda __rc10
	sta $D5FD
	rts

; ---------------------------------------------------------------------------
; uint8_t bs_asm_cookie_export_impl(uint8_t *out)
; Copies the raw 4 x 128 B vault ($D600-$D7FF) to out. Assumes $01=$34.
; ---------------------------------------------------------------------------
	.section .text.bs_asm_cookie_export,"ax",@progbits
	.globl bs_asm_cookie_export_impl
	.type bs_asm_cookie_export_impl,@function
bs_asm_cookie_export_impl:
	lda __rc2
	sta __rc16
	lda __rc3
	sta __rc17
	lda #$00
	sta __rc18
	lda #$D6
	sta __rc19
	ldx #2
	ldy #0
.Lex_pg:
	lda (__rc18),y
	sta (__rc16),y
	iny
	bne .Lex_pg
	inc __rc17
	inc __rc19
	dex
	bne .Lex_pg
	lda #1
	rts
