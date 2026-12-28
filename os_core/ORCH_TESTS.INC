; =============================================================================
; FASM_PLUS OS Core — ORCH_TESTS.INC
; End-to-end orchestration tests: portable words, untrusted bytecode faults,
; replaceable console capabilities, Cordis dependencies, and scoped rollback.
; =============================================================================

if ~ definite FP_ORCH_TESTS_INC
FP_ORCH_TESTS_INC = 1

if ~ definite FP_KERNEL_TEST_INC
	err 'ORCH_TESTS.INC requires KERNEL_TEST and the orchestration backend first'
end if

ORCH_TEST_FIBER_PROVIDER = 6
ORCH_TEST_FIBER_CONSUMER = 7
ORCH_TEST_FIBER_EFFECT = 5
ORCH_TEST_KEY = 0x6001
ORCH_TEST_VALUE = 0x60

; A composed arithmetic word: 19 23 leaf-add -> 42, then prove empty stack.
ORCH_WORD fp$orch_test_add_word, 2, 1, STATE_STACK
	O_ADD
	O_ASSERT_DEPTH 1
	O_HALT
ORCH_END fp$orch_test_add_word

ORCH_WORD fp$orch_test_composed_word, 0, 0, STATE_STACK
	O_LIT 19
	O_LIT 23
	O_CALL fp$orch_test_add_word
	O_LIT 42
	O_ASSERT_EQ
	O_ASSERT_DEPTH 0
	O_HALT
ORCH_END fp$orch_test_composed_word

ORCH_WORD fp$orch_test_emit_word, 0, 0, STATE_STACK or STATE_CONSOLE
	O_LIT 'O'
	O_CONSOLE_CHAR
	O_LIT 'K'
	O_CONSOLE_CHAR
	O_ASSERT_DEPTH 0
	O_HALT
ORCH_END fp$orch_test_emit_word

; Dependency-aware composition expressed entirely in portable bytecode.
ORCH_WORD fp$orch_test_cordis_word, 0, 0, STATE_STACK or STATE_CORDIS
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_LIT ORCH_TEST_KEY
	O_LIT ORCH_TEST_VALUE
	O_FIBER_PROVIDE
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_FIBER_LOAD
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_LIT ORCH_TEST_KEY
	O_FIBER_DECLARE
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_FIBER_LOAD
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_FIBER_STATE
	O_LIT FIBER_ACTIVE
	O_ASSERT_EQ
	O_LIT ORCH_TEST_KEY
	O_COEFFECT_LOOKUP
	O_LIT ORCH_TEST_VALUE
	O_ASSERT_EQ
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_FIBER_UNLOAD
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_FIBER_UNLOAD
	O_ASSERT_DEPTH 0
	O_HALT
ORCH_END fp$orch_test_cordis_word

; Commit effect 1, then roll back 2 and 3 in strict LIFO order. The caller
; verifies the committed effect survives until the fiber is explicitly unloaded.
ORCH_WORD fp$orch_test_scope_word, 0, 0, STATE_STACK or STATE_CORDIS
	O_LIT ORCH_TEST_FIBER_EFFECT
	O_EFFECT_BEGIN
	O_LIT ORCH_TEST_FIBER_EFFECT
	O_LIT fp$orch_test_inverse
	O_LIT 1
	O_EFFECT_RECORD
	O_EFFECT_COMMIT
	O_LIT ORCH_TEST_FIBER_EFFECT
	O_EFFECT_BEGIN
	O_LIT ORCH_TEST_FIBER_EFFECT
	O_LIT fp$orch_test_inverse
	O_LIT 2
	O_EFFECT_RECORD
	O_LIT ORCH_TEST_FIBER_EFFECT
	O_LIT fp$orch_test_inverse
	O_LIT 3
	O_EFFECT_RECORD
	O_EFFECT_ROLLBACK
	O_ASSERT_DEPTH 0
	O_HALT
ORCH_END fp$orch_test_scope_word

; A transaction mutates declarations, provisions, activation, and effects.
; Rollback must restore the complete entry snapshot, not just the effect stack.
ORCH_WORD fp$orch_test_transaction_word, 0, 0, STATE_STACK or STATE_CORDIS
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_EFFECT_BEGIN
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_LIT ORCH_TEST_KEY
	O_LIT ORCH_TEST_VALUE + 1
	O_FIBER_PROVIDE
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_FIBER_LOAD
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_LIT ORCH_TEST_KEY
	O_LIT ORCH_TEST_VALUE + 2
	O_FIBER_PROVIDE
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_LIT ORCH_TEST_KEY
	O_FIBER_DECLARE
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_FIBER_LOAD
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_LIT fp$orch_test_inverse
	O_LIT 4
	O_EFFECT_RECORD
	O_EFFECT_ROLLBACK
	O_LIT ORCH_TEST_KEY
	O_COEFFECT_LOOKUP
	O_LIT ORCH_TEST_VALUE + 1
	O_ASSERT_EQ
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_FIBER_STATE
	O_LIT FIBER_ACTIVE
	O_ASSERT_EQ
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_FIBER_STATE
	O_LIT FIBER_INACTIVE
	O_ASSERT_EQ
	O_LIT ORCH_TEST_FIBER_CONSUMER
	O_FIBER_UNLOAD
	O_LIT ORCH_TEST_FIBER_PROVIDER
	O_FIBER_UNLOAD
	O_HALT
ORCH_END fp$orch_test_transaction_word

; Deliberately malformed/foreign streams bypass authoring macros. The runtime
; must reject them without writing outside the explicit context.
fp$orch_bad_underflow:
	dq 16, 0, 0, STATE_STACK
	dq OP_DROP, OP_HALT
fp$orch_bad_effect:
	dq 8, 0, 1, STATE_STACK
	dq OP_HALT
fp$orch_bad_opcode:
	dq 8, 0, 0, STATE_STACK
	dq 0xFF
fp$orch_bad_state_effect:
	dq 32, 0, 0, STATE_STACK
	dq OP_LITERAL, 'X', OP_CONSOLE_CHAR, OP_HALT
fp$orch_bad_recursive:
	dq 16, 0, 0, STATE_STACK
	dq OP_CALL, fp$orch_bad_recursive
fp$orch_missing_immediate:
	dq 8, 0, 1, STATE_STACK
	dq OP_LITERAL
fp$orch_missing_console:
	dq 32, 0, 0, STATE_STACK or STATE_CONSOLE
	dq OP_LITERAL, 'X', OP_CONSOLE_CHAR, OP_HALT
fp$orch_bad_descriptor:
	dq 0, 0, 0, STATE_STACK
	dq OP_HALT
fp$orch_bad_callee:
	dq 16, 0, 0, STATE_STACK
	dq OP_DROP, OP_HALT
fp$orch_floor_caller:
	dq 40, 0, 0, STATE_STACK
	dq OP_LITERAL, 0x51A, OP_CALL, fp$orch_bad_callee, OP_HALT
ORCH_WORD fp$orch_backend_error_word, 0, 0, STATE_STACK or STATE_CORDIS
	O_LIT CORDIS_MAX_FIBERS
	O_LIT ORCH_TEST_KEY
	O_FIBER_DECLARE
	O_HALT
ORCH_END fp$orch_backend_error_word

; Test console sink: context points to {count, bytes[16]}.
align 16
fp$orch_test_console_write:
	mov	rax, [rdi]
	cmp	rax, 16
	jae	.full
	mov	[rdi + rax + 8], sil
	inc	qword [rdi]
	xor	eax, eax
	ret
      .full:
	mov	rax, E_OUT_OF_MEMORY
	ret

; Effect inverse: append its context tag to a trace for exact LIFO assertions.
align 16
fp$orch_test_inverse:
	mov	rax, rsp
	and	eax, 15
	cmp	eax, 8
	je	.aligned
	mov	qword [fp$orch_inverse_alignment_error], 1
      .aligned:
	mov	rax, [fp$orch_inverse_count]
	cmp	rax, 4
	jae	.done
	mov	[fp$orch_inverse_trace + rax*8], rdi
	inc	qword [fp$orch_inverse_count]
      .done:
	; Deliberately destroy caller-saved state: the rollback walker must not
	; depend on an inverse preserving its current effect pointer or link.
	mov	rax, 0x1111111111111111
	mov	rcx, 0x2222222222222222
	mov	rdx, 0x3333333333333333
	mov	rsi, 0x4444444444444444
	mov	rdi, 0x5555555555555555
	mov	r8,  0x6666666666666666
	mov	r9,  0x7777777777777777
	mov	r10, 0x8888888888888888
	mov	r11, 0x9999999999999999
	ret

; rdi = word, rsi = expected negative fault. Reset, run, and check both the
; return value and persistent fault record. OUT rax=0 pass, 1 fail.
align 16
fp$orch_expect_fault:
	push	rbx
	push	r12
	mov	rbx, rsi
	mov	r12, rdi
	mov	rdi, fp$orch_context
	xor	rsi, rsi
	call	fp$orch_init
	mov	rdi, fp$orch_context
	mov	rsi, r12
	call	fp$orch_run
	cmp	rax, rbx
	jne	.fail
	cmp	qword [fp$orch_context + orch_context.fault_code], rbx
	je	.matched
	mov	rdi, fp$orch_context
	call	fp$orch_report_fault
	jmp	.fail
      .matched:
	xor	eax, eax
	pop	r12
	pop	rbx
	ret
      .fail:
	mov	eax, 1
	pop	r12
	pop	rbx
	ret

align 16
fp$test_orch_words:
	mov	qword [fp$orch_capture], 0
	mov	rax, fp$orch_capture
	mov	qword [fp$orch_test_console + orch_console.context], rax
	mov	rax, fp$orch_test_console_write
	mov	qword [fp$orch_test_console + orch_console.write], rax
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_console
	call	fp$orch_init
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_composed_word
	call	fp$orch_run
	test	rax, rax
	jz	.composed_ok
	mov	rdi, fp$orch_context
	call	fp$orch_report_fault
	jmp	.fail
      .composed_ok:
	; Reinitialize the same explicit context for an independent console run.
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_console
	call	fp$orch_init
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_emit_word
	call	fp$orch_run
	test	rax, rax
	jz	.emit_ok
	mov	rdi, fp$orch_context
	call	fp$orch_report_fault
	jmp	.fail
      .emit_ok:
	; A top-level invocation may consume declared inputs from a preloaded
	; explicit context; its activation floor is established after validation.
	mov	rdi, fp$orch_context
	xor	rsi, rsi
	call	fp$orch_init
	mov	qword [fp$orch_context + orch_context.data], 19
	mov	qword [fp$orch_context + orch_context.data + 8], 23
	mov	qword [fp$orch_context + orch_context.data_depth], 2
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_add_word
	call	fp$orch_run
	test	rax, rax
	jz	.preload_ok
	mov	rdi, fp$orch_context
	call	fp$orch_report_fault
	jmp	.fail
      .preload_ok:
	cmp	qword [fp$orch_context + orch_context.data], 42
	jne	.fail
	cmp	qword [fp$orch_context + orch_context.data_depth], 1
	jne	.fail
	cmp	qword [fp$orch_capture], 2
	jne	.fail
	cmp	byte [fp$orch_capture + 8], 'O'
	jne	.fail
	cmp	byte [fp$orch_capture + 9], 'K'
	jne	.fail
	xor	eax, eax
	ret
      .fail:
	mov	eax, 1
	ret

align 16
fp$test_orch_faults:
	mov	rdi, fp$orch_bad_underflow
	mov	rsi, ORCH_STACK_UNDERFLOW
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	cmp	qword [fp$orch_context + orch_context.fault_opcode], OP_DROP
	je	.opcode_ok
	mov	rdi, fp$orch_context
	call	fp$orch_report_fault
	jmp	.fail
      .opcode_ok:
	mov	rdi, fp$orch_bad_effect
	mov	rsi, ORCH_STACK_EFFECT
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_bad_opcode
	mov	rsi, ORCH_OPCODE
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_bad_state_effect
	mov	rsi, ORCH_WORD_CONTRACT
	call	fp$orch_expect_fault
	test	rax, rax
	jz	.state_fault_ok
	mov	rdi, fp$orch_context
	call	fp$orch_report_fault
	jmp	.fail
      .state_fault_ok:
	mov	rdi, fp$orch_bad_recursive
	mov	rsi, ORCH_CALL_DEPTH
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_missing_immediate
	mov	rsi, ORCH_CODE_BOUNDS
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_missing_console
	mov	rsi, ORCH_CAPABILITY
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	; An invalid fiber id proves that backend negative status is not translated
	; into a generic VM error or mistaken for a successful instruction.
	mov	rdi, fp$orch_backend_error_word
	mov	rsi, E_OUT_OF_RANGE
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_bad_descriptor
	mov	rsi, ORCH_WORD_CONTRACT
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_bad_callee
	mov	rsi, ORCH_STACK_UNDERFLOW
	call	fp$orch_expect_fault
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_context
	xor	rsi, rsi
	call	fp$orch_init
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_floor_caller
	call	fp$orch_run
	cmp	rax, ORCH_STACK_UNDERFLOW
	jne	.fail
	cmp	qword [fp$orch_context + orch_context.data], 0x51A
	jne	.fail
	xor	eax, eax
	ret
      .fail:
	mov	eax, 1
	ret

align 16
fp$test_orch_cordis:
	call	fp$cordis_init
	mov	rdi, fp$orch_context
	xor	rsi, rsi
	call	fp$orch_init
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_cordis_word
	call	fp$orch_run
	test	rax, rax
	jnz	.fail
	mov	rdi, ORCH_TEST_FIBER_PROVIDER
	call	fp$fiber_state
	cmp	rax, FIBER_INACTIVE
	jne	.fail
	mov	rdi, ORCH_TEST_KEY
	call	fp$coeffect_lookup
	cmp	rax, CORDIS_NIL
	jne	.fail
	xor	eax, eax
	ret
      .fail:
	mov	eax, 1
	ret

align 16
fp$test_orch_rollback:
	call	fp$cordis_init
	mov	qword [fp$orch_inverse_count], 0
	mov	qword [fp$orch_inverse_alignment_error], 0
	mov	rdi, fp$orch_context
	xor	rsi, rsi
	call	fp$orch_init
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_scope_word
	call	fp$orch_run
	test	rax, rax
	jnz	.fail
	cmp	qword [fp$orch_inverse_count], 2
	jne	.fail
	cmp	qword [fp$orch_inverse_trace], 3
	jne	.fail
	cmp	qword [fp$orch_inverse_trace + 8], 2
	jne	.fail
	; The pre-scope effect was not rolled back; unload must now revert it.
	mov	rdi, ORCH_TEST_FIBER_EFFECT
	call	fp$fiber_unload
	test	rax, rax
	jnz	.fail
	cmp	qword [fp$orch_inverse_count], 3
	jne	.fail
	cmp	qword [fp$orch_inverse_trace + 16], 1
	jne	.fail
	cmp	qword [fp$cordis_scope_fiber], CORDIS_NIL
	jne	.fail
	cmp	qword [fp$orch_inverse_alignment_error], 0
	jne	.fail
      .alignment_ok:
	xor	eax, eax
	ret
      .fail:
	mov	eax, 1
	ret

fp$name_orch_words db 'orch_words_and_console', 0
fp$name_orch_faults db 'orch_deterministic_faults', 0
fp$name_orch_cordis db 'orch_cordis_dependencies', 0
align 16
fp$test_orch_transaction:
	call	fp$cordis_init
	mov	qword [fp$orch_inverse_count], 0
	; Establish committed provider state and a committed consumer dependency.
	mov	rdi, ORCH_TEST_FIBER_PROVIDER
	mov	rsi, ORCH_TEST_KEY
	mov	rdx, ORCH_TEST_VALUE + 1
	call	fp$coeffect_provide
	test	rax, rax
	jnz	.fail
	mov	rdi, ORCH_TEST_FIBER_PROVIDER
	call	fp$fiber_load
	test	rax, rax
	jnz	.fail
	mov	rdi, ORCH_TEST_FIBER_CONSUMER
	mov	rsi, ORCH_TEST_KEY
	call	fp$coeffect_declare
	test	rax, rax
	jnz	.fail
	mov	rdi, ORCH_TEST_FIBER_PROVIDER
	call	fp$effect_begin
	test	rax, rax
	jnz	.fail
	; Scoped unload would invalidate the saved effect mark; it must fail and
	; leave the provider active and the scope owned by the same fiber.
	mov	rdi, ORCH_TEST_FIBER_PROVIDER
	call	fp$fiber_unload
	cmp	rax, E_BAD_STATE
	jne	.fail
	mov	rdi, ORCH_TEST_FIBER_PROVIDER
	call	fp$fiber_state
	cmp	rax, FIBER_ACTIVE
	jne	.fail
	; Roll back the now-empty scope to retain a clean owner for the VM test.
	call	fp$effect_rollback
	test	rax, rax
	jnz	.fail
	mov	rdi, fp$orch_context
	xor	rsi, rsi
	call	fp$orch_init
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_test_transaction_word
	call	fp$orch_run
	test	rax, rax
	jnz	.fail
	cmp	qword [fp$orch_inverse_count], 1
	jne	.fail
	cmp	qword [fp$orch_inverse_trace], 4
	jne	.fail
	xor	eax, eax
	ret
      .fail:
	mov	eax, 1
	ret

fp$name_orch_rollback db 'orch_scoped_lifo_rollback', 0
fp$name_orch_transaction db 'orch_transaction_restore', 0

align 8
fp$orch_capture dq 0
	rb 16
fp$orch_test_console rb ORCH_CONSOLE_SIZE
fp$orch_inverse_count dq 0
fp$orch_inverse_alignment_error dq 0
fp$orch_inverse_trace rq 4

end if ; FP_ORCH_TESTS_INC
