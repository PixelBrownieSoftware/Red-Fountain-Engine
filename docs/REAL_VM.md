# REAL VM v0 (bootstrap)

`archive/c-interpreter/arbiter/src/real_vm.c` is the legacy stage-0 register
VM written in C, kept as an opt-in oracle. It executes bytecode assembled by
`compiler/rvasm.real` (written in REAL). The C interpreter remains the
reference semantics and bootstrap host for opt-in/headless paths; the native
runtime uses the REAL-owned `compiler/redstoneforge/rvm_runtime.real`.

## Bytecode

```lisp
(rvm-code
  (version 13)
  (words (W1 W2 ...))
  (consts (C1 C2 ...)))
```

Each instruction word is a 32-bit unsigned integer:

```text
[31:24] opcode   [23:16] a   [15:8] b   [7:0] c
```

Constants live in the `consts` table. The assembler also emits a `(lines (...))`
word-to-source map for debugger stepping. `rvm-run` executes a program, prints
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
| 8 | `(sta Rs addr)` | `a=Rs`, `bc=addr` (low, high) | store register in memory cell 0..1023 |
| 9 | `(ldm Rd addr)` | `a=Rd`, `bc=addr` (low, high) | load memory cell 0..1023 into register |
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
| 29 | `(bt Rs label)` | word + target word | branch if Rs is truthy (not `nil` or `#f`; `0` is truthy) |
| 30 | `(box Rd Rs)` | `a=Rd`, `b=Rs` | create a mutable cell containing Rs in Rd |
| 31 | `(unbox Rd Rc)` | `a=Rd`, `b=Rc` | load the value stored in cell Rc into Rd |
| 32 | `(cellset Rc Rs)` | `a=Rc`, `b=Rs` | store Rs into mutable cell Rc |
| 33 | `(closure Rd label slots...)` | word + target word + slot bytes | create a closure targeting label, capturing frame local cell slots |
| 34 | `(callr)` | — | pop a closure from the data stack and call it |
| 35 | `(getcapture Rd index)` | `a=Rd`, `b=index` | load captured cell index from the current closure call into Rd |
| 36 | `(eq Rd Ra Rb)` | `a=Rd`, `b=Ra`, `c=Rb` | scalar equality (number/bool/string/symbol; nil is false) |
| 37 | `(equal Rd Ra Rb)` | `a=Rd`, `b=Ra`, `c=Rb` | structural data equality (nil/bool/number/string/symbol/cons) |
| 38 | `(strcat Rd Ra Rb)` | `a=Rd`, `b=Ra`, `c=Rb` | concatenate strings Ra and Rb |
| 39 | `(strlen Rd Ra)` | `a=Rd`, `b=Ra` | byte length of string Ra |
| 40 | `(strtake Rd Rs Rn)` | `a=Rd`, `b=Rs`, `c=Rn` | take first n bytes of string Rs |
| 41 | `(strdrop Rd Rs Rn)` | `a=Rd`, `b=Rs`, `c=Rn` | drop first n bytes of string Rs |
| 42 | `(cons Rd Ra Rb)` | `a=Rd`, `b=Ra`, `c=Rb` | construct pair `(Ra . Rb)` |
| 43 | `(car Rd Ra)` | `a=Rd`, `b=Ra` | car of list Ra (nil for nil) |
| 44 | `(cdr Rd Ra)` | `a=Rd`, `b=Ra` | cdr of list Ra (nil for nil) |
| 45 | `(nullp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is nil |
| 46 | `(pairp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is a cons |
| 47 | `(length Rd Ra)` | `a=Rd`, `b=Ra` | length of proper list Ra |
| 48 | `(nth Rd Ri Rl)` | `a=Rd`, `b=Ri`, `c=Rl` | nth element of list Rl (nil if out of range) |
| 49 | `(append Rd Ra Rb)` | `a=Rd`, `b=Ra`, `c=Rb` | concatenate proper lists Ra and Rb |
| 50 | `(reverse Rd Ra)` | `a=Rd`, `b=Ra` | reverse proper list Ra |
| 51 | `(splitlines Rd Rs)` | `a=Rd`, `b=Rs` | split string Rs on newlines into a list |
| 52 | `(tostring Rd Ra)` | `a=Rd`, `b=Ra` | convert value Ra to its display string |
| 53 | `(gensym Rd Rs)` | `a=Rd`, `b=Rs` | fresh symbol with string prefix Rs |
| 54 | `(raise Rs)` | `a=Rs` | raise a VM error with message/value Rs |
| 55 | `(location Rd Ra)` | `a=Rd`, `b=Ra` | `(line column)` of Ra, or nil |
| 56 | `(numberp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is a number |
| 57 | `(stringp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is a string |
| 58 | `(symbolp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is a symbol |
| 59 | `(utf8len Rd Ra)` | `a=Rd`, `b=Ra` | UTF-8 character count of string Ra |
| 60 | `(utf8take Rd Rs Rn)` | `a=Rd`, `b=Rs`, `c=Rn` | first n UTF-8 characters |
| 61 | `(utf8drop Rd Rs Rn)` | `a=Rd`, `b=Rs`, `c=Rn` | drop first n UTF-8 characters |
| 62 | `(listp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is a proper list |
| 63 | `(boolp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is a boolean |
| 64 | `(intp Rd Ra)` | `a=Rd`, `b=Ra` | Rd = #t when Ra is an integer |
| 65 | `(floor Rd Ra)` | `a=Rd`, `b=Ra` | numeric floor |
| 66 | `(ceil Rd Ra)` | `a=Rd`, `b=Ra` | numeric ceil |
| 67 | `(abs Rd Ra)` | `a=Rd`, `b=Ra` | numeric absolute value |
| 68 | `(sqrt Rd Ra)` | `a=Rd`, `b=Ra` | numeric square root |
| 69 | `(readfile Rd Rs)` | `a=Rd`, `b=Rs` | read file path Rs into string Rd |
| 70 | `(readall Rd Rs)` | `a=Rd`, `b=Rs` | parse all REAL forms from string Rs into list Rd |
| 71 | `(tailcall label argc)` | `a=argc`, next word target | pop args into `r0`.., drop frame, jump to label |
| 72 | `(tailcallr argc)` | `a=argc` | pop args and closure, replace frame/closure, tail-jump |
| 73 | `(hostcall name argc)` | `a=argc`, `b:c=const` | call host binding with `r0`..`rN-1` args, result `r0` |
| 74 | `(setargc argc)` | `a=argc` | set current call argument count for `call`/`callr` |
| 75 | `(restlist Rd start)` | `a=Rd`, `b=start` | build list from argument registers `rStart`..`r(argc-1)` into Rd; nil when `start >= argc` |
| 76 | `(mkvalues argc)` | `a=argc` | pop argc stack values into r0 as multiple values |
| 77 | `(valueslist Rd Rv)` | `a=Rd`, `b=Rv` | convert multiple-values object (or single value) to value list |
| 78 | `(call-list Rf Rargs)` | `a=Rf`, `b=Rargs` | call closure Rf with proper argument list Rargs |
| 79 | `(catch handler)` | next word handler | pop tag/thunk, install handler and call thunk |
| 80 | `(catch-pop)` | — | remove top active catch handler |
| 81 | `(throw Rtag Rvalue)` | `a=Rtag`, `b=Rvalue` | unwind to nearest catch with matching tag |
| 82 | `(getargc Rd)` | `a=Rd` | store current call argument count into Rd as a number |

Bytecode also carries an optional `(labels ((name index)...))` table and a
compact `(sources ((word "path" line column)...))` table emitted by the
assembler. Translating `(src "path" line column)` pseudo instructions (which
emit no words) lets source files map word ranges back to REAL source lines.
`rvm-world-start` loads bytecode into a persistent world VM and executes its
top-level initialization to `halt`; `rvm-world-call` invokes an exported label
(symbol/string first argument, remaining arguments as call arguments) and
returns the hook result while preserving memory/global state;
`rvm-world-has-label?` probes exported hook labels and `rvm-world-active?`
reports whether a persistent world is loaded; `rvm-world-stop` destroys the
world VM. `rvm-debug-*` remains a separate machine. Runtime errors append the
mapped REAL source location when available and debug snapshots expose the
current source tuple; VM snapshot slot 12 is `(path line column)` or nil.

Bytecode version 2 added `bt`; version 3 added cells, closures and indirect
closure calls; version 4 added `eq`/`equal`; version 5 added strings/lists
operations; version 6 added runtime meta operations; version 7 added UTF-8 and
predicate helpers; version 8 added unary numeric math ops; version 9 added
file/source reading for the self-hosting bootstrap driver; version 10 added
direct/indirect tail calls and the host-call bridge; version 11 added argument
count/rest-list support for variadic compiled functions; version 12 added
multiple values, call-with-list, catch/throw and try-eval support; version 13
added `getargc` for `&optional` parameter prologues. Older binaries reject new
bytecode cleanly as an unsupported version. After rebuilding the C
VM, close and relaunch any running launcher/game process — hot reload replaces
REAL files, not the running C VM.

`rvm-run-silent` executes bytecode like `rvm-run` and returns printed values
without echoing them to stdout; used by the stage-2 bootstrap test.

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
and default bare names into `examples/asm/`. **Load** opens a picker of
`examples/asm/*.real` files while the path field still accepts typed paths.
The far-right **Registers & memory** inspector shows register values, set
memory cells, the data stack (top first, including frame locals) and printed
output. Clicking a line positions the VM before that line; **Debug**,
**Continue** and **Reset** single-step execution.

**Compile REAL** opens a compiler panel over the editor. The left pane is a
multiline high-level REAL editor (sample programs can be cycled with **Next
sample**); the right pane shows the generated `(asm ...)` instruction lines.
**Compile & Run** executes the program directly, and **Load into editor** places
the generated assembly into the normal editor/debugger as an unsaved file.
Press Enter for a newline, Ctrl+Enter to compile and run, and Escape to close.

## Frames and pointer-style memory

`call`/`ret` manages return addresses on a call stack. `enter N` records the
previous frame pointer, sets a new frame base and reserves N local slots on the
data stack. `ldl`/`stl` access locals by index (`0 .. N-1`); `leave` discards
the current frame locals/temporaries and restores the previous frame pointer.
Register values are not saved automatically by `call`; callers save what they
need with `push`/`pop`.

`ldr`/`str` treat a numeric register as a 0..1023 memory-cell address, allowing
pointer arithmetic with ordinary `lda`/`add`/`inc` instructions. `sta`/`ldm`
store their 16-bit address as a little-endian byte pair in the two low
operands, so existing 0..255 encodings remain byte-identical. Invalid or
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
              registers memory output stack)
```

- `registers`: 16 display strings for `r0`..`r15`
- `memory`: list of `(address "value")` for non-nil cells
- `output`: printed values so far
- `stack`: display strings for the data stack, top first. Current frame locals
  allocated by `enter` are included in stack order; an empty stack is `nil`.
- `line` is the next source line (mapped from a `(lines ...)` table emitted
  by the assembler); `last-line` is the instruction just executed
- `rvm-debug-to-line` runs from the start and stops before the requested source
  line (or before the next instruction after a label line)

The visual editor uses this for its far-right inspector: clicking a line shows
the state before that line executes, and **Debug / Continue / Reset** provide
single-step execution with `Continue` advancing one instruction. Stack entries
are displayed top-first (`#0` is the top of the stack).

## Minimal REAL expression compiler

`compiler/real_expr_compiler.real` compiles a growing subset of REAL:

- expressions: numbers, strings, `#t`, `#f`, `nil`, variables, unary `-`,
  variadic `+ - * /`, scalar `=`, structural `equal?`, numeric order
  comparisons `< <= > >=`, `not`, `and`, `or`, `if`, `cond`, `when`, `unless`,
  `begin`, `let`, `let*`, `letrec`, `set!`, `lambda`, `quote`,
  `quasiquote`/`unquote`/`unquote-splicing`, function calls (including calling
  closures/higher-order values), and core string/list/math builtins;
- program forms: `(define name expr)`, `(define (name args...) body...)`,
  top-level and local function definitions, `(define-macro ...)`/`(defmacro ...)`
  procedural macros, `(set! name expr)`, `(print expr)` and expression
  statements.

Booleans are real `#t`/`#f` values. Conditions follow REAL truthiness: only
`#f` and `nil` are false; numbers including `0` are truthy. String literals
compile to constants. `=` is variadic scalar equality (numbers, booleans,
strings, symbols; matching REAL, `nil` is not scalar-equal to itself);
`equal?` recursively compares data values including lists. Numeric order
comparisons `< <= > >=` compile to the VM's conditional branches and require
numeric operands. `and`/`or` short-circuit and return the last evaluated
value. `if` and `cond` compile to generated labels with the VM's `bt`
truthiness branch.

Core heap/GC-backed string and list operations are compiled directly to VM
opcodes: `string-append`, `string-byte-length`, `string-byte-take`,
`string-byte-drop`, `string-utf8-length`, `string-utf8-take`,
`string-utf8-drop`, `string-split-lines`, `list`, `cons`, `car`, `cdr`,
`null?`, `pair?`, `list?`, `length`, `nth`, `append`, `reverse`, `map` and
`filter` (via closure-generating compiler desugaring). Values are existing
REAL GC-managed values (strings, cons lists, cells and closures). Quoted data
(`quote`) compiles to a constant load, `quasiquote` compiles to runtime
`cons`/`append` construction (including nested quasiquote and splicing),
`when`/`unless` compile to branches, and runtime meta operations used by the
compiler itself are available: `write-to-string`, `gensym`, `error`,
`value-location`, `number?`, `string?`, `symbol?`, `boolean?`, `integer?`,
`floor`, `ceil`, `abs` and `sqrt`.

Compile errors raised while compiling forms parsed by `read-all` include source
line and column information (`... at line N, column M`). Code generation also
has simple-operand register fast paths: constants and local/global variable
operands load straight into `r1` instead of spilling through the data stack,
unary negation and numeric `+`/`*`/`-` chains are constant-folded, dead code
after unconditional `jmp`/`halt` is stripped, self-`mov` and jumps to the next
label are removed, and all-simple call arguments load directly into `r0`..`rN-1`
instead of spilling through the stack. Binary/order/equality/string/list
operations reuse the fast path where possible. Functions/expressions with no
nested lambdas or local closures use raw frame slots (no box/unbox/cell
overhead); only scopes that can be captured by a closure box their locals.

`rxc-compile` handles a single expression into this assembly, uses `r0`/`r1`
for expression values and the hybrid data stack for temporaries, leaves the
result in `r0`, prints it and halts:

```lisp
(load-file "compiler/rvasm.real")
(load-file "compiler/real_expr_compiler.real")
(rvm-run (rvasm-assemble (rxc-compile '(+ 2 (* 3 4)))))
```

`rxc-compile-program` supports sequential top-level variables, assignments and
top-level functions. Top-level variables are compiled as globals in VM memory
cells `0..1023` (`sta`/`ldm`) and are visible from every function. The compiler
defaults to a 256-global limit; call `(rxc-set-max-globals n)` with `1..1024`
to raise it (the BEAL adapter uses 1024 automatically). Parameters,
function-local `define`s and `let`/`let*` bindings use `enter`/`stl`/`ldl`/
`leave` frame local slots (up to 255 locals per frame). Scopes captured by
closures use mutable cells (`box`/`unbox`/`cellset`); in non-capturing functions
hot local slots are promoted to VM registers by the register allocator and the
rest spill to frame slots. `let` evaluates its initializers in the outer scope;
`let*` evaluates them sequentially; `letrec` and `letrec*` pre-box bindings and
initialize them sequentially. Inner bindings shadow outer locals and globals.
Function/lambda parameters support nested destructuring patterns like
`((a b) c)`, an `&optional` section whose entries are symbols (default `nil`)
or `(name default-expr)`, and a final `&rest rest` parameter. Optional default
expressions are evaluated left-to-right in the function environment when their
argument is omitted (they can reference earlier parameters and captured
variables) and are skipped when an argument is supplied. Calls set the argument
count via `setargc`/`tailcall`; optional prologues save it in a local slot with
`getargc`, and variadic prologues build rest lists with `restlist`. Destructuring,
optional-default and rest-list binding are lowered into frame prologue code.
Variadic and optional functions keep locals in frame slots to avoid clobbering
incoming argument registers.

Procedural macros are collected from top-level `define-macro`/`defmacro`
definitions and expanded before compilation. Macro parameters support
`&optional` defaults and `&rest`; macro bodies are evaluated by a
compile-time evaluator supporting
quote/quasiquote, list/string/math/predicate operations, `if`/`cond`/`let`/
`let*`/`lambda`, `map`/`filter`, `gensym` and `error`. This is non-hygienic:
use `gensym` in macro bodies for fresh names.

`define-syntax` with `syntax-rules` is also supported for top-level pattern
macros: literal lists, `_` wildcards, ellipsis (`...`) in patterns/templates,
rule ordering, arbitrary pattern values (including list forms), binder renaming
for introduced `let`/`let*`/`letrec`/`lambda` binders, definition-site
free-identifier hygiene, and binding-aware literal matching. Template-introduced
free identifiers are aliased to their definition-site top-level
function/global/builtin binding so use-site local variables cannot capture them;
quoted template data is left unchanged. A literal pattern identifier matches a
use-site identifier only when that identifier is not locally bound by
`let`/`let*`/`letrec`/`lambda` scopes, so shadowing a literal with a local
variable correctly falls through to another rule.

`lambda` and local function definitions compile to closures. A closure
captures the visible local cells by reference, so nested closures and outer
code share reads/writes (including `set!`). Local `(define (name args...) ...)`
definitions are recursive closures. Top-level function names are also
first-class values: using a top-level function name as an expression creates a
zero-capture closure while direct calls still use `call`. `letrec` pre-boxes
all binding cells before evaluating initializers, so mutually recursive local
lambdas work. Anonymous/higher-order calls evaluate the callee, push its
closure on the data stack, evaluate arguments, pop arguments into `r0`..`rN-1`
and execute `callr`; the callee loads captured cells with `getcapture`.

```lisp
(rxc-compile-program
  '((define (fact n)
      (if (<= n 1) 1 (* n (fact (- n 1)))))
    (define (classify n)
      (cond ((< n 0) -1)
            ((= n 0) 0)
            (else 1)))
    (define (offset n)
      (let ((base 10)
            (scaled (* n 2)))
        (+ base scaled)))
    (define (make-adder n)
      (lambda (x) (+ x n)))
    (define add5 (make-adder 5))
    (print (fact 6))
    (print (classify -5))
    (print (offset 5))
    (print (add5 3))))
```

Calling convention:

- Direct top-level calls evaluate arguments left to right, push them on the
  data stack, pop them into `r0`..`rN-1` and execute `(call name)`. Using a
  top-level function name as a value emits `(closure r0 name)` instead.
- Indirect closure calls evaluate the callee expression, push its closure,
  evaluate arguments, pop arguments into `r0`..`rN-1` and execute `(callr)`
  which pops the closure from the stack.
- The callee starts with `(enter slots)` and boxes/stores its parameters into
  cell slots with `box`/`stl`; lambda prologues load captured cells with
  `getcapture`/`stl`; the body leaves the return value in `r0`, then executes
  `(leave)` and `(ret)`.
- A global frequency-based allocator promotes hot local slots in unboxed
  functions/lambdas to `r3`..`r15`, using only registers at or above the
  function arity so parameter moves cannot clobber later argument registers.
  Unpromoted slots spill to frame slots. Used callee-saved registers are saved
  on entry and restored before `leave`; around calls with more than three
  arguments, all argument-written callee-saved registers `r3`..`r(N-1)` are
  saved on entry to the call and restored after it, so nested calls preserve
  outer frame/allocated values. Captured or boxed scopes remain frame-based.
- Calls in tail position compile to `tailcall`/`tailcallr` for all arities
  (0..16 arguments). Arguments are evaluated left-to-right onto the data stack;
  the caller restores its callee-saved registers, then the VM pops arguments
  into `r0`..`r(N-1)`, drops the current frame, and transfers control without
  pushing a call return address. Indirect tail calls also replace the active
  closure on the call-stack entry so a tail-called closure can load its own
  captures. Tail positions propagate through function/lambda bodies and
  `if`/`cond`/`let`/`let*`/`letrec`/`begin`/`and`/`or`/`when`/`unless`, so
  direct/indirect self-recursion and mutual recursion run at constant
  call-stack depth.
- Multiple values are supported with `values` and `call-with-values`: `values`
  packs multiple results into a `__multiple-values` entity (single value passes
  through), `valueslist` unpacks it, and `call-list` invokes a consumer closure
  with the unpacked argument list. `let-values` is lowered by the compiler to
  nested `call-with-values` forms.
- `catch`, `catch-result`, and `throw` use a VM catch stack that saves tag,
  handler target, call/frame/data-stack depths, and callee-saved registers.
  `throw` matches tags structurally, unwinds to the matching handler, restores
  saved registers/frame state, and resumes at the handler label with the thrown
  value in `r0`; unmatched throws fail as a VM error. `try-eval` and
  `try-eval-global` compile as host-call bindings to the C evaluator's dynamic
  evaluation fallback.
- Host bindings can be called directly with `(declare-host name arity)` at
  top level (ordinary source calls such as `(write-to-string x)` then compile
  to `hostcall`), or explicitly with the `(host-call name arg...)` special
  form. If a call name is not a compiled function/builtin, the compiler lazily
  inspects the active host environment's `(bindings)` list and resolves any
  matching host binding as a wildcard-arity host call; entity host bindings
  (`entity-create`, `entity-get`, `entity-set`) pass opaque REAL entity values
  through VM registers unchanged. The compiler checks declared arity, evaluates arguments into
  `r0`..`r(N-1)` (with callee-saved register preservation around >3-argument
  calls), and emits `hostcall name N`; the name is stored as a bytecode
  constant. The VM looks up `name` in the active host environment, requires a
  native builtin binding, invokes it with a REAL list of argument values, and
  leaves the result in `r0`. Missing bindings/native errors fail cleanly as VM
  errors. This is the bridge for engine/Anima bindings; manifest engine
  projects use it through `examples/lib/compiled_runtime.real`, while broader
  compiled engine/API coverage remains ongoing work.
- Calls may appear before top-level function definitions; all top-level
  functions and lambda bodies are collected and emitted after the main `halt`.
- Functions/closures see their parameters, their own local `define`s, `let`
  and `letrec` bindings, captured outer locals, plus top-level globals.
  Recursive functions work once they have a terminating conditional branch.
- Compile-time errors cover duplicate/unknown functions, wrong argument
  counts, duplicate parameters/locals/globals, unknown variables, malformed
  lambdas, malformed conditionals/comparisons and bad `let` bindings.

`tests/real_expr_compiler_test.real` differential-tests compiled expressions
against C-interpreter evaluation and checks programs with variables,
assignment, printing, globals, `let`/`let*`, locals, nested/forward/zero-argument
calls, comparisons, booleans, conditionals, recursion, lambdas/closures,
higher-order calls, captured mutation, recursive local functions, first-class
top-level functions, `letrec`, strings, scalar/structural equality, syntax-rules
hygiene, register allocation, caller/callee save behavior and spilling.

## Scope and next steps

The VM currently supports registers, arithmetic, print, halt, labels and
branches, conditional branches, truthiness branching (`bt`), direct memory
cells, indirect `ldr`/`str` addressing, `push`/`pop`, `call`/`ret`, mutable
cells, closures/indirect calls, frames/locals and debugger stepping. Values
are existing REAL values (numbers use double precision; booleans are `#t`/`#f`).

The shortlist and follow-up language items are implemented: self-hosting
operations, `map`/`filter`, UTF-8/string/list/math helpers, `quasiquote`/
`unquote`/`unquote-splicing`, `when`/`unless`, procedural `define-macro`/
`defmacro` macros, constant folding and constant-`if` branch selection,
simple-operand and call-argument register fast paths, dead-code stripping after
`jmp`/`halt`/`throw`, dead-write elimination, unboxed non-captured locals,
global local-slot register allocation with spilling, temporary-move coalescing
into adjacent operations, compile-time constant `not`/`and`/`or`/comparison/
division/scalar-equality folding (with short-circuit preservation), alias-label
jump threading, full direct/indirect tail-call lowering
with constant-depth recursion, a host-call binding bridge with top-level
`declare-host` declarations, and multi-file compilation via
`rxc-compile-files` (reads and combines source files in order, recursively
expanding top-level `(load-file "path")`/`(require "path")` forms with
path-deduplication) plus manifest-aware `rxc-compile-project` (loads the
standard `examples/lib/prelude.real` and `examples/lib/real_macros.real` into
the same seen set, reads `manifest.real` `files`/`entry` paths relative to the
manifest directory and compiles them in order). `compiler/real_build.real`
provides `rb-build-project-bytecode`, `rb-build-project-file`,
`rb-run-bytecode-file`, `rb-start-world-file`, and `rb-reload-world-file` to
compile, serialize, restore, call hooks on, and hot-reload `rvm-code` project
artifacts with `write-data`/`read-all`; it loads
`compiler/real_world_build.real`, which owns `rb-write-bytecode`,
`rb-load-bytecode`, the chunked bytecode serializer, and the engine-world
build/cache helpers. Compiled-world hooks (`update`, `render`, event
callbacks) execute through `rvm-world-call` with persistent globals/memory;
`rb-reload-world-file` rebuilds and restarts a world after source changes.
The engine bridge tries manifest projects on the compiled world path first:
`engine-compiled-launch` prefers a full compiled engine-bootstrap world
(`rb-build-engine-world-bytecode`: the REAL bootstrap, engine libraries,
events and project sources compiled as one bytecode world). The builder lives
in `compiler/real_world_build.real` (with `real_expr_compiler.real`/`rvasm.real`);
the native runtime compiles those modules into its ELF image and exposes
`rb-build-engine-world-cached` as a native dispatch binding, so it does not
load the compiler into the evaluator. The C-interpreter/headless path lazily
loads `compiler/real_build.real`. Full-world artifacts are cached under the
platform cache directory with a content/size source stamp (`engine-cache-path`
/ `engine-source-stamp`, `REDEN_CACHE_DIR` override); `REDEN_BUILD_ENGINE_WORLD=1`
builds or refreshes the cache, later fresh caches are reused automatically, and
`REDEN_ENGINE_WORLD_ARTIFACT` loads an explicit test artifact. When the full world is active, C invokes compiled
`engine-update`/`engine-render`/`engine-reload-project` labels directly, and
navigation/input/overlay logic runs in compiled REAL with no C-interpreter
dispatch. If no fresh full-world artifact is available, it falls back to the
project-only compiled world and then the C interpreter. After a project
compile failure, the fast path remembers the project as unsupported against
the compiler-only stamp (`.unsupported`) so editing/hot-reloading world files
does not retry a long compile on every save; set
`REDEN_FORCE_PROJECT_COMPILE=1` or remove the cache entry to retry. Project switches
requested from inside the compiled world are queued and handled by C between
frames. `define-persistent` is compiled as top-level initialization and
project hook functions take precedence over `events.real` null placeholders.
Watched project changes trigger rebuild/restart; single-file engine projects
still use the C interpreter path, and broader compiled engine/API coverage plus
automatic cache warming are the next steps. `rxc-compile-files`/`rxc-compile-project`
wrap top-level forms with source metadata, emit `(src ...)` annotations during
codegen, and preserve nested locations where unchanged so runtime errors and
debug snapshots report REAL file/line/column positions. Parameter
destructuring, `&optional` defaults, `&rest`, `letrec*`, multiple
values, conditions/catch/throw, `try-eval`, and prelude macros (`do`,
`restart-case`, `guard`, `let-values`) are covered by tests. Procedural macro
helpers can call top-level REAL functions during macro expansion. `tests/real_selfhost_test.real` compiles the
compiler with itself (stage-1 bytecode), compares stage-1 output to stage-0,
executes stage-1-compiled simple and recursive programs, and additionally
compiles `compiler/rvasm.real` with the stage-0 compiler and runs the resulting
self-hosted assembler to reproduce host assembler bytecode.
`tests/real_selfhost_stage2_test.real` uses `tests/selfhost_driver.real` to have
stage-1 read and compile the full compiler+driver source, then asserts the
resulting stage-2 bytecode equals stage-1 bytecode (fixed point).

## BEAL dialect proof of concept

`compiler/beal.real` treats BlueFountainEngine's BEAL as a dialect of the
REAL compiler: it sets a source root for relative `load-file`/`require`
resolution, prepends `<root>/beal/core.beal` and `<root>/beal/prelude.beal`
instead of the REAL bootstrap, compiles `.beal` files or `manifest.beal`
projects through `rxc-compile-source-paths-with-bootstrap`, assembles them
with `rvasm.real`, and runs the resulting bytecode through the existing
legacy VM and host-call bridge. Entry points: `beal-compile-file`,
`beal-compile-project`, `beal-build-file`, `beal-build-project`,
`beal-write-bytecode`, `beal-run-file`, `beal-run-project` and
`beal-run-bytecode` (plus `beal-compile-asm-*` for the intermediate assembly).
`tests/beal_compiler_poc_test.real` covers a fixture BEAL project; manual
smoke checks against BlueFountainEngine also compiled and ran its
`test/beal_inverse_parser.beal` and `test/beal_core.beal` with host entity and
`eval`/`load-string` bindings, and BFE's `&optional` libraries compile against
this adapter. Known POC limits: global slots are configurable up to 1024 cells,
and embedding the VM/host loop directly inside BFE is not implemented yet. Possible
future compiler work is automatic cache warming/incremental runtime
compilation (hot reload and `try-eval` without the C evaluator), broader
compiled engine/API coverage and single-file compiled launcher cutover,
cross-block constant propagation and loop optimizations, function inlining/dead
function removal, richer diagnostics and further VM/runtime performance
tuning.
Keep opcode numbers and encoding versioned; add instructions only when
exercised by tests.
