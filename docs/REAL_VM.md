# REAL VM v0 (bootstrap)

`arbiter/src/real_vm.c` is a deliberately small stage-0 register VM written in
C. It executes bytecode assembled by `compiler/rvasm.real` (written in REAL).
The existing C interpreter remains the reference semantics and bootstrap host.

## Bytecode

```lisp
(rvm-code
  (version 1)
  (words (W1 W2 ...))
  (consts (C1 C2 ...)))
```

Each instruction word is a 32-bit unsigned integer:

```text
[31:24] opcode   [23:16] a   [15:8] b   [7:0] c
```

Constants live in the `consts` table. `rvm-run` executes a program, prints
`print` output, and returns a list of the printed values (useful for tests).

## Instructions

| Opcode | Mnemonic | Encoding | Meaning |
|---:|---|---|---|
| 0 | `(halt)` | — | stop successfully |
| 1 | `(lda Rd value)` | `a=Rd`, `bc=const index` | load constant value into register |
| 2 | `(mov Rd Rs)` | `a=Rd`, `b=Rs` | copy register |
| 3 | `(add Rd Ra Rb)` | `a=Rd`, `b=Ra`, `c=Rb` | numeric add |
| 4 | `(sub Rd Ra Rb)` | same | numeric subtract |
| 5 | `(mul Rd Ra Rb)` | same | numeric multiply |
| 6 | `(div Rd Ra Rb)` | same | numeric divide (zero errors) |
| 7 | `(print Rs)` | `a=Rs` | print register value |
| 8 | `(sta Rs addr)` | `a=Rs`, `b=addr` | store register in memory cell 0..255 |
| 9 | `(ldm Rd addr)` | `a=Rd`, `b=addr` | load memory cell 0..255 into register |
| 10 | `(jmp label)` | word + target word | unconditional jump |
| 11 | `(beq Ra Rb label)` | word + target word | branch if Ra == Rb |
| 12 | `(bne Ra Rb label)` | word + target word | branch if Ra != Rb |
| 13 | `(blt Ra Rb label)` | word + target word | branch if Ra < Rb |
| 14 | `(bgt Ra Rb label)` | word + target word | branch if Ra > Rb |
| 15 | `(ble Ra Rb label)` | word + target word | branch if Ra <= Rb |
| 16 | `(bge Ra Rb label)` | word + target word | branch if Ra >= Rb |
| 17 | `(inc Rd)` | `a=Rd` | Rd = Rd + 1 (numeric) |
| 18 | `(dec Rd)` | `a=Rd` | Rd = Rd - 1 (numeric) |
| 19 | `(push Rs)` | `a=Rs` | push register onto the data stack |
| 20 | `(pop Rd)` | `a=Rd` | pop top of data stack into register |
| 21 | `(call label)` | word + target word | call subroutine (pushes return address) |
| 22 | `(ret)` | — | return from subroutine |
| 23 | `(enter N)` | `a=N` | create stack frame with N local slots |
| 24 | `(leave)` | — | drop frame locals and restore previous frame pointer |
| 25 | `(ldl Rd idx)` | `a=Rd`, `b=idx` | load local slot index into register |
| 26 | `(stl idx Rs)` | `a=idx`, `b=Rs` | store register into local slot |
| 27 | `(ldr Rd Ra)` | `a=Rd`, `b=Ra` | load memory cell at address held in Ra |
| 28 | `(str Rs Ra)` | `a=Rs`, `b=Ra` | store Rs into memory cell at address held in Ra |

Registers are `r0`..`r15`. `lda` also accepts `(mem addr)` as a synonym for
loading a memory cell: `(lda r0 (mem 10))`. `(label name)` emits no word; jumps
and branches emit a second word containing the absolute target instruction
index, resolved in an assembler first pass. Label names are symbols; duplicate
or unknown labels and targets past the end fail assembly.

## Example with labels

```lisp
(asm
  (lda r0 0)
  (lda r1 1)
  (lda r2 5)
  (label loop)
  (add r0 r0 r1)
  (print r0)
  (blt r0 r2 loop)
  (halt))
```

## Example

```lisp
(asm
  (lda r0 2)
  (lda r1 3)
  (add r2 r0 r1)
  (mul r3 r2 r0)
  (sta r3 10)
  (ldm r4 10)
  (print r4)
  (halt))
```

```lisp
(load-file "compiler/rvasm.real")
(rvm-run (rvasm-assemble (read-data-file "examples/asm/arithmetic.real")))
```

## Visual editor

`tools/rvasm_editor.real` is available from the launcher as **REAL assembler
editor**. It edits the active `(asm ...)` `.real` source file (default
`examples/asm/arithmetic.real`), builds lines through the engine inverse
parser, validates every line with `rvasm-assemble`, and can assemble/run the
whole source on the VM. **New file** clears the editor and path field so a new
`examples/asm/*.real` file can be written; Save/Reload add `.real` when omitted
and default bare names into `examples/asm/`. The bidirectional-memory and
register preview remain future work; the editor currently shows printed VM
output and assembler status.

## Frames and pointer-style memory

`call`/`ret` manages return addresses on a call stack. `enter N` records the
previous frame pointer, sets a new frame base and reserves N local slots on the
data stack. `ldl`/`stl` access locals by index (`0 .. N-1`); `leave` discards
the current frame locals/temporaries and restores the previous frame pointer.
Register values are not saved automatically by `call`; callers save what they
need with `push`/`pop`.

`ldr`/`str` treat a numeric register as a 0..255 memory-cell address, allowing
pointer arithmetic with ordinary `lda`/`add`/`inc` instructions. Invalid or
non-numeric addresses fail at runtime.

```lisp
(asm
  (lda r0 5)
  (call add3)
  (print r0)
  (halt)
  (label add3)
  (enter 1)
  (stl 0 r0)
  (lda r2 3)
  (ldl r0 0)
  (add r0 r0 r2)
  (leave)
  (ret))
```

## Debug snapshots and stepping

The VM exposes debug controls to REAL for the visual editor:

```lisp
(define snap (rvm-debug-start bytecode)) ; reset to line 0
(rvm-debug-to-line 2)                    ; state before source line 2
(rvm-debug-continue)                     ; execute one instruction/line
(rvm-debug-reset)                        ; reset to start
(rvm-debug-stop)                         ; release debug session
```

Each returns an `rvm-snapshot` list:

```text
(rvm-snapshot started ok halted line last-line steps error
              registers memory output)
```

- `registers`: 16 display strings for `r0`..`r15`
- `memory`: list of `(address "value")` for non-nil cells
- `output`: printed values so far
- `line` is the next source line (mapped from a `(lines ...)` table emitted
  by the assembler); `last-line` is the instruction just executed
- `rvm-debug-to-line` runs from the start and stops before the requested source
  line (or before the next instruction after a label line)

The visual editor uses this for its far-right inspector: clicking a line shows
the state before that line executes, and **Debug / Continue / Reset** provide
single-step execution with `Continue` advancing one instruction.

## Minimal REAL expression compiler

`compiler/real_expr_compiler.real` compiles nested arithmetic expressions
(numbers, unary `-`, variadic `+ - * /`) into this assembly. It uses `r0`/`r1`
for expression values and the hybrid data stack for temporaries, leaves the
result in `r0`, prints it and halts:

```lisp
(load-file "compiler/rvasm.real")
(load-file "compiler/real_expr_compiler.real")
(rvm-run (rvasm-assemble (rxc-compile '(+ 2 (* 3 4)))))
```

`tests/real_expr_compiler_test.real` differential-tests compiled output against
C-interpreter evaluation. `rxc-compile-program` also supports sequential
program forms `(define name expr)`, `(set! name expr)` and `(print expr)`; top-level
variables live in frame local slots allocated with `enter`/`stl`/`ldl`/`leave`.
Example:

```lisp
(rxc-compile-program
  '((define x 10)
    (define y 32)
    (set! x (+ x y))
    (print x)))
```

## Scope and next steps

Current v0 supports registers, arithmetic, print, halt and a tiny 256-cell
memory. Values are existing REAL values (numbers use double precision).
Not yet implemented: labels/branches, calls/returns, closures, strings/lists
operations, heap objects, source locations and optimized register allocation.
Keep opcode numbers and encoding versioned; add instructions only when
exercised by tests.
