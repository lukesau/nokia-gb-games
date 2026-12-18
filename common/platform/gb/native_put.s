;; Copying for the full-screen menus made at build time (native_gb.h): the
;; part that maps the tiles' bank, which is why it is in the first bank.
;; The rest is in native_tiles.c.
;;
;; Video RAM accepts writes only outside the part of each line where the
;; LCD controller is drawing. A tile's 8 bytes go in one batch that starts
;; with the horizontal blank: SYNC waits for a line to be drawn and then for
;; its blank to begin, with interrupts off, and from there 51 cycles of
;; blank and 20 of the next line's OAM scan accept writes. The wait ends up
;; to 16 cycles in and a batch is 46. What is done between two batches has
;; to reach the wait before the next line is drawn, about 50 cycles, or the
;; batch waits a line more. In the vertical blank a batch does not wait.
	.module native_put
	.globl	_native_bank, _native_tile_bank

;; Ends at the start of a horizontal blank, or in the vertical blank with a
;; line or more of it left, or at once with the LCD off; interrupts off.
;; Takes a.
;;
;; Not across the end of the frame with interrupts off, though: the
;; vertical-blank handler would run late and the top lines be drawn with
;; the scroll and tile area of the screen's foot. From line 143 on the wait
;; is for the vertical blank, with interrupts on, and then starts again.
;; The LY register alone is not enough there: it reads 144 a moment before
;; the mode is 1, and 0 through the last line of the blank.
	.macro	SYNC ?again, ?late, ?vb, ?m3, ?m0, ?go
again:
	di
	ldh	a, (#0xff40)
	rla
	jr	nc, go
	ldh	a, (#0xff44)
	cp	a, #143
	jr	c, m3
	jr	z, late
	cp	a, #152
	jr	nc, late
	ldh	a, (#0xff41)
	and	a, #0x03
	dec	a
	jr	z, go
late:
	ei
vb:
	ldh	a, (#0xff44)
	cp	a, #143
	jr	c, again
	cp	a, #145
	jr	c, vb
	cp	a, #151
	jr	c, again
	jr	vb
m3:
	ldh	a, (#0xff41)
	and	a, #0x03
	cp	a, #0x03
	jr	nz, m3
m0:
	ldh	a, (#0xff41)
	and	a, #0x03
	jr	nz, m0
go:
	.endm

	.area	_HOME

;; void native_get_far(uint8_t *out, const uint8_t *bytes): 8 bytes from
;; the tiles' bank.
_native_get_far::
	ld	h, b
	ld	l, c
	di
	ld	a, (#_native_tile_bank)
	ld	(#0x2000), a
	ld	c, #8
1$:
	ld	a, (hl+)
	ld	(de), a
	inc	de
	dec	c
	jr	nz, 1$
	ld	a, (#_native_bank)
	ld	(#0x2000), a
	ei
	ret

;; const uint8_t *native_copy(const uint8_t *list): the tiles of a list
;; from the tiles' bank to the first bit plane of theirs, a tile a line.
;; The list is where each tile's 8 bytes are in the tiles' bank and then
;; the tile they go to; a first address under 0x100 ends it, and what
;; follows that is returned. Called from native_bank, which is mapped again
;; after. Interrupts come between the tiles with the tiles' bank mapped;
;; none of the handlers reads a bank.
_native_copy::
	ld	b, d
	ld	c, e
	ld	a, (#_native_tile_bank)
	ld	(#0x2000), a
1$:
	ld	a, (bc)
	inc	bc
	ld	l, a
	ld	a, (bc)
	inc	bc
	ld	h, a
	or	a, a
	jr	z, 2$
	ld	a, (bc)
	inc	bc
	ld	e, a
	ld	a, (bc)
	inc	bc
	ld	d, a
	SYNC
	.rept	7
	ld	a, (hl+)
	ld	(de), a
	inc	e
	inc	e
	.endm
	ld	a, (hl)
	ld	(de), a
	ei
	jr	1$
2$:
	ld	a, (#_native_bank)
	ld	(#0x2000), a
	ret
