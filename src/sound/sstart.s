	.long	0xFE00, entry
	.rept	62
	.long	oops
	.endr
entry:	move.w	#0x2700,%sr
	lea	0xFE00,%sp
	jsr	start
oops:	bra	oops
