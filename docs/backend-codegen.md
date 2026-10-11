# Implementing x86-64 instruction selection and register allocation

This guide describes a practical path from Deuterium's high-level IR (HLIR) to working x86-64 assembly. It is written for the current backend in `compiler/src/Target/x86_64-generator.c` and the IR definitions in `compiler/include/hlir.h`.

## Current starting point

The compiler pipeline already lowers typed and desugared source into HLIR, then calls `x86_64_assembly_print_to`. HLIR functions contain basic blocks, value-producing instructions, and a separate terminator. The current x86-64 generator has a placeholder machine instruction type, an `INST_RET` case, and draft virtual-register/live-interval declarations.

HLIR currently includes integer arithmetic and comparisons, loads/stores, stack allocation (`IR_ALLOCA`), calls, returns, and unconditional/conditional branches. Locals are represented by `IR_ALLOCA` plus memory operations; parameters are represented directly as parameter values. There is no phi instruction today, which keeps initial CFG liveness manageable. Integer types are currently 32-bit, comparison results are i1, and integer literals use `IR_TYPE_INTLIT`.

## Recommended pipeline

Build the backend in these stages, keeping each stage inspectable:

1. **Lower HLIR to machine IR.** Select target operations and represent operands explicitly. Give every produced machine value a virtual register (vreg). Keep constants, symbols, labels, and stack objects as distinct operand kinds rather than pretending they are registers.
2. **Legalize machine IR.** Expand operations or insert copies/temporaries where x86-64 operand restrictions or ABI rules require them. Mark fixed-register uses, definitions, and clobbers explicitly.
3. **Compute liveness and interference.** Run dataflow over machine basic blocks, then build an interference graph from virtual-register live ranges.
4. **Color the graph.** Assign each vreg an allowed physical register. If a node cannot be colored, insert spill loads/stores and rerun liveness and coloring.
5. **Resolve locations and emit assembly.** Replace vregs with physical registers or stack slots, emit prologue/epilogue and block labels, then print valid assembly and required symbol/type/section directives.

Keep a debug printer for machine IR and allocator state. Being able to inspect selected instructions, `live_in`/`live_out`, interference edges, colors, and spills will save time when generated code is wrong.

## 1. Define a useful machine IR

Replace the current single `instruction` enum payload with a target instruction representation that can express:

- An opcode and operand count.
- Explicit **uses** and **definitions** of virtual registers.
- Operands such as vreg, immediate, physical register, frame index, block label, global/function symbol, and memory address.
- A successor list or terminator kind for branches.
- Register constraints: fixed physical input/output registers, tied operands, early clobbers if needed, and call clobber masks.
- Instruction properties such as whether it is a call, terminator, or memory access.

Keep basic blocks as first-class objects. Each block should have a stable label, a list of selected instructions, and a terminator. Record successors and predecessors once selection has resolved branch targets. Give machine values and instructions stable IDs; do not use an IR ID as an array index unless you have checked it is dense and unique within the relevant function.

Suggested first target operations are `MOV`, `ADD`, `SUB`, `IMUL`, `IDIV` or a legalized divide sequence, `CMP`, `SETcc`/zero extension, `LOAD`, `STORE`, `JMP`, conditional jump, `CALL`, and `RET`. You can keep memory operations as machine instructions initially, then lower them into x86 operands during legalization. The representation should describe constraints even when the first implementation does not yet need every constraint kind.

## 2. Instruction selection

Select each HLIR function independently. Start by creating a machine block for every HLIR block and a mapping from each HLIR value ID to its selected location or vreg. Then walk blocks in order, selecting ordinary instructions followed by the block terminator.

### Values and storage

- **Integer constants:** use immediate operands when the selected x86 instruction permits them. Materialize a constant into a vreg only when an operation needs a register operand or the constant does not fit the encoding.
- **Parameters:** create vregs for parameters and emit copies from the ABI's incoming argument locations in the function entry block. For stack-passed arguments, load from the incoming stack area using the ABI-defined offsets.
- **`IR_ALLOCA`:** assign a frame object, not a vreg. Record its size and alignment from the pointed-to IR type. Later `IR_LOAD`/`IR_STORE` select memory operations based on that frame index. This is important because a pointer to a local's storage is not the local's scalar value.
- **`IR_LOAD` / `IR_STORE`:** select a load into a fresh vreg or a store from its value operand. Initially support frame-index addresses and simple globals; add general pointer addressing as the IR grows.
- **Globals and functions:** keep them as symbol operands with the target's relocation/addressing form. Do not allocate a register merely to represent a symbol unless an instruction needs its address as a value.
- **`IR_VALUE_INSTRUCTION`:** map value-producing instructions to vregs. Stores and terminators generally have no result. Validate that every use has a mapping, and fail with a compiler diagnostic rather than asserting on unsupported IR.

### Arithmetic and comparisons

Map add/subtract/multiply to integer machine operations, taking the HLIR result type's width into account. Since current ordinary integers are 32-bit, use 32-bit register operands and define how i1 and literals are extended or truncated. Normalize `IR_TYPE_INTLIT` to a concrete operand width during selection; it should not become a physical register class by itself.

For comparisons, select `CMP lhs, rhs`, then `SETcc` into an 8-bit destination and zero-extend it to the i1 representation used by the rest of the machine IR. Choose the condition code that matches each IR comparison, including signedness. The current IR type does not record signed versus unsigned integers, so document and consistently implement the language's present signed-integer behavior before adding unsigned types.

Division and remainder need special handling on x86-64: signed `idiv` consumes the dividend in `EAX`/`RAX`, produces quotient in `EAX`/`RAX`, and remainder in `EDX`/`RDX`. Model those fixed registers and clobbers in machine IR or expand division into copies around the constrained instruction. Do not let the allocator assign conflicting live values to these registers across the operation.

### Control flow, calls, and returns

- **`IR_BR`:** select an unconditional jump to the target machine block.
- **`IR_COND_BR`:** test the i1 condition and branch to the true or false target. Ensure the condition's chosen representation agrees with the test instruction.
- **`IR_CALL`:** select argument moves according to the chosen ABI, emit the call, and copy the ABI return register into the call-result vreg when the result is non-void. Record caller-clobbered registers on the call so values live across it cannot be assigned there without being saved.
- **`IR_RET`:** move a non-void result to the ABI return register, then branch to a common epilogue or emit the epilogue and `ret`.

Choose and document an ABI before implementing calls. For example, Linux x86-64 commonly uses System V, while Windows x64 uses a different argument register set, shadow space, and preservation rules. The repository has a Linux AArch64 cross preset, but that alone does not establish which x86-64 ABI the generated assembly targets. Keep ABI details in a target/ABI description instead of scattering register names through instruction selection.

## 3. Build the CFG and compute liveness

For every machine instruction, define `use` as vregs read before being defined by that instruction and `def` as vregs written by it. For each block, compute:

```text
use[B] = registers used before any definition in B
def[B] = registers defined in B

live_out[B] = union(live_in[S] for each successor S)
live_in[B]  = use[B] union (live_out[B] - def[B])
```

Iterate blocks in reverse order until no `live_in` or `live_out` set changes. Loops require iteration to a fixed point; a single reverse pass is not sufficient in general. Then walk each block's instructions backward, beginning with `live_out[B]` plus terminator uses. At each instruction, add interference edges between each definition and every distinct value live after that instruction, then update the live set by removing definitions and adding uses.

Treat machine-level fixed physical registers and call clobbers as constraints in addition to virtual-vreg interference. A simple initial design can represent the allocatable physical registers as precolored graph nodes. A call clobber makes every value live across the call interfere with the caller-clobbered precolored nodes. This allows live-through values to use callee-saved registers or spill slots.

## 4. Graph coloring allocation

Use one graph per function. Its nodes are virtual registers; an edge means two values must not occupy the same physical register. Start with a conservative allocator that has no coalescing:

1. Build the interference graph and each node's allowed-register set.
2. Repeatedly remove a node whose current degree is lower than the number of registers available to it, pushing it on a simplify stack.
3. If no such node exists, choose a spill candidate, mark it as a potential spill, and push it anyway.
4. Pop nodes and choose an allowed register not used by already colored neighbors.
5. If no register is available, spill that vreg.

For better spill choices, estimate each vreg's use/definition frequency, weighting loop blocks more heavily, and prefer spilling values with low cost relative to their degree. Keep the heuristic simple until correctness is stable. Add move coalescing later; coalescing can reduce copies but must remain conservative so it does not make coloring harder.

The current register enum includes general-purpose registers that cannot all be treated as interchangeable. Reserve the stack pointer, and reserve the frame pointer if the chosen frame layout uses one. Exclude registers unavailable for the selected operand width or instruction. Track caller-saved and callee-saved sets from the ABI. Save every callee-saved register used by a function in its prologue and restore it in every exit path (a shared epilogue is convenient).

### Spilling

Assign each spilled vreg a frame slot with suitable size and alignment. Rewrite each use to load into a fresh short-lived vreg before the instruction, and each definition to store its result after the instruction. A read-modify-write operand may need both a load and a store. Then rerun liveness and coloring because the new temporaries also need registers. Guarantee progress: spill rewriting must not repeatedly spill the same unrewritten vreg, and legalization needs a reserved scratch register or a strategy for instructions whose operands are all spilled.

Keep frame objects from `IR_ALLOCA` distinct from spill slots, even if both eventually occupy stack memory. Compute final stack offsets after selection and spilling, account for alignment, saved registers, outgoing call arguments, and ABI stack-alignment requirements. Emit stack adjustment in the prologue/epilogue only after the final frame size is known.

## 5. Emit assembly

After allocation, every machine operand must resolve to a physical register, immediate, symbol, label, or frame location. Add a validation pass that rejects any remaining vreg or unresolved frame index before printing. Emit function visibility/type directives and the correct section/label syntax for the target object format. Preserve block labels and ensure each branch references a label emitted in the same function.

Start with a single assembly syntax and object format, and write it down (for example, GNU assembler AT&T syntax for ELF). Ensure operand order, register spelling, immediate prefixes, size suffixes, symbol naming, and directives all agree with that choice. Keep printing separate from selection and allocation so changing syntax does not affect dataflow logic.

## Suggested implementation milestones

1. **Machine IR and return:** represent blocks, labels, operands, defs/uses; select void and integer returns; emit a valid function with the chosen ABI and syntax.
2. **Constants, parameters, and arithmetic:** add vreg mapping, parameter copies, add/subtract/multiply, and simple straight-line functions.
3. **Comparisons and branches:** add condition codes, conditional branches, and CFG liveness across joins and loops.
4. **Locals and frame layout:** lower allocas, loads, stores, and aligned stack frames.
5. **Calls and ABI constraints:** add argument/return moves, caller/callee-saved handling, stack arguments, and call-site alignment.
6. **Coloring and spills:** first make a no-spill coloring pass work for small functions, then add spill rewriting and rerun allocation.
7. **Hardening:** add division constraints, globals, additional widths/addressing forms, diagnostics for unsupported IR, and allocator debug output.

At each milestone, keep assembly for small examples and compare its execution and return values with a trusted C compiler. Useful cases include a constant return, arithmetic chains, a value used on both sides of a branch, a loop-carried value, nested calls, more simultaneously live values than available registers, and values that stay live across a call. These cases expose common mistakes in liveness, ABI handling, and spill rewriting.

## Correctness checklist

- Every machine instruction has accurate explicit defs and uses.
- Every branch target exists, and CFG successors include loop back edges.
- Liveness iterates to a fixed point.
- Interfering vregs never share a physical register.
- Fixed-register instructions and call clobbers constrain allocation.
- Callee-saved registers used by a function are restored.
- Spill loads/stores preserve values and respect width and alignment.
- Stack offsets, frame size, and call-site alignment satisfy the ABI.
- i1, 32-bit integer, literal, and pointer widths are handled consistently.
- No unresolved vreg or frame index reaches the assembly printer.
- Unsupported IR produces a useful diagnostic rather than silently emitting invalid code.
