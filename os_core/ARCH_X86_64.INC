; =============================================================================
; FASM_PLUS OS Core — ARCH_X86_64.INC
; Replaceable capability bindings for the portable orchestration layer.
;
; This is the only orchestration-facing file that names the x86-64 UART. The
; bytecode and VM do not import port I/O. A platform supplies an orch_console
; vtable and Cordis entry points; boot protocols and descriptor tables remain
; in their existing architecture files.
; =============================================================================

if ~ definite FP_ARCH_X86_64_INC
FP_ARCH_X86_64_INC = 1

if ~ definite FP_ORCH_VM_INC
	err 'ARCH_X86_64.INC requires the orchestration VM and CORDIS first'
end if

; =============================================================================
; fp$uart_console_write — orch_console.write implementation.
;   CONTRACT
;     IN        : rdi = backend context (unused), rsi = byte
;     OUT       : rax = 0; the byte was accepted by the polling UART
;     CLOBBERS  : rax, rdx, flags
;     PRESERVES : all nonvolatile registers
; =============================================================================
align 16
fp$uart_console_write:
	mov	rdi, rsi
	call	fp$serial_putchar
	xor	eax, eax
	ret

; =============================================================================
; fp$orch_backend_init / fp$orch_backend_boot
; Bind one explicit execution context to the COM1 backend. The boot banner is
; itself a portable word, so reaching the existing banner proves parsing,
; execution, stack effects, and capability dispatch end to end.
; =============================================================================
align 16
fp$orch_backend_init:
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_console
	call	fp$orch_init
	mov	qword [fp$orch_console + orch_console.context], 0
	mov	rax, fp$uart_console_write
	mov	qword [fp$orch_console + orch_console.write], rax
	xor	eax, eax
	ret

align 16
fp$orch_backend_boot:
	call	fp$orch_backend_init
	mov	rdi, fp$orch_context
	mov	rsi, fp$orch_boot_banner_word
	call	fp$orch_run
	mov	[fp$orch_boot_result], rax
	test	rax, rax
	jz	.done
	mov	rdi, fp$orch_context
	call	fp$orch_report_fault
      .done:
	mov	rax, [fp$orch_boot_result]
	ret

ORCH_WORD fp$orch_boot_banner_word, 0, 0, STATE_STACK or STATE_CONSOLE
	O_LIT fp$kernel_boot_ok
	O_CONSOLE_ZSTRING
	O_HALT
ORCH_END fp$orch_boot_banner_word

align 8
fp$orch_boot_result dq 0

end if ; FP_ARCH_X86_64_INC
