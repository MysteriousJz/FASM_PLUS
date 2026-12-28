; =============================================================================
; FASM_PLUS Orchestration — VM.INC
; Fixed-capacity, explicit-context execution of the portable cell bytecode.
;
; Depends on: LANGUAGE.INC, SERIAL.INC, CORDIS.INC. No allocation or VM globals.
; Emits: code and read-only dispatch/effect tables in the current section.
;
; All pointers name caller-owned readable storage; the VM cannot probe arbitrary
; addresses without a host memory-fault contract. Descriptor structure, stack
; bounds, code offsets, capabilities, and nesting are checked before use. Data
; cells are untyped 64-bit values. Backend/console negative returns become the
; sticky fault verbatim. Fault offsets identify the opcode, not its immediate.
; =============================================================================

if ~ definite FP_ORCH_VM_INC
FP_ORCH_VM_INC = 1

if ~ definite FP_ORCH_LANGUAGE_INC
  err 'VM.INC requires LANGUAGE.INC first'
end if
if ~ definite FP_SERIAL_INC
  err 'VM.INC requires SERIAL.INC first'
end if
if ~ definite FP_CORDIS_INC
  err 'VM.INC requires CORDIS.INC first'
end if

; Required state for each opcode. The CALL target supplies additional effects.
align 8
fp$orch_required_effects:
	dq 0				; HALT
	dq STATE_STACK			; LITERAL
	dq STATE_STACK			; DUP
	dq STATE_STACK			; DROP
	dq STATE_STACK			; SWAP
	dq STATE_STACK			; OVER
	dq STATE_STACK			; ADD
	dq STATE_STACK			; SUB
	dq STATE_STACK			; ASSERT_EQ
	dq STATE_STACK			; ASSERT_DEPTH
	dq STATE_STACK or STATE_CONSOLE	; CONSOLE_CHAR
	dq STATE_STACK or STATE_CONSOLE	; CONSOLE_ZSTRING
	dq STATE_STACK			; CALL
	dq STATE_STACK or STATE_CORDIS	; FIBER_DECLARE
	dq STATE_STACK or STATE_CORDIS	; FIBER_PROVIDE
	dq STATE_STACK or STATE_CORDIS	; FIBER_LOAD
	dq STATE_STACK or STATE_CORDIS	; FIBER_UNLOAD
	dq STATE_STACK or STATE_CORDIS	; FIBER_STATE
	dq STATE_STACK or STATE_CORDIS	; COEFFECT_LOOKUP
	dq STATE_STACK or STATE_CORDIS	; EFFECT_BEGIN
	dq STATE_STACK or STATE_CORDIS	; EFFECT_RECORD
	dq STATE_STACK or STATE_CORDIS	; EFFECT_COMMIT
	dq STATE_STACK or STATE_CORDIS	; EFFECT_ROLLBACK
	dq 0				; ERROR

; =============================================================================
; fp$orch_init
;   IN rdi=orch_context, rsi=orch_console; OUT rax=0. Clobbers rcx,rdx,rdi.
;   Zeroes stacks, frames, execution state, and sticky fault, then sets console.
; =============================================================================
align 16
fp$orch_init:
	mov	rdx, rdi
	xor	eax, eax
	mov	rcx, ORCH_CONTEXT_SIZE / ORCH_CELL_SIZE
	rep	stosq
	mov	[rdx + orch_context.console], rsi
	ret

; =============================================================================
; fp$orch_run
;   IN rdi=context, rsi=word descriptor; OUT rax=0 or sticky negative error.
;   PRESERVES rbx,r12-r15. Uses r12=context, r13=resume byte offset,
;   r14=data depth, r15=current opcode (ORCH_NIL during entry validation).
;   Entry and every CALL prove inputs and absolute output capacity. A normal
;   HALT proves exact depth; only top-level HALT completes the run.
; =============================================================================
align 16
fp$orch_run:
	push	rbx
	push	r12
	push	r13
	push	r14
	push	r15
	sub	rsp, 16			; call-safe scratch; keeps SysV alignment
	mov	r12, rdi
	mov	rax, [r12 + orch_context.fault_code]
	test	rax, rax
	jnz	fp$orch_run.return			; faults are sticky until fp$orch_init
	mov	rbx, rsi
	mov	r14, [r12 + orch_context.data_depth]
	mov	qword [r12 + orch_context.return_depth], 0
	mov	qword [r12 + orch_context.resume], 0
	mov	qword [r12 + orch_context.fault_offset], 0
	mov	r15, ORCH_NIL
	xor	r13d, r13d
	mov	[r12 + orch_context.stack_floor], r14
	mov	qword [r12 + orch_context.validation_floor], 0
	mov	[r12 + orch_context.entry_depth], r14
	cmp	r14, ORCH_DATA_CELLS
	ja	fp$orch_run.overflow
	call	fp$orch_run.validate_word		; rbx=descriptor, r14=available depth
	test	rax, rax
	jnz	fp$orch_run.fault
	mov	[r12 + orch_context.word], rbx
	lea	rax, [rbx + ORCH_WORD_HEADER_SIZE]
	mov	[r12 + orch_context.code], rax
	mov	rax, [rbx]
	mov	[r12 + orch_context.code_bytes], rax
	mov	[r12 + orch_context.expected_depth], rdx
	mov	rax, r14
	sub	rax, [rbx + 8]
	mov	[r12 + orch_context.stack_floor], rax

fp$orch_run.dispatch:
	mov	[r12 + orch_context.data_depth], r14
	mov	[r12 + orch_context.resume], r13
	mov	[r12 + orch_context.fault_offset], r13
	cmp	r13, [r12 + orch_context.code_bytes]
	jae	fp$orch_run.code_bounds
	mov	rax, [r12 + orch_context.code]
	mov	r15, [rax + r13]
	add	r13, ORCH_CELL_SIZE
	cmp	r15, OP_LAST
	ja	fp$orch_run.bad_opcode		; unsigned also rejects negative cells
	mov	rax, [fp$orch_required_effects + r15*8]
	test	rax, rax
	jz	fp$orch_run.authorized
	mov	rdx, [r12 + orch_context.word]
	mov	rdx, [rdx + 24]
	mov	rcx, rdx
	and	rdx, rax
	cmp	rdx, rax
	jne	fp$orch_run.word_contract_effect
fp$orch_run.authorized:
	jmp	qword [fp$orch_handlers + r15*8]

; Validate rbx=descriptor against r14=current depth. On success rdx=expected
; absolute depth; on failure rax=ORCH_* and rdx=fault argument. No state changes.
fp$orch_run.validate_word:
	test	rbx, rbx
	jz	.word_contract
	mov	rax, [rbx]
	test	rax, rax
	jz	.word_contract
	test	rax, ORCH_CELL_SIZE-1
	jnz	.word_contract
	mov	rdx, [rbx + 8]
	cmp	rdx, ORCH_DATA_CELLS
	ja	.word_contract
	mov	rcx, r14
	sub	rcx, [r12 + orch_context.validation_floor]
	cmp	rcx, rdx
	jb	.underflow
	mov	rdx, [rbx + 16]
	cmp	rdx, ORCH_DATA_CELLS
	ja	.word_contract
	mov	rdx, r14
	sub	rdx, [rbx + 8]
	add	rdx, [rbx + 16]
	jc	.overflow
	cmp	rdx, ORCH_DATA_CELLS
	ja	.overflow
	xor	eax, eax
	ret
      .word_contract:
	mov	rax, ORCH_WORD_CONTRACT
	xor	edx, edx
	ret
      .underflow:
	mov	rax, ORCH_STACK_UNDERFLOW
	mov	rdx, rcx
	ret
      .overflow:
	mov	rax, ORCH_STACK_OVERFLOW
	mov	rdx, r14
	ret

; Fetch one immediate cell after the already-fetched opcode. On truncation,
; discard this helper's return address and enter the VM fault path directly;
; returning with the remaining byte count in RAX would execute data as an
; address instead of containing the malformed stream.
fp$orch_run.require_immediate:
	mov	rax, [r12 + orch_context.code_bytes]
	sub	rax, r13
	cmp	rax, ORCH_CELL_SIZE
	jae	.have_cell
	add	rsp, ORCH_CELL_SIZE
	jmp	fp$orch_run.code_bounds
      .have_cell:
	mov	rax, [r12 + orch_context.code]
	mov	rax, [rax + r13]
	add	r13, ORCH_CELL_SIZE
	ret

; Standard successful instruction edge: publish the complete explicit state.
fp$orch_run.next:
	mov	[r12 + orch_context.data_depth], r14
	mov	[r12 + orch_context.resume], r13
	jmp	fp$orch_run.dispatch

fp$orch_run.op_halt:
	cmp	r14, [r12 + orch_context.expected_depth]
	jne	fp$orch_run.stack_effect
	mov	rax, [r12 + orch_context.return_depth]
	test	rax, rax
	jz	fp$orch_run.success
	dec	rax
	mov	[r12 + orch_context.return_depth], rax
	imul	rax, ORCH_RETURN_FRAME_SIZE
	lea	rdx, [r12 + orch_context.return]
	add	rdx, rax
	mov	rax, [rdx + orch_return_frame.word]
	mov	[r12 + orch_context.word], rax
	mov	rax, [rdx + orch_return_frame.code]
	mov	[r12 + orch_context.code], rax
	mov	rax, [rdx + orch_return_frame.code_bytes]
	mov	[r12 + orch_context.code_bytes], rax
	mov	r13, [rdx + orch_return_frame.resume]
	mov	rax, [rdx + orch_return_frame.expected_depth]
	mov	[r12 + orch_context.expected_depth], rax
	mov	rax, [rdx + orch_return_frame.stack_floor]
	mov	[r12 + orch_context.stack_floor], rax
	jmp	fp$orch_run.next

fp$orch_run.op_literal:
	call	fp$orch_run.require_immediate
	cmp	r14, ORCH_DATA_CELLS
	jae	fp$orch_run.overflow
	mov	[r12 + r14*8 + orch_context.data], rax
	inc	r14
	jmp	fp$orch_run.next

fp$orch_run.op_dup:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	cmp	r14, ORCH_DATA_CELLS
	jae	fp$orch_run.overflow
	mov	rax, [r12 + r14*8 + orch_context.data - 8]
	mov	[r12 + r14*8 + orch_context.data], rax
	inc	r14
	jmp	fp$orch_run.next

fp$orch_run.op_drop:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	dec	r14
	jmp	fp$orch_run.next

fp$orch_run.op_swap:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 2
	cmp	r14, rax
	jb	fp$orch_run.underflow
	mov	rax, [r12 + r14*8 + orch_context.data - 8]
	mov	rdx, [r12 + r14*8 + orch_context.data - 16]
	mov	[r12 + r14*8 + orch_context.data - 8], rdx
	mov	[r12 + r14*8 + orch_context.data - 16], rax
	jmp	fp$orch_run.next

fp$orch_run.op_over:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 2
	cmp	r14, rax
	jb	fp$orch_run.underflow
	cmp	r14, ORCH_DATA_CELLS
	jae	fp$orch_run.overflow
	mov	rax, [r12 + r14*8 + orch_context.data - 16]
	mov	[r12 + r14*8 + orch_context.data], rax
	inc	r14
	jmp	fp$orch_run.next

fp$orch_run.op_add:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 2
	cmp	r14, rax
	jb	fp$orch_run.underflow
	mov	rax, [r12 + r14*8 + orch_context.data - 8]
	add	[r12 + r14*8 + orch_context.data - 16], rax
	dec	r14
	jmp	fp$orch_run.next

fp$orch_run.op_sub:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 2
	cmp	r14, rax
	jb	fp$orch_run.underflow
	mov	rax, [r12 + r14*8 + orch_context.data - 8]
	sub	[r12 + r14*8 + orch_context.data - 16], rax
	dec	r14
	jmp	fp$orch_run.next

fp$orch_run.op_assert_eq:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 2
	cmp	r14, rax
	jb	fp$orch_run.underflow
	mov	rax, [r12 + r14*8 + orch_context.data - 8]
	mov	rdx, [r12 + r14*8 + orch_context.data - 16]
	sub	r14, 2
	cmp	rdx, rax
	jne	fp$orch_run.assert
	jmp	fp$orch_run.next

fp$orch_run.op_assert_depth:
	call	fp$orch_run.require_immediate
	cmp	r14, rax
	jne	fp$orch_run.assert
	jmp	fp$orch_run.next

; Console callbacks obey SysV and write(console.context, byte). The vtable is
; mandatory only for console opcodes; all other words may use a null console.
; As with immediate fetching, failure unwinds this helper before faulting.
fp$orch_run.validate_console:
	mov	rbx, [r12 + orch_context.console]
	test	rbx, rbx
	jz	.missing
	cmp	qword [rbx + orch_console.write], 0
	jne	.present
      .missing:
	add	rsp, ORCH_CELL_SIZE
	jmp	fp$orch_run.capability_null
      .present:
	ret

fp$orch_run.op_console_char:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	call	fp$orch_run.validate_console
	mov	rsi, [r12 + r14*8 + orch_context.data - 8]
	dec	r14
	mov	rdi, [rbx + orch_console.context]
	call	[rbx + orch_console.write]
	test	rax, rax
	js	fp$orch_run.backend
	jmp	fp$orch_run.next

fp$orch_run.op_console_zstring:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	call	fp$orch_run.validate_console
	mov	rbx, [r12 + r14*8 + orch_context.data - 8]
	dec	r14
	mov	qword [rsp], 0		; byte count survives callback calls
fp$orch_run.zstring_loop:
	cmp	qword [rsp], ORCH_CONSOLE_ZSTRING_MAX
	jae	fp$orch_run.string_limit
	mov	rax, [rsp]
	movzx	esi, byte [rbx + rax]
	test	rsi, rsi
	jz	fp$orch_run.next
	mov	rdi, [r12 + orch_context.console]
	mov	rdi, [rdi + orch_console.context]
	mov	[rsp + 8], rsi		; callbacks may clobber every argument register
	mov	rax, [r12 + orch_context.console]
	call	[rax + orch_console.write]
	test	rax, rax
	js	fp$orch_run.backend
	inc	qword [rsp]
	jmp	fp$orch_run.zstring_loop

fp$orch_run.op_call:
	call	fp$orch_run.require_immediate
	mov	rbx, rax
	mov	rax, [r12 + orch_context.stack_floor]
	mov	[r12 + orch_context.validation_floor], rax
	call	fp$orch_run.validate_word
	test	rax, rax
	jnz	fp$orch_run.fault
	; A caller must cover every effect in the complete callee call tree.
	mov	rax, [r12 + orch_context.word]
	mov	rax, [rax + 24]
	mov	rcx, [rbx + 24]
	mov	rdx, rax
	and	rdx, rcx
	cmp	rdx, rcx
	jne	fp$orch_run.word_contract_mask
	mov	rax, [r12 + orch_context.return_depth]
	cmp	rax, ORCH_MAX_NESTING
	jae	fp$orch_run.call_depth
	lea	rcx, [rax + 1]
	imul	rax, ORCH_RETURN_FRAME_SIZE
	lea	rdx, [r12 + orch_context.return]
	add	rdx, rax
	mov	rax, [r12 + orch_context.word]
	mov	[rdx + orch_return_frame.word], rax
	mov	rax, [r12 + orch_context.code]
	mov	[rdx + orch_return_frame.code], rax
	mov	rax, [r12 + orch_context.code_bytes]
	mov	[rdx + orch_return_frame.code_bytes], rax
	mov	[rdx + orch_return_frame.resume], r13
	mov	rax, [r12 + orch_context.expected_depth]
	mov	[rdx + orch_return_frame.expected_depth], rax
	mov	rax, [r12 + orch_context.stack_floor]
	mov	[rdx + orch_return_frame.stack_floor], rax
	mov	[r12 + orch_context.return_depth], rcx
	mov	[r12 + orch_context.word], rbx
	lea	rax, [rbx + ORCH_WORD_HEADER_SIZE]
	mov	[r12 + orch_context.code], rax
	mov	rax, [rbx]
	mov	[r12 + orch_context.code_bytes], rax
	mov	rax, r14
	sub	rax, [rbx + 8]
	add	rax, [rbx + 16]
	mov	[r12 + orch_context.expected_depth], rax
	mov	rax, r14
	sub	rax, [rbx + 8]
	mov	[r12 + orch_context.stack_floor], rax
	xor	r13d, r13d
	jmp	fp$orch_run.next

; Stack order is fiber,key[,value] (fiber deepest). Inputs are consumed before
; calling the backend, so its negative status and remaining cells are visible.
fp$orch_run.op_fiber_declare:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 2
	cmp	r14, rax
	jb	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 16]
	mov	rsi, [r12 + r14*8 + orch_context.data - 8]
	sub	r14, 2
	call	fp$coeffect_declare
	jmp	fp$orch_run.backend_result

fp$orch_run.op_fiber_provide:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 3
	cmp	r14, rax
	jb	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 24]
	mov	rsi, [r12 + r14*8 + orch_context.data - 16]
	mov	rdx, [r12 + r14*8 + orch_context.data - 8]
	sub	r14, 3
	call	fp$coeffect_provide
	jmp	fp$orch_run.backend_result

fp$orch_run.op_fiber_load:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 8]
	dec	r14
	call	fp$fiber_load
	jmp	fp$orch_run.backend_result

fp$orch_run.op_fiber_unload:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 8]
	dec	r14
	call	fp$fiber_unload
	jmp	fp$orch_run.backend_result

fp$orch_run.op_fiber_state:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 8]
	call	fp$fiber_state
	mov	[r12 + r14*8 + orch_context.data - 8], rax
	jmp	fp$orch_run.next

fp$orch_run.op_coeffect_lookup:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 8]
	call	fp$coeffect_lookup
	; CORDIS_NIL is a value for lookup, not a backend execution failure.
	mov	[r12 + r14*8 + orch_context.data - 8], rax
	jmp	fp$orch_run.next

fp$orch_run.op_effect_begin:
	cmp	r14, [r12 + orch_context.stack_floor]
	jbe	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 8]
	dec	r14
	call	fp$effect_begin
	jmp	fp$orch_run.backend_result

fp$orch_run.op_effect_record:
	mov	rax, [r12 + orch_context.stack_floor]
	add	rax, 3
	cmp	r14, rax
	jb	fp$orch_run.underflow
	mov	rdi, [r12 + r14*8 + orch_context.data - 24]
	mov	rsi, [r12 + r14*8 + orch_context.data - 16]
	mov	rdx, [r12 + r14*8 + orch_context.data - 8]
	sub	r14, 3
	call	fp$effect_record
	jmp	fp$orch_run.backend_result

fp$orch_run.op_effect_commit:
	call	fp$effect_commit
	jmp	fp$orch_run.backend_result

fp$orch_run.op_effect_rollback:
	call	fp$effect_rollback
	jmp	fp$orch_run.backend_result

fp$orch_run.backend_result:
	test	rax, rax
	js	fp$orch_run.backend
	; Cordis calls may return a non-negative effect slot. That is metadata,
	; not a VM stack result: successful mutating opcodes consume exactly their
	; declared inputs and leave no implicit cell behind.
	xor	eax, eax
	jmp	fp$orch_run.next

fp$orch_run.op_error:
	call	fp$orch_run.require_immediate
	test	rax, rax
	jns	fp$orch_run.word_contract		; run results are zero or negative
	jmp	fp$orch_run.fault

; Fault entry points. rax=code, rdx=argument; r15=opcode and the dispatch-
; saved fault_offset is the opcode's byte offset. Existing cells are retained.
fp$orch_run.underflow:
	mov	rax, ORCH_STACK_UNDERFLOW
	mov	rdx, r14
	jmp	fp$orch_run.fault
fp$orch_run.overflow:
	mov	rax, ORCH_STACK_OVERFLOW
	mov	rdx, r14
	jmp	fp$orch_run.fault
fp$orch_run.stack_effect:
	mov	rax, ORCH_STACK_EFFECT
	mov	rdx, r14
	jmp	fp$orch_run.fault
fp$orch_run.bad_opcode:
	mov	rax, ORCH_OPCODE
	mov	rdx, r15
	jmp	fp$orch_run.fault
fp$orch_run.code_bounds:
	mov	rax, ORCH_CODE_BOUNDS
	mov	rdx, r13
	jmp	fp$orch_run.fault
fp$orch_run.call_depth:
	mov	rax, ORCH_CALL_DEPTH
	mov	rdx, [r12 + orch_context.return_depth]
	inc	rdx
	jmp	fp$orch_run.fault
fp$orch_run.word_contract:
	mov	rax, ORCH_WORD_CONTRACT
	jmp	fp$orch_run.fault
fp$orch_run.word_contract_effect:
	mov	rdx, rax
	mov	rax, ORCH_WORD_CONTRACT
	jmp	fp$orch_run.fault
fp$orch_run.word_contract_mask:
	mov	rdx, rcx
	mov	rax, ORCH_WORD_CONTRACT
	jmp	fp$orch_run.fault
fp$orch_run.capability_null:
	xor	edx, edx
	mov	rax, ORCH_CAPABILITY
	jmp	fp$orch_run.fault
fp$orch_run.string_limit:
	mov	rax, ORCH_STRING_LIMIT
	mov	rdx, ORCH_CONSOLE_ZSTRING_MAX
	jmp	fp$orch_run.fault
fp$orch_run.assert:
	mov	rdx, rax
	mov	rax, ORCH_ASSERT
	jmp	fp$orch_run.fault
fp$orch_run.backend:
	mov	rdx, rax
fp$orch_run.fault:
	mov	[r12 + orch_context.data_depth], r14
	mov	[r12 + orch_context.resume], r13
	mov	[r12 + orch_context.fault_code], rax
	mov	[r12 + orch_context.fault_opcode], r15
	mov	[r12 + orch_context.fault_argument], rdx
fp$orch_run.return:
	add	rsp, 16
	pop	r15
	pop	r14
	pop	r13
	pop	r12
	pop	rbx
	ret
fp$orch_run.success:
	mov	qword [r12 + orch_context.fault_code], 0
	xor	eax, eax
	jmp	fp$orch_run.return

align 8
fp$orch_handlers:
	dq fp$orch_run.op_halt, fp$orch_run.op_literal
	dq fp$orch_run.op_dup, fp$orch_run.op_drop
	dq fp$orch_run.op_swap, fp$orch_run.op_over
	dq fp$orch_run.op_add, fp$orch_run.op_sub
	dq fp$orch_run.op_assert_eq, fp$orch_run.op_assert_depth
	dq fp$orch_run.op_console_char, fp$orch_run.op_console_zstring
	dq fp$orch_run.op_call, fp$orch_run.op_fiber_declare
	dq fp$orch_run.op_fiber_provide, fp$orch_run.op_fiber_load
	dq fp$orch_run.op_fiber_unload, fp$orch_run.op_fiber_state
	dq fp$orch_run.op_coeffect_lookup, fp$orch_run.op_effect_begin
	dq fp$orch_run.op_effect_record, fp$orch_run.op_effect_commit
	dq fp$orch_run.op_effect_rollback, fp$orch_run.op_error

; =============================================================================
; Diagnostic-only serial support. Normal bytecode console output never reaches
; these routines. Include SERIAL.INC to use its character/text emitters; the
; numeric fields use its fp$serial_write_dec helper (signed, no hex).
; =============================================================================
fp$orch_serial_char:
	jmp	fp$serial_putchar

; IN rdi=NUL string. Preserves nonvolatile registers; clobbers volatile state.
fp$orch_serial_text:
	jmp	fp$serial_write

; IN rdi=signed cell. Negation intentionally leaves INT64_MIN unchanged: its
; unsigned magnitude is 2^63, exactly what the decimal helper must print.
fp$orch_serial_signed:
	test	rdi, rdi
	jns	fp$serial_write_dec
	push	rdi
	mov	edi, '-'
	call	fp$orch_serial_char
	pop	rdi
	neg	rdi
	jmp	fp$serial_write_dec

; fp$orch_report_fault(rdi=context): one deterministic line, including offsets.
; This reporter has no console-vtable involvement and does not alter the fault.
align 16
fp$orch_report_fault:
	push	rbx
	push	r12
	sub	rsp, 8
	mov	r12, rdi
	mov	rdi, .prefix
	call	fp$orch_serial_text
	mov	rdi, [r12 + orch_context.fault_code]
	call	fp$orch_serial_signed
	mov	rdi, .opcode_text
	call	fp$orch_serial_text
	mov	rdi, [r12 + orch_context.fault_opcode]
	call	fp$orch_serial_signed
	mov	rdi, .offset_text
	call	fp$orch_serial_text
	mov	rdi, [r12 + orch_context.fault_offset]
	call	fp$orch_serial_signed
	mov	rdi, .argument_text
	call	fp$orch_serial_text
	mov	rdi, [r12 + orch_context.fault_argument]
	call	fp$orch_serial_signed
	mov	edi, 10
	call	fp$orch_serial_char
	add	rsp, 8
	pop	r12
	pop	rbx
	ret
.prefix db 'ORCH FAULT ', 0
.opcode_text db ' OPCODE ', 0
.offset_text db ' AT ', 0
.argument_text db ' ARG ', 0

end if ; FP_ORCH_VM_INC
