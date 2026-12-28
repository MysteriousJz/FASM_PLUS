; =============================================================================
; FASM_PLUS Orchestration — WORDS.ASM
; Small reusable track modules. Include after LANGUAGE.INC in a data/code
; assembly context; these definitions emit data, never allocate, and call no
; architecture code directly.
;
; Forth reading:
;   sum         ( a b -- sum )       stack
;   square      ( n -- n^2 )         stack (bounded callers check domain)
;   greet       ( -- )               stack console
;   provision   ( -- )               stack cordis
;
; The example uses explicit constants rather than hidden globals. Production
; keys/fibers must be assigned by the owning composition, just as in T440.
; =============================================================================

ORCH_WORD fp$word_sum, 2, 1, STATE_STACK
	O_ADD
	O_HALT
ORCH_END fp$word_sum

ORCH_WORD fp$word_answer, 0, 1, STATE_STACK
	O_LIT 19
	O_LIT 23
	O_CALL fp$word_sum
	O_HALT
ORCH_END fp$word_answer

ORCH_WORD fp$word_greet, 0, 0, STATE_STACK or STATE_CONSOLE
	O_LIT fp$word_greeting
	O_CONSOLE_ZSTRING
	O_HALT
ORCH_END fp$word_greet

; A complete root-provider module. It is safe to inspect and reuse as bytecode;
; platform authors provide the fiber id/key/value appropriate to their target.
ORCH_WORD fp$word_provide, 3, 0, STATE_STACK or STATE_CORDIS
	O_FIBER_PROVIDE
	O_HALT
ORCH_END fp$word_provide

ORCH_WORD fp$word_require, 2, 0, STATE_STACK or STATE_CORDIS
	O_FIBER_DECLARE
	O_HALT
ORCH_END fp$word_require

ORCH_WORD fp$word_activate, 1, 0, STATE_STACK or STATE_CORDIS
	O_FIBER_LOAD
	O_HALT
ORCH_END fp$word_activate

fp$word_greeting db 'CORDIS ORCHESTRATION OK', 10, 0
