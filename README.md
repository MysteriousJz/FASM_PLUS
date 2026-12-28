# FASM_PLUS

A bare-metal construction kit for small, inspectable operating-system tools
and low-level runtimes. The project keeps machine code visible while providing
an increasingly hardware-neutral orchestration layer for reusable modules.

## Start here

- **[Orchestration language](orchestration/README.md)** — explicit word/stack
  contracts, portable bytecode, bounded execution, capability-based console
  I/O, and native Cordis dependency/effect orchestration.
- **[OS core](os_core/README.md)** — the x86-64 Multiboot kernel, deterministic
  fault reporting, and the first QEMU-backed orchestration implementation.
- **[Foundation](foundation/README.MD)** — assembly-time assertions, explicit
  register/stack discipline, memory/control primitives, and smoke tests.
- **[T440 target](t440/README.md)** — physical ThinkPad configuration and the
  replaceable hardware-driver path through QEMU and GRUB2.

The architectural rule is simple:

> Portable orchestration reasons about words, state, dependencies, and
> capabilities. Architecture backends own registers, privilege descriptors,
> interrupt frames, page tables, boot protocols, and device I/O.

The VM does not allocate or optimize behind the author's back. Data and return
stacks have fixed capacities, execution state is explicit, stack effects are
checked at runtime, faults leave an inspectable record, and Cordis effects
roll back in LIFO order to their transaction boundary.

## Build and test

```sh
# Native foundation smoke tests (in-repo FASM, no libc)
foundation/build.sh test

# Assemble the x86-64 OS core and T440 boot variants
os_core/build.sh
t440/build.sh

# Execute kernel + orchestration integration tests in QEMU
os_core/build.sh test
t440/build.sh test
```

QEMU tests require `qemu-system-x86_64` and the ISA debug-exit device. The
scripts translate its unusual status encoding back to normal success/failure.
The T440 build also emits a Multiboot2/GRUB2 image for real hardware.

## What is proven now

- The foundation's native macro/ABI suite passes.
- x86-64 images assemble for QEMU (`Multiboot1`) and GRUB2 (`Multiboot2`).
- Portable words execute arithmetic, nested calls, console output, fiber
  dependencies, activation/unload, and transaction-scoped LIFO rollback.
- Foreign/malformed bytecode is rejected with deterministic, recorded faults.
- Only the backend binding knows the x86-64 UART protocol.

A second instruction-set backend and the text-to-bytecode front end are not yet
implemented. They are explicit next milestones, not claimed capabilities.

## Next milestone

Build the smallest fixed-buffer reader/writer for the word format: named words,
literal cells, contract declarations, inspection, and disassembly. Then run the
same bytecode corpus under a second ISA in QEMU. Hardware descriptor contracts
should follow that proof, replacing hand-packed table intent without hiding the
resulting machine layout.
