# FASM_PLUS Orchestration

FASM_PLUS now has an executable, instruction-set-neutral orchestration surface.
It is deliberately a small **word runtime**, not a modern compiler: fixed-size
cells, fixed-capacity state, direct calls to platform capabilities, no heap,
no garbage collector, no implicit register allocation, and no optimizer.

The x86-64 kernel executes the same word contract used by the integration
suite. The boot banner is the first end-to-end example: a portable word pushes
a string address and invokes `console/zstring`; only the selected backend
knows that the console is a 16550 UART at COM1.

## Model

```text
portable words / foreign bytecode
        |
        v
word contracts + bounded instruction stream + explicit execution context
        |
        +---- console vtable ---- x86-64 UART (implemented)
        |                       framebuffer / other UART (future backend)
        |
        +---- Cordis API -------- fixed registry, provisions, effects
        |
        +---- architecture ------ boot, GDT/IDT/MMU, exception frames
```

`LANGUAGE.INC` defines the portable format and authoring macros. `VM.INC`
implements it in assembly but contains no device or descriptor-table logic.
`os_core/ARCH_X86_64.INC` is the replaceable capability binding.

## Words and stack effects

A word is read-only data with four header cells followed by its instruction
cells:

| Header cell | Meaning |
|---|---|
| 0 | bytecode length in bytes (a nonzero multiple of eight) |
| 1 | required input data-stack depth |
| 2 | required data-stack depth on normal return |
| 3 | declared `STATE_*` effect mask |

Forth-style source notation describes the same contract:

```text
add       ( a b -- sum )       stack
emit-line ( ptr -- )           stack console
provider  ( -- )               stack cordis
```

The `ORCH_WORD` / `ORCH_END` macros emit these headers. The `O_*` macros check
local stack effects and declared state effects at assembly time. Calls refer
to previously defined words and include the callee's requirements. The initial
static checker validates linear bodies only; it does not analyze author-added
branches or loops, so such words must justify their contracts by runtime tests.
These are authoring aids, **not a security boundary**: the VM validates every word again
at runtime, including foreign bytecode not produced by the macros.

For a call, `input` is the minimum caller depth and `output` is the exact
resulting depth. Nested calls save their own expected depth and activation-local
stack floor. A callee can access only its declared inputs; caller cells below
that floor cannot be consumed, read, or modified. Any early
underflow, overflow, invalid return depth, undeclared state effect, malformed
stream, excessive call nesting, missing capability, or backend error stops the
run. A fault is sticky until the context is explicitly reinitialized.

## Execution context

An `orch_context` owns:

- its selected console capability;
- its current word, bytecode offset, and code bounds;
- a fixed data stack and bounded return stack;
- entry/expected stack depths;
- a persistent fault code, opcode, byte offset, and argument.

There is no VM-global mutable state. Independent contexts can therefore be
inspected, reset, or assigned to independent cores. The initial implementation
does not preempt or migrate a running word; scheduling and per-core registry
ownership are separate future contracts.

## Instruction surface

| Family | Operations | Effect |
|---|---|---|
| Stack | `literal dup drop swap over add sub assert-eq assert-depth halt call` | `STATE_STACK` |
| Console | `console/char console/zstring` | `STATE_STACK | STATE_CONSOLE` |
| Dependencies | `fiber/declare fiber/provide fiber/load fiber/unload fiber/state coeffect/lookup` | `STATE_STACK | STATE_CORDIS` |
| Transactions | `effect/begin effect/record effect/commit effect/rollback` | `STATE_STACK | STATE_CORDIS` |
| Diagnostics | `error <code>` | explicit fault |

Arithmetic is wrapping 64-bit integer arithmetic; overflow is not hidden or
promoted to allocation. `assert-eq` and `assert-depth` make executable examples
self-checking. String output has a fixed scan bound and reports a fault rather
than reading indefinitely. Cordis operations propagate backend errors.

See [`WORDS.ASM`](WORDS.ASM) for readable word definitions and the native
`ORCH_TESTS.INC` integration tests for success and fault paths.

## Console capabilities

An `orch_console` is just two cells: a backend context and a `write` function.
The function receives `(context, byte)` and returns zero or a negative error.
No bytecode instruction contains an I/O port, MMIO address, or UART register.
The current x86-64 backend binds this to `fp$serial_putchar`.

Early 32-bit boot diagnostics remain architecture code: the portable VM cannot
run before the architecture has established its execution mode and stack.
Normal kernel reporting can migrate to console capabilities incrementally;
fault handlers must retain a tested fallback for a damaged VM/context.

## Cordis transaction guarantees

`effect/begin` permits one scope at a time in the current single-core registry,
records the fiber's previous effect head, and snapshots the fixed registry.
Recording or providing through another fiber while that scope is open is
rejected; declarations may compose dependents because the snapshot restores
them too. `effect/rollback` reverts only effects above the saved head in strict
LIFO order, then restores declarations, activation states, and provisions to
their entry values. Previously committed effects remain intact until unload.
Fiber unloading and registry reinitialization are forbidden while a scope is
open, so its saved effect links cannot be invalidated.

`coeffect/provide` checks list capacity, duplicate ownership, and binding
capacity before adding a provision. Updating a fiber's existing key updates
the value in place rather than leaking a second binding.

These guarantees are intentionally explicit, not compiler-inferred. The fixed
snapshot restores logical registry state; it is not a general memory undo log.
Effects still require honest inverses: the runtime can prove ordering and
ownership, not that an arbitrary inverse restores external hardware correctly.

## Adding an architecture backend

1. Establish the architecture's stack, execution mode, exception entry, and
   calling convention in its own boot layer.
2. Implement the VM's instruction semantics (or share generated portable code
   only after its lowering is proven); preserve the exact context layout and
   fault behavior.
3. Bind `orch_console` to a polling device and expose Cordis operations with
   the same argument/error contracts.
4. Keep descriptor tables, interrupt routing, page tables, and boot protocols
   out of portable words. Expose their intent through capabilities only when
   runtime composition actually needs them.
5. Run the same words and fault suite under QEMU, then configure the platform
   boot image for hardware. Passing on x86-64 QEMU alone does not claim that
   another ISA is already supported.

## Next steps

- Add a tiny, fixed-buffer text tokenizer/compiler that emits this exact word
  format, with an interactive host-side inspection tool and disassembler.
- Express descriptor and fault-frame intent as validated layout descriptors,
  lowered by per-ISA table writers rather than byte packing in orchestration.
- Add a second ISA backend and run the identical bytecode corpus in two QEMU
  machines; only then call the byte format itself proven portable.
- Introduce explicit per-core contexts/registries and ownership transfer before
  SMP scheduling. Do not add locks around the current registry as a shortcut.
- Extend console/fault capabilities to framebuffers while preserving the
  direct serial fallback for early boot and catastrophic failures.
