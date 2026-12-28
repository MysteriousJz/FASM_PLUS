; =============================================================================
; FASM_PLUS Orchestration — LANGUAGE.INC
; Portable bytecode and typed word contracts. No processor registers, opcodes,
; descriptor formats, or device addresses appear in this contract.
;
; A word descriptor is a four-qword header followed by unsigned 64-bit cells:
;   +0  code byte length (cells * 8)
;   +8  input stack cells
;   +16 output stack cells on the normal return path
;   +24 declared STATE_* effect mask
;   +32 first instruction cell
;
; Execution state is supplied by the caller. Words never own storage, and no
; instruction allocates memory. The implementation checks the contract at entry
; and proves the exact stack effect on every normal return. Contract failures
; and faults return a small negative code; execution never resumes after one.
; =============================================================================

if ~ definite FP_ORCH_LANGUAGE_INC
FP_ORCH_LANGUAGE_INC = 1

if ~ definite ORCH_DATA_CELLS
ORCH_DATA_CELLS = 32
end if
ORCH_WORD_HEADER_SIZE = 32
ORCH_CELL_SIZE = 8
ORCH_MAX_NESTING = 16
ORCH_CONSOLE_ZSTRING_MAX = 4096
ORCH_NIL = -1

; Stack and status codes.
ORCH_OK = 0
ORCH_STACK_UNDERFLOW = -1
ORCH_STACK_OVERFLOW = -2
ORCH_STACK_EFFECT = -3
ORCH_OPCODE = -4
ORCH_CODE_BOUNDS = -5
ORCH_CALL_DEPTH = -6
ORCH_WORD_CONTRACT = -7
ORCH_CAPABILITY = -8
ORCH_STRING_LIMIT = -9
ORCH_ASSERT = -10

; Observable state effects. A word must declare every effect in its call tree.
STATE_STACK = 1 shl 0
STATE_CONSOLE = 1 shl 1
STATE_CORDIS = 1 shl 2
STATE_ARCH = 1 shl 3

; Fixed-width instruction stream. Every cell is one opcode or one immediate.
OP_HALT = 0
OP_LITERAL = 1
OP_DUP = 2
OP_DROP = 3
OP_SWAP = 4
OP_OVER = 5
OP_ADD = 6
OP_SUB = 7
OP_ASSERT_EQ = 8
OP_ASSERT_DEPTH = 9
OP_CONSOLE_CHAR = 10
OP_CONSOLE_ZSTRING = 11
OP_CALL = 12
OP_FIBER_DECLARE = 13
OP_FIBER_PROVIDE = 14
OP_FIBER_LOAD = 15
OP_FIBER_UNLOAD = 16
OP_FIBER_STATE = 17
OP_COEFFECT_LOOKUP = 18
OP_EFFECT_BEGIN = 19
OP_EFFECT_RECORD = 20
OP_EFFECT_COMMIT = 21
OP_EFFECT_ROLLBACK = 22
OP_ERROR = 23
OP_LAST = OP_ERROR

; Portable console vtable: write(context, byte) -> 0 or a negative error.
struc orch_console {
	.context dq ?
	.write dq ?
}
virtual at 0
	orch_console orch_console
	orch_console_end:
end virtual
ORCH_CONSOLE_SIZE = orch_console_end

; A suspended caller is restored only after its callee proves its exact depth.
; Resume and code offsets are byte offsets relative to the current word body.
struc orch_return_frame {
	.word dq ?
	.code dq ?
	.code_bytes dq ?
	.resume dq ?
	.expected_depth dq ?
	.stack_floor dq ?		; caller cells below this offset are inaccessible
}
virtual at 0
	orch_return_frame orch_return_frame
	orch_return_frame_end:
end virtual
ORCH_RETURN_FRAME_SIZE = orch_return_frame_end
ORCH_RETURN_FRAME_CELLS = ORCH_RETURN_FRAME_SIZE / ORCH_CELL_SIZE

; Explicit execution context. One context completely describes a run/fault.
; The word/code fields always describe the currently executing activation.
struc orch_context {
	.console dq ?
	.entry_depth dq ?
	.data_depth dq ?
	.return_depth dq ?
	.expected_depth dq ?
	.stack_floor dq ?		; callee-local stack base (absolute depth)
	.validation_floor dq ?		; current caller floor while checking a callee
	.resume dq ?
	.fault_code dq ?
	.fault_opcode dq ?
	.fault_argument dq ?
	.fault_offset dq ?
	.word dq ?
	.code dq ?
	.code_bytes dq ?
	.data rq ORCH_DATA_CELLS
	.return rq ORCH_MAX_NESTING * ORCH_RETURN_FRAME_CELLS
}
virtual at 0
	orch_context orch_context
	orch_context_end:
end virtual
ORCH_CONTEXT_SIZE = orch_context_end

; Assembly-time word authoring. The macros verify local stack effects and state
; masks, including previously-defined call targets. Runtime checks remain
; mandatory because bytecode may come from a non-macro source.
macro ORCH_WORD name*, inputs*, outputs*, effects*
{
	name:
	dq name#_end - name#_code
	name#_inputs = inputs
	name#_outputs = outputs
	name#_effects = effects
	dq name#_inputs, name#_outputs, name#_effects
    name#_code:
	ORCH_CURRENT_INPUTS = inputs
	ORCH_CURRENT_OUTPUTS = outputs
	ORCH_CURRENT_EFFECTS = effects
	ORCH_VERIFY_DEPTH = 0
	ORCH_VERIFY_MIN = 0
}

macro ORCH_END name*
{
    name#_end:
	if -ORCH_VERIFY_MIN > ORCH_CURRENT_INPUTS
		err 'ORCH_WORD: body consumes more than its declared inputs'
	end if
	if ORCH_CURRENT_INPUTS + ORCH_VERIFY_DEPTH <> ORCH_CURRENT_OUTPUTS
		err 'ORCH_WORD: declared output depth differs from static stack effect'
	end if
}

macro ORCH_VERIFY_STACK effect*
{
	ORCH_VERIFY_DEPTH = ORCH_VERIFY_DEPTH + effect
	if ORCH_VERIFY_DEPTH < ORCH_VERIFY_MIN
		ORCH_VERIFY_MIN = ORCH_VERIFY_DEPTH
	end if
}

macro ORCH_VERIFY_REQUIRE count*
{
	if ORCH_VERIFY_DEPTH - count < ORCH_VERIFY_MIN
		ORCH_VERIFY_MIN = ORCH_VERIFY_DEPTH - count
	end if
}

macro ORCH_VERIFY_STATE required*
{
	if (ORCH_CURRENT_EFFECTS and required) <> required
		err 'ORCH_WORD: instruction requires an undeclared state effect'
	end if
}

macro O_HALT
{
	dq OP_HALT
}
macro O_LIT value*
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_STACK 1
	dq OP_LITERAL, value
}
macro O_DUP
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_REQUIRE 1
	ORCH_VERIFY_STACK 1
	dq OP_DUP
}
macro O_DROP
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_STACK -1
	dq OP_DROP
}
macro O_SWAP
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_REQUIRE 2
	ORCH_VERIFY_STACK 0
	dq OP_SWAP
}
macro O_OVER
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_REQUIRE 2
	ORCH_VERIFY_STACK 1
	dq OP_OVER
}
macro O_ADD
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_STACK -1
	dq OP_ADD
}
macro O_SUB
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_STACK -1
	dq OP_SUB
}
macro O_ASSERT_EQ
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_STACK -2
	dq OP_ASSERT_EQ
}
macro O_ASSERT_DEPTH value*
{
	ORCH_VERIFY_STATE STATE_STACK
	ORCH_VERIFY_REQUIRE (value - ORCH_CURRENT_INPUTS)
	dq OP_ASSERT_DEPTH, value
}
macro O_CONSOLE_CHAR
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CONSOLE
	ORCH_VERIFY_STACK -1
	dq OP_CONSOLE_CHAR
}
macro O_CONSOLE_ZSTRING
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CONSOLE
	ORCH_VERIFY_STACK -1
	dq OP_CONSOLE_ZSTRING
}
macro O_CALL word*
{
	if ~ definite word
		err 'O_CALL: target word must be defined before its caller'
	end if
	ORCH_VERIFY_STATE (word#_effects or STATE_STACK)
	ORCH_VERIFY_STACK (word#_outputs - word#_inputs)
	dq OP_CALL, word
}
macro O_FIBER_DECLARE
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	ORCH_VERIFY_STACK -2
	dq OP_FIBER_DECLARE
}
macro O_FIBER_PROVIDE
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	ORCH_VERIFY_STACK -3
	dq OP_FIBER_PROVIDE
}
macro O_FIBER_LOAD
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	ORCH_VERIFY_STACK -1
	dq OP_FIBER_LOAD
}
macro O_FIBER_UNLOAD
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	ORCH_VERIFY_STACK -1
	dq OP_FIBER_UNLOAD
}
macro O_FIBER_STATE
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	dq OP_FIBER_STATE
}
macro O_COEFFECT_LOOKUP
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	dq OP_COEFFECT_LOOKUP
}
macro O_EFFECT_BEGIN
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	ORCH_VERIFY_STACK -1
	dq OP_EFFECT_BEGIN
}
macro O_EFFECT_RECORD
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	ORCH_VERIFY_STACK -3
	dq OP_EFFECT_RECORD
}
macro O_EFFECT_COMMIT
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	dq OP_EFFECT_COMMIT
}
macro O_EFFECT_ROLLBACK
{
	ORCH_VERIFY_STATE STATE_STACK or STATE_CORDIS
	dq OP_EFFECT_ROLLBACK
}
macro O_ERROR value*
{
	dq OP_ERROR, value
}

end if ; FP_ORCH_LANGUAGE_INC
