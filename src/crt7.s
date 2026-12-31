	.section .start,"ax"
	.global _start
_start:
	mov	#0xF0,r0
	extu.b	r0,r0
	ldc	r0,sr		! interrupts off
	mov.l	stk,r15
	mov.l	bs,r1
	mov.l	be,r2
	mov	#0,r0
1:	cmp/hs	r2,r1
	bt	2f
	mov.l	r0,@r1
	bra	1b
	add	#4,r1
2:	mov.l	mn,r1
	jmp	@r1
	nop
	.align 2
stk:	.long 0x060FFF00
bs:	.long __bss_start
be:	.long __bss_end
mn:	.long _main
! void swap_stack(u32 *save, u32 *load): the two arcade programs take turns on one SH-2
	.text
	.global _swap_stack
	.align 2
_swap_stack:
	mov.l	r8,@-r15
	mov.l	r9,@-r15
	mov.l	r10,@-r15
	mov.l	r11,@-r15
	mov.l	r12,@-r15
	mov.l	r13,@-r15
	mov.l	r14,@-r15
	sts.l	pr,@-r15
	sts.l	mach,@-r15
	sts.l	macl,@-r15
	mov.l	r15,@r4
	mov.l	@r5,r15
	lds.l	@r15+,macl
	lds.l	@r15+,mach
	lds.l	@r15+,pr
	mov.l	@r15+,r14
	mov.l	@r15+,r13
	mov.l	@r15+,r12
	mov.l	@r15+,r11
	mov.l	@r15+,r10
	mov.l	@r15+,r9
	rts
	mov.l	@r15+,r8

! the second SH-2 comes in here
	.global _slave_start
	.align 2
_slave_start:
	mov	#0xF0,r0
	extu.b	r0,r0
	ldc	r0,sr
	mov.l	sst,r15
	mov.l	smn,r1
	jmp	@r1
	nop
	.align 2
sst:	.long _sub_stack+16384
smn:	.long _slave_main

! anything the processor objects to comes here and is shown on the screen
	.global _nmi_entry, _exc_entry, _wdt_entry, _set_vbr
	.align 2
_exc_entry:
	mov.l	@r15,r4
	mov	r15,r6
	mov.l	excf,r0
	jmp	@r0
	sts	pr,r5
_nmi_entry:
	mov.l	r0,@-r15
	mov.l	r1,@-r15
	mov.l	r2,@-r15
	mov.l	r3,@-r15
	mov.l	r4,@-r15
	mov.l	r5,@-r15
	mov.l	r6,@-r15
	mov.l	r7,@-r15
	sts.l	pr,@-r15
	sts.l	mach,@-r15
	sts.l	macl,@-r15
	mov.l	nmif,r0
	jsr	@r0
	nop
	lds.l	@r15+,macl
	lds.l	@r15+,mach
	lds.l	@r15+,pr
	mov.l	@r15+,r7
	mov.l	@r15+,r6
	mov.l	@r15+,r5
	mov.l	@r15+,r4
	mov.l	@r15+,r3
	mov.l	@r15+,r2
	mov.l	@r15+,r1
	mov.l	@r15+,r0
	rte
	nop
_wdt_entry:
	mov.l	r0,@-r15
	mov.l	r1,@-r15
	mov.l	r2,@-r15
	mov.l	r3,@-r15
	mov.l	r4,@-r15
	mov.l	r5,@-r15
	mov.l	r6,@-r15
	mov.l	r7,@-r15
	sts.l	pr,@-r15
	sts.l	mach,@-r15
	sts.l	macl,@-r15
	mov.l	@(44,r15),r4
	mov.l	wdtf,r0
	jsr	@r0
	sts	pr,r5
	lds.l	@r15+,macl
	lds.l	@r15+,mach
	lds.l	@r15+,pr
	mov.l	@r15+,r7
	mov.l	@r15+,r6
	mov.l	@r15+,r5
	mov.l	@r15+,r4
	mov.l	@r15+,r3
	mov.l	@r15+,r2
	mov.l	@r15+,r1
	mov.l	@r15+,r0
	rte
	nop
_set_vbr:
	ldc	r4,vbr
	mov	#0xE0,r0
	extu.b	r0,r0
	ldc	r0,sr
	rts
	nop
	.align 2
excf:	.long _exc_c
wdtf:	.long _wdt_c
nmif:	.long _nmi_c

	.global _vbin_entry
	.align 2
_vbin_entry:
	mov.l	r0,@-r15
	mov.l	r1,@-r15
	mov.l	r2,@-r15
	mov.l	r3,@-r15
	mov.l	r4,@-r15
	mov.l	r5,@-r15
	mov.l	r6,@-r15
	mov.l	r7,@-r15
	sts.l	pr,@-r15
	sts.l	mach,@-r15
	sts.l	macl,@-r15
	mov.l	vbin_entry_f,r0
	jsr	@r0
	nop
	lds.l	@r15+,macl
	lds.l	@r15+,mach
	lds.l	@r15+,pr
	mov.l	@r15+,r7
	mov.l	@r15+,r6
	mov.l	@r15+,r5
	mov.l	@r15+,r4
	mov.l	@r15+,r3
	mov.l	@r15+,r2
	mov.l	@r15+,r1
	mov.l	@r15+,r0
	rte
	nop
	.align 2
vbin_entry_f:	.long _vbin_c
	.global _vbout_entry
	.align 2
_vbout_entry:
	mov.l	r0,@-r15
	mov.l	r1,@-r15
	mov.l	r2,@-r15
	mov.l	r3,@-r15
	mov.l	r4,@-r15
	mov.l	r5,@-r15
	mov.l	r6,@-r15
	mov.l	r7,@-r15
	sts.l	pr,@-r15
	sts.l	mach,@-r15
	sts.l	macl,@-r15
	mov.l	vbout_entry_f,r0
	jsr	@r0
	nop
	lds.l	@r15+,macl
	lds.l	@r15+,mach
	lds.l	@r15+,pr
	mov.l	@r15+,r7
	mov.l	@r15+,r6
	mov.l	@r15+,r5
	mov.l	@r15+,r4
	mov.l	@r15+,r3
	mov.l	@r15+,r2
	mov.l	@r15+,r1
	mov.l	@r15+,r0
	rte
	nop
	.align 2
vbout_entry_f:	.long _vbout_c
	.global _exc_sub
	.align 4
_exc_sub:                   ! same for the second SH-2: leave the details where the first one looks
	.macro	kind n
	mov.l	r0,@-r15
	bra	2f
	mov	#\n,r0
	nop
	.endm
	kind 4
	kind 6
	kind 9
	kind 10
	kind 11
	kind 99
2:	mov.l	r1,@-r15
	mov.l	fltp,r1
	mov.l	r0,@(12,r1)
	mov.l	r9,@(16,r1)
	mov.l	r10,@(20,r1)
	mov.l	r11,@(24,r1)
	mov.l	r12,@(28,r1)
	mov.l	r8,@(32,r1)
	mov.l	r15,@(36,r1)
	mov.l	@r15,r0
	mov.l	r0,@(8,r1)
	sts	pr,r0
	mov.l	r0,@(4,r1)
	mov.l	@(8,r15),r0
	mov.l	r0,@r1
1:	bra	1b
	nop
	.align 2
fltp:	.long	0x20000000+_fault

	.text
	.global _go_fresh
	.align 2
_go_fresh:
	jmp	@r5
	mov	r4,r15
