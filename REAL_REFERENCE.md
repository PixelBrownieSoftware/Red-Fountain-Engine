# REAL reference for people and AI coding assistants

REAL means **Red Energy Auxiliary Language/Lisp**. This self-contained
reference describes the RedFountainEngine implementation as of December
2026, not Common Lisp, Scheme, or a proposed language. It can be uploaded on
its own: paths below refer to files supplied by the engine, not additional
documents required to understand this reference.

**For an AI assistant:** use the documented forms and exact argument order;
do not invent Scheme facilities or undocumented APIs. Complete examples are
separate `.real` programs run from the engine root; shorter fragments only
illustrate forms. If a requested feature is not described, say it is
unverified rather than claiming support.
Running the examples still requires an installed/built copy of the engine and
its libraries; uploading this document does not provide the runtime.

## What to build

- Write game logic, state, UI policy, story rules and tools in `.real` files.
  The engine's C/SDL layer supplies platform operations.
- Run from the engine repository root. Relative `load-file` paths and examples
  below assume that working directory.
- Interactive projects normally define zero-argument `update` and `render`.
  The engine owns the window and render frame. Interactive updates are
  **event-driven**, not a fixed-rate game loop; do not assume periodic ticks.
- Build with CMake presets: `cmake --preset linux-debug` and
  `cmake --build --preset linux-debug --parallel`. Run
  `./build/linux-debug/game path/to/project.real`; running with no argument
  opens the project launcher. CMake is the single pipeline; there is no
  `build.sh` or `Makefile`.
- `./build/linux-debug/game --headless --ticks 1 path/to/project.real` loads
  the program, invokes `update` once per tick, then exits. Headless mode has no
  renderer; avoid drawing functions there. Use focused REAL headless checks
  and engine smoke tests.
- `./build/linux-debug/game path/to/project.real` runs an interactive project
  on the default compiled native REAL runtime with the C platform/render/input
  host bridge (no C interpreter evaluation); `--native-runtime` forces that
  path explicitly. `--real-host-loop`/`--real-runtime` opt into the C-hosted
  REAL loop/evaluator oracle, and `--c-host-loop`/`--legacy-host-loop` opt
  into the legacy C loop/bootstrap.
- Start external worlds with `--project /path/to/world` (a folder containing
  `manifest.real`) or through the launcher after choosing a Worlds folder with
  F3/click (opens the Load Worlds Folder browser tab; persisted per user;
  `REDEN_WORLDS_DIR` is the fallback when no folder has been saved). The
  launcher world workbench discovers worlds, offers inverse-parser
  `(id label predicate handler)` actions for launching, running discovered
  `tests/*.real` headlessly with inline pass/fail + error node/span reporting,
  and opening passive `.real` data files in the structural editor
  (themes/links/zones/etc.). F1 opens global commands including **Red Stone
  Forge**, an inverse-parser in-window compiler CLI for summarizing/compiling
  REAL source files or manifest projects to x86-64 assembly/ELF and assembling
  generated `.s` files. F4 (or F1 → REPL) toggles the engine-wide REAL REPL
  overlay in the launcher/any project; it evaluates forms in the live global
  environment with `load-string-global` and keeps session history. Project
  source files are listed in
  `manifest.real`; engine files use engine-root `load-file` paths, project
  data/assets use `(project-file "relative/path")`. Saves use the vessel API
  (`vessel-save`, `vessel-load`, `vessel-exists?`, `vessel-delete`,
  `vessel-path`, `vessel-directory`, `vessel-list`) and `.resvsl` files.
- REAL programs and `load-file` execute code with host permissions; they are
  not sandboxed. Inline C is retired, not an available language feature.
- Linux desktop/headless is tested. CMake presets exist for macOS, native
  Windows MSVC, Emscripten WebAssembly and headless RISC-V 64 (`linux-riscv64`
  with `gcc-riscv64-linux-gnu` and `qemu-riscv64`); renderer/mobile platforms
  are player-focused. Browser storage is temporary; browser builds preload only
  selected public engine content or one `REDEN_WEB_WORLD` at build time.

## Syntax and values

Expressions use prefix notation. `;` starts a line comment. Values include
numbers (double precision), strings, symbols, lists, booleans `#t`/`#f`,
`nil`, functions and mutable entities. `nil` and `#f` are false; everything
else, including `0` and `""`, is true. `nil` is also the empty list.

```lisp
(define score 5)
(define (update)
  (print score))
```

In headless mode this prints `5` per tick. `print` uses REAL's display
format, so strings appear quoted; do not use it as a data serializer.

```lisp
(+ 2 3)                         ; 5
(list "apple" "pear")           ; evaluated values
'(apple pear)                   ; quoted symbols, not function calls
(nth 0 (list "apple" "pear"))  ; "apple"; zero-based index
(if (> score 0) "yes" "no")
(if #f "yes")                  ; nil; else is optional
```

Strings use double quotes and support `\\`, `\"`, `\n`, `\r`, `\t`. A
source string literal has a 4095-byte decoded limit. Numeric source literals
use ordinary decimal notation; do not assume exponent notation works.
`;` line comments and nested `#| ... |#` block comments are supported, and
dotted pairs such as `(a . b)` read and write as cons tails.
Do not assume arbitrary Scheme/Common Lisp features exist. In particular,
there is no `set!`, `%`, or general module namespace/export system. Backtick
and comma forms are implemented as `quasiquote`, `unquote` and
`unquote-splicing`; `define-macro`/`defmacro` define macros in the current
environment.

### Evaluation model and special forms

An ordinary call evaluates its function expression and then evaluates each
argument before calling the function. User functions capture their defining
environment (lexical closures), require the declared number of arguments, and
evaluate their body from first expression to last. The last body expression
is the result. A parameter list may contain `&optional` parameters (symbol or
`(name default-expr)`), a final `&rest name`, and simple list destructuring
patterns in the required section: `(lambda ((a b) &optional (c 10) &rest rest) ...)`.
Macro calls receive their argument forms unevaluated and expand in the
caller's environment.

The following forms control evaluation instead of acting like ordinary
functions:

| Form | Shape | Behavior |
|---|---|---|
| `(quote value)` or `'value` | One value | Returns the value as data without evaluating it. |
| `(quasiquote template)` or `` `template `` | One template | Builds data from the template; `,expr` (`unquote`) evaluates one expression inside it and `,@expr` (`unquote-splicing`) splices a list. Nested quasiquotes track depth. |
| `(if test then [else])` | Two or three expressions | Evaluates the test, then exactly one branch. Without an `else`, a false test returns `nil`. |
| `(begin expr ...)` | Zero or more expressions | Evaluates expressions in order and returns the last result; an empty body returns `nil`. |
| `(define name value)` | Name and expression | Evaluates the expression and binds or replaces the name in the current environment. |
| `(define (name arg ...) body ...)` | Function signature and body | Defines a lexical function. Parameters must be unique symbols/patterns; `&optional`, `&rest name` and required-section destructuring patterns are supported. |
| `(define-persistent name value)` | Name and expression | Evaluates and binds the expression only if that name is not already defined in the current environment. It does not write to disk. |
| `(define-macro (name arg ...) body ...)` or `(defmacro ...)` | Macro signature and body | Defines a macro. Both `(defmacro (name args...) body...)` and `(defmacro name (args...) body...)` spellings are accepted. Macro arguments are raw forms; the body returns a form to evaluate in the caller's environment. |
| `(define-syntax name transformer)` | Name and transformer function | Evaluates `transformer` (normally `(syntax-rules ...)`) and defines a pattern macro under `name`. The transformer receives the full call form as data and returns a form to evaluate in the caller's environment. |
| `(define-module name (export sym ...) body ...)` | Module name, export list and body | Evaluates body in a private child environment and binds each exported value in the current environment as `name.sym`. Private helpers stay hidden. Exports may also be `(original alias)` pairs, which aliases a nested module export as `name.alias`. |
| `(lambda (arg ...) body ...)` | Parameter list and body | Creates an anonymous lexical function; `&optional`, `&rest name` and required-section destructuring patterns are supported. |
| `(let ((name expr) ...) body ...)` | Bindings and body | Evaluates every initializer in the surrounding environment (parallel binding), then evaluates the body in a child environment containing the bindings. Sibling initializers cannot refer to each other. |
| `(let* ((name expr) ...) body ...)` | Bindings and body | Like `let`, but evaluates each initializer in the growing child environment, so later initializers can refer to earlier sibling bindings (sequential binding). |
| `(letrec ((name expr) ...) body ...)` / `letrec*` | Recursive bindings and body | Pre-binds all names in a child environment before evaluating initializers, allowing local recursive and mutually recursive functions. |
| `(set! name expr)` | Symbol and expression | Evaluates `expr` and updates the nearest existing lexical binding of `name`, returning the new value. Fails if `name` is unbound. |
| `(cond (test expr ...) ...)` | Clauses with one or more result expressions | Evaluates tests in order; the first truthy clause evaluates its body expressions in order as an implicit `begin` and returns the last value. `else` is allowed only as the last clause. |
| `(and expr ...)`, `(or expr ...)` | Zero or more expressions | Short-circuit and return an operand value, not necessarily `#t` or `#f`. |

`define` is not assignment to a variable in an outer scope; it defines or
replaces a binding in the current environment. For mutable game state, keep an
entity in a binding and update its fields with `entity-set`. Lists are values:
to change one item, construct a replacement list and store it, rather than
expecting an in-place list mutation operation.

Strings and symbols are different types. Use strings for labels, IDs and
entity keys when passing data between systems; use symbols when quoting code
or representing symbol values. A quoted list such as `'(attack target)` is
data, not a function call.

```lisp
; let is parallel; let* allows sibling references.
(let ((a 2))
  (let ((b (+ a 1))) b))       ; 3
(let* ((a 2) (b (+ a 1))) b)   ; 3

; cond clauses may contain multiple result expressions.
(cond
  ((> score 0)
   (print "positive")
   "positive")
  (else "non-positive"))

; A macro built from quasiquote and rest arguments.
(defmacro (when test &rest body)
  `(if ,test (begin ,@body) nil))
```

Macros are expanded dynamically at evaluation time, so redefining a macro
affects subsequent evaluations and removes the need to recompile callers.
`define-macro`/`defmacro` macros are unhygienic by default; use `gensym` for
generated temporary names under those forms. `define-syntax` with
`syntax-rules` renames introduced local binders and resolves free identifiers
in the macro's definition environment (so caller-local shadowing does not
capture them). `(current-environment)` exposes the current environment as an
entity and `(syntax-alias env symbol)` returns a generated alias symbol for a
binding visible in that environment; the bootstrap's `syntax-rules` uses these
for free-identifier hygiene. Special-form names cannot be shadowed by macros.

## Functions, control and state

```lisp
(define (double x) (* x 2))
(define add-one (lambda (x) (+ x 1)))
(define (incremented value)
  (let ((next (+ value 1)))
    (if (> next 10) 10 next)))

(define (classify n)
  (cond ((< n 0) "negative")
        ((= n 0) "zero")
        (else (begin (print "positive") "positive"))))
```

`define` binds a name; functions have lexical closures. Function and `let`
bodies may contain multiple expressions; the last is returned. `let`
initializers are evaluated in the *outer* environment (parallel binding);
use `let*` when later initializers need earlier sibling bindings. `cond`
clauses may contain multiple result expressions and evaluate them like an
implicit `begin`. `else` must be the last clause. `and`/`or` short-circuit
and return operand values, not necessarily booleans. Parameter names in a
function must be unique. `&optional` parameters may have defaults
(`(name default)`), required parameters may destructure list arguments
(`(a b)`), and a final `&rest name` parameter binds remaining arguments as a
list.

```lisp
; let* allows sibling references; let keeps parallel semantics.
(let* ((a 2) (b (+ a 1)))
  b)                           ; 3
(let ((a 2))
  (let ((b (+ a 1)))
    b))                        ; 3
```

Use entities for state that changes:

```lisp
(define state (entity-create "counter"))
(entity-set state "count" 0)
(define (update)
  (entity-set state "count" (+ (entity-get state "count") 1))
  (print (entity-get state "count")))
```

`entity-create` takes one string; `entity-set` takes an entity, string key and
value, and returns the entity. `entity-get` returns the value or `nil` for a
missing key. To preserve a binding across supported reloads, use
`(define-persistent state (entity-create "counter"))`; it initializes only if
the current environment does not already contain that binding. Preserve any
separate initialization with `define-persistent` too. This is not a disk save,
and individual project reload strategies may recreate environments.

For persistent state, prefer a small number of named entities with explicit
string keys. Store lists and scalar values in them; put behavior in functions
that accept the relevant entity or values as arguments. This makes ownership
and state changes visible, and avoids treating a runtime entity or function as
portable save data.

## Core functions

- Arithmetic: `+`, `-`, `*`, `/`; comparisons: `=`, `<`, `>`, `<=`, `>=`.
  Ordering comparisons take numbers; `=` also compares same-typed scalar
  strings, booleans and symbols. Use `equal?` for structural list equality.
- `list`, `cons`, `car`, `cdr`, `length`, `reverse`, `append`, `nth`,
  `map` and `filter`. Lists passed to list utilities must be proper lists.
  `(nth index list)` returns `nil` when the index is beyond the end.
  `(map function list)` applies a one-argument function; `(filter predicate
  list)` retains elements for which its one-argument predicate is truthy.
  `(car list)` and `(cdr list)` access the first and remaining elements;
  `(cons value list)` prepends.
- `not`, `null?`, `pair?`, `number?`, `integer?`, `string?`, `symbol?`,
  `callable?`, `eq?` and `equal?`. `eq?` is object identity; `equal?` compares
  scalars and proper lists structurally, not entities. `callable?` is true for
  closures/functions and recognized native builtins/externals, false for other
  values. The rsfrg native runtime implements `filter` and `callable?`.
- `string-append`, `string-byte-length`, `(string-byte-take text count)`,
  `(string-byte-drop text count)`, `(string-byte-slice text start end)`,
  `(string-byte-code text index)`, `(string->number text)`,
  `(string->symbol text)`, `string-utf8-first-char`,
  `string-utf8-rest`, `string-utf8-pop`, `string-utf8-codepoints`,
  `string-utf8-length`, `(string-utf8-take text count)`,
  `(string-utf8-drop text count)` and `(string-split-lines text)` (returns a
  list of lines without trailing newline characters). `string-byte-code`
  returns the unsigned byte at `index` or `nil` past the end;
  `string-byte-slice` copies the byte range `[start, end)` (clamped to the
  text length); `string->number` parses a complete finite decimal number or
  returns `nil` (the freestanding rsfrg runtime parses integer fixnums
  and decimal/exponent float values and returns `nil` for invalid or
  non-finite inputs); `string->symbol` creates a symbol named by the text.
  Byte slicing can split UTF-8; use UTF-8 helpers for character operations.
  `(string-utf8-first-char text)` returns the first code point as a string;
  `(string-utf8-rest text)` removes it and requires nonempty text.
  `(string-utf8-pop text)` removes the last code point, not necessarily a
  whole user-perceived character (empty text stays empty).
  `string-utf8-codepoints` returns numeric code points. Length, take and drop
  validate the whole string. Their slice counts must be nonnegative integers;
  counts beyond the length take the whole string or drop it entirely. The
  rsfrg native runtime implements `string-utf8-pop`,
  `string-utf8-rest` and `string-utf8-codepoints`.
- `(error "message")` reports an evaluation failure. Errors are not normal
  `nil` results; do not depend on unsupported exception handling.
- `(macroexpand form)` repeatedly expands macro calls at the head of `form`
  using the current environment and returns the expanded form. `(gensym)` or
  `(gensym "prefix")` returns a fresh unique uninterned symbol for macro
  temporaries; in the rsfrg native runtime gensyms are GC-reclaimable and do
  not grow `symbol-count`.
- `(eval form)` evaluates a data form in the current environment;
  `(eval-global form)` evaluates in the global environment. `(read-data
  "text")` parses one REAL expression from a string; `(read-all "text")`
  parses all forms and returns them as a list; `(load-string "text")` parses
  and evaluates a sequence of forms, returning the last value;
  `(load-string-global "text")` does the same in the global environment.
  `(apply fn list)` applies a callable to an argument list.
  `(read-data-file path)` remains the file-based passive reader.
- `(try-eval form)` evaluates `form` safely without poisoning surrounding
  evaluator state. It returns a structured result list
  `(ok value-or-message kind file line column)`: for success `ok` is `#t` and
  the second element is the value; for failure `ok` is `#f`, the second
  element is the error message, and `kind`/`file`/`line`/`column` carry error
  context. `(try-eval-global form)` is the global-environment variant.
  Syntax errors report `kind` `"syntax"`; loaded strings report `"eval"`;
  runtime errors report `"runtime"` and include source line/column where known.
- `(macro? value)` tests whether a value is a macro. `(special-form? symbol)`,
  `(special-forms)` and `(special-form-info symbol)` expose evaluator syntax
  metadata (`special-form-info` returns `(min-args max-args)`, with `-1`
  meaning unbounded). `(value-location value)` returns the `(line column)` of
  a parsed value, or `nil` when it has none. `(bindings)` returns visible
  binding symbols (pass a truthy argument for the current environment only).
- `(values expr ...)` produces multiple values; zero/many values are wrapped
  internally, while a single value is returned directly.
  `(call-with-values producer consumer)` invokes `producer` with no arguments
  and passes all produced values as arguments to `consumer`. `let-values`
  uses this mechanism.
- The bootstrap loads `examples/lib/real_macros.real` (`when`, `unless`,
  `case`, `do`, `let-values`, `let-destructure`, `guard`, `assert`,
  `assert-equal`), `examples/lib/syntax_rules.real` (`syntax-rules` with
  pattern matching, ellipsis, literals and renaming of introduced local
  binders), and `examples/lib/prelude.real` (list helpers such as `caar`,
  `cadr`, `member`, `assoc`, `for-each`, `foldl`, `foldr`, `compose`,
  `identity`) — all written in REAL, not C.
- Tail calls in function bodies through `if`, `begin`, `cond`, `let`, `let*`,
  `letrec`, `letrec*`, `and`, `or`, macro expansion and function application
  are evaluated iteratively by the evaluator's tail loop.
- Non-tail evaluation has a recursion-depth limit (8192 nested
  evaluator/apply frames) that reports `"Recursion limit exceeded"` instead of
  overflowing the C stack.
- `(catch tag thunk)` invokes `thunk` and returns its value unless
  `(throw tag value)` raises a matching dynamic condition. `(catch-result tag
  thunk)` returns `(#t value)` for normal completion or `(#f thrown-value)` for
  a caught condition. Uncaught throws report the `"condition"` error kind.
  `restart-case`, `invoke-restart`, and `guard` are REAL macros/functions built
  on these primitives.
- `examples/lib/pretty.real` provides `pretty-data` and `pretty-source` for
  normalizing S-expression formatting. Nested modules can be re-exported with
  `(export (original alias))` entries in `define-module`.
- Runtime error locations come from parsed value positions: the evaluator
  updates its source context from each nested expression and reports the
  innermost form position with the active file context.

## Engine-provided operations

Availability depends on the host and enabled modules; these are not all
interpreter-global functions.

- `(load-file "path.real")` reads and evaluates code in the current
  environment each time. `(require "path.real")` is load-once with a
  **process-wide** canonical-path cache, not a per-project namespace; avoid
  assuming it reloads into a fresh environment. Paths are relative to the
  process working directory.
- `(file-read path)`, `(file-read-lines path)`, `(file-write path text)`,
  `(file-write-bytes path bytes)` (writes a proper list of integer bytes 0..255
  as raw binary), `(file-exists? path)`, `(file-directory? path)`,
  `(file-delete path)` and `(dir-list path)` come from the file-I/O module.
  The interactive native host also provides `(file-append path text)` for
  appending without a read/rewrite cycle; other hosts may not define it, so
  guard it with `try-eval` or a fallback. Check results. In
  particular, `file-read-lines` and `dir-list` can return `nil` for either
  failure or an empty result. The freestanding rsfrg native runtime accepts
  raw `file-read` inputs up to 64 MiB; the C-hosted interpreter reads
  NUL-terminated text, so binary payload/host files should be handled with the
  native `redstone` CLI commands.
- `(read-data-file path)` parses one passive REAL expression without
  evaluation. Validate its shape. `(write-data value)` serializes supported
  data; `(write-to-string value)` is for display, not lossless persistence.
  Runtime entities/functions are not a portable data schema. The rsfrg native
  runtime implements `write-data`/`read-data-file` for passive data (escaped
  strings, bytes, numbers, symbols, booleans, nil, proper/dotted lists and
  reader quote forms), and its headless host helpers also cover
  `project-file`, manifest-rooted top-level `load-file`, entities,
  `entity-create`/`entity-get`/`entity-set`, `for-each`, UTF-8
  length/first/take/drop, and deterministic `random-u32` (seed 1 LCG).
  Host helpers also include `(engine-world-project-entries)` (scan the
  `REDEN_WORLDS_DIR` roots), `(engine-world-project-entries-in directories)`
  (scan an explicit directory or list of directories), and
  `(engine-user-config-path name [create-directory])` (platform user config
  path; `REDEN_CONFIG_DIR` overrides the base). The native runtime also exposes
  GC diagnostics `(heap-used)`, `(heap-allocated)` (cumulative allocator
  requests), `(heap-live)`, `(gc-count)` and `(gc-collect)`.
- Console primitives: `(console-write text)` writes raw text to stdout
  (without quotes or a newline) and flushes; it returns `#t`/`#f`.
  `(console-read-line)` or `(console-read-line prompt)` writes an optional raw
  prompt and reads one line from stdin, stripping CR/LF and returning `nil` on
  EOF. They are available in all host modes; `--cli`/`--arc` (the Arbiter Reden
  Command) loads the project and calls top-level `(console-main)` once.
- `arbiter/real/cli_menu.real` adds reusable line-oriented menus for the
  Arbiter Reden Command (loading `inverse_parser.real` and
  `interactive-fiction/core.real`):
  - Options are `(id label [alias ...])` records. `cli-menu-format-options`
    renders numbered lines (including multi-digit numbers).
    `cli-menu-resolve options line config` returns `(selected id)`, `(cancel)`,
    `(help)`, or `(error message)` and accepts a number, exact ID/label/alias,
    or unique prefix; config entries include `(case-insensitive #t/#f)`,
    `(prompt "> ")`, `(help "...")` and `(command-prefix "Command: ")`.
  - `cli-menu-select` / `cli-menu-select-config` prompt until a valid choice
    or EOF (`nil`), returning `"@cancel"` for cancellation and printing
    validation errors before re-prompting. `cli-menu-select-refresh` /
    `cli-menu-select-refresh-config` take a zero-arg options provider and
    refresh/redisplay if options change after input (stale-option guard).
  - `cli-menu-controller` / `cli-menu-controller-config` run an
    interactive-fiction controller menu loop with multi-slot completion,
    numbered/prefix selection, `@back`, `@execute`, cancellation/EOF, help,
    handler-message output and stale-menu refresh; `?`/`help`, `@back` and
    `@execute` are recognized shortcuts when not shadowed by an option ID.
- `bit-and`, `bit-or`, `bit-xor`, `bit-not`, `bit-shl`, `bit-shr` are integer
  bitwise primitives (two arguments except unary `bit-not`; shift counts are
  `0..62`; `bit-shr` is an arithmetic right shift and `bit-not` returns the
  two's-complement complement). They are available in the C-hosted oracle,
  REAL evaluator and freestanding rsfrg native runtime.
- `sin`, `cos`, `tan`, `atan2`, `sqrt`, `pow`, `floor` are host math functions. `floor` accepts one finite number (the rsfrg native runtime supports fixnum and boxed binary64 float numbers and implements `floor`/`sqrt` for both).
  `random-u32` is seeded by the game host. Headless supports `--seed`,
  `--step-us`, `--duration-us`, `(simulation-time-us)` and
  `(simulation-step-us)`; a duration must be an exact number of fixed steps.
- Input includes `key-held?`, `key-pressed?`, `key-released?`,
  `mouse-button-held?`, `mouse-button-pressed?`, `mouse-button-released?`,
  mouse position/wheel and clipboard functions. Gamepad polling is not part of
  RedFountainEngine; gamepad support belongs to BlueFountainEngine. Named
  key/mouse constants are defined by `(load-file "examples/lib/input.real")`.
  The bootstrap provides `(engine-action-pressed? "menu-up")`, `"menu-down"`
  and `"menu-confirm"`, configured in `examples/config/keybindings.real`.
- Input signatures include `(key-pressed? KEY-ENTER)`,
  `(mouse-button-pressed? MOUSE-LEFT)`, `(mouse-pos)` returning `(x y)`,
  `(mouse-wheel-y)`, `(clipboard-get-text)` and `(clipboard-set-text text)`.
  `key-held?`, `key-repeated?`, `mouse-button-held?`,
  `mouse-button-released?`, `mouse-x` and `mouse-y` follow the same naming
  pattern. Key and mouse constants come from the input library. `(input-events)`
  takes no arguments and returns the ordered list of events consumed since the
  previous call; each event is a list whose first item is a string such as
  `"key-pressed"`, `"mouse-button-pressed"` or `"window-resized"` followed by
  numeric or text details. Input and clipboard access require the interactive
  backend.
- `(input-text-mode #t)` starts platform committed text input for the focused
  window (SDL text input or X11 XIM/UTF-8); pass `#f` on blur. `(input-text)`
  returns this frame's UTF-8 committed text and `(key-repeated? code)` reports
  repeat edges. Overflow and unavailable text input report errors. `KEY-LGUI`
  and `KEY-RGUI` identify Command/Super. Browser system-clipboard paste was
  unavailable in the tested build; a native accessibility bridge is not
  implemented.
- Renderer primitives are renderer/driver-agnostic: REAL enqueues commands into
  a C-side command buffer and the active driver executes them at frame end.
  The window/event/input platform backend (`SDL`, `X11` or `HEADLESS`) and
  renderer driver are chosen at build time; REAL draw/UI code does not change. The
  generic draw names are `(draw-clear r g b a)`,
  `(draw-rect x y w h r g b a filled)`,
  `(draw-line x1 y1 x2 y2 r g b a [thickness])`,
  `(draw-text text x y r g b a scale)`, `(draw-texture handle x y width height)`,
  `(draw-texture-region handle sx sy sw sh x y width height)`,
  `(draw-push-clip x y width height)` / `(draw-pop-clip)` (nested clip stack),
  and `(draw-push-transform tx ty [rotation [scale-x [scale-y]]])` /
  `(draw-pop-transform)` (nested affine translate/rotate/scale stack).
  Frame/lifecycle helpers for explicit hosts are `(display-begin-frame)` / `(display-end-frame)`,
  `(display-present)`, `(display-submit)`, `(display-init width height title)`,
  `(display-shutdown)` and `(display-available?)`. Driver capabilities use
  `(measure-text text scale)`, `(display-mouse-pos)`, `(display-size)`,
  `(display-set-size width height)`, `(display-set-cursor name)`,
  `(display-load-texture path)`, `(display-load-palette-texture path swaps)`,
  `(display-gradient-atlas)`, `(display-free-texture handle)`,
  `(display-image-size path)` and `(display-image-pixel path x y)`.
  The older `renderer-*` names (`renderer-clear`, `renderer-draw-rect`,
  `renderer-draw-line`, `renderer-draw-text`, `renderer-draw-texture`,
  `renderer-draw-texture-region`, `renderer-load-texture`, `renderer-mouse-pos`,
  `renderer-size`, `renderer-set-size`, `renderer-set-cursor`,
  `renderer-available?`, frame helpers and texture helpers) remain as
  compatibility aliases through the same command buffer. `draw-image` and
  `draw-image-region` alias `draw-texture`/`draw-texture-region`.
  Colours are 0–255; rectangle `filled` is numeric 1/0.
  `display-set-size` requires bounded integer dimensions (width 320–7680,
  height 240–4320). `display-set-cursor` accepts `"default"`, `"ew-resize"`,
  `"ns-resize"`, `"nwse-resize"`, `"nesw-resize"` or `"move"` and returns
  `#t`/`#f`. Renderer functions need the enabled interactive backend. In
  headless/CLI builds the renderer module is skipped; draw calls report clean
  errors/false until a driver is attached.
  `examples/lib/shapes.real` builds presentation helpers on top:
  `ui-draw-line`, `ui-draw-dashed-line`, `ui-draw-dotted-line`,
  `ui-draw-polyline`, `ui-draw-quadratic-curve`, and the
  `ui-line-solid`/`ui-line-dashed`/`ui-line-dotted` styles.
- `(display-load-texture path)` returns a numeric handle or `nil`;
  `(draw-texture handle x y width height)` draws the entire image centered on
  `(x y)`. Optional `rotation scale-x scale-y` rotate around that centre in
  radians and scale the image. Positive angles rotate clockwise.
  `(display-free-texture handle)` releases it. Numeric zero is truthy:
  use `(if handle ...)`, not a C-style zero check.
- Sound is not part of RedFountainEngine; the former SDL3/REAL sound module
  was moved to the separate BlueFountainEngine project. Do not expect
  `sound-*` builtins here.
- `(draw-texture-region handle sx sy sw sh x y width height)` draws a
  pixel-art source rectangle at a **top-left** destination, using nearest-neighbor
  scaling. Optional trailing booleans `flip-x flip-y` flip the source region;
  an optional final rotation in radians rotates around the destination centre.
  Rotation can also be supplied alone, without the flip booleans. Positive
  angles rotate clockwise. For example:
  `(draw-texture-region sheet 0 0 32 32 100 100 64 64 #t #f 1.5708)`.
  It returns `#f` for a missing handle, out-of-bounds source or invalid
  dimensions. `(display-image-pixel path x y)` reads original `(r g b a)`
  bytes from a PNG/image and reports invalid paths or coordinates. It caches
  the last decoded path and checks file metadata before reuse. Size, timestamp
  or file identity changes invalidate the cache; unchanged metadata cannot
  guarantee detection of every possible change. Existing textures are not
  automatically reloaded.
  `(display-image-size path)` returns `(width height)` in pixels.
  `(display-load-palette-texture path swaps)` loads a texture with
  exact RGB replacements; each item of `swaps` is `(from-r from-g from-b to-r
  to-g to-b)` with integer components 0–255. Alpha is preserved, matching is
  against the original image, first matching swap wins, and the limit is 64.
  The caller must free handles; a freed handle must not be used again, since
  its slot can be reused. Avoid loading on every rendered frame.
- The game reads a font file path from `REDEN_GAME_FONT` on startup (requires
  SDL3_ttf), warning and falling back if it cannot be opened. The separate
  structured editor uses `REDEN_UI_FONT` or `--font PATH`. Browser builds
  cannot select arbitrary files from the host operating system this way.
- Load `examples/lib/text-ui.real` then `examples/lib/colour-picker.real` for
  reusable REAL HSV controls. `colour-rgb-hsv` accepts `(r g b)` bytes and
  returns `(h s v)`, with hue in `[0,6)` and saturation/value in `[0,1]`.
  `colour-hsv-bytes` converts back to integer bytes.
  `(colour-picker-draw x y size h s v)` draws the square and hue strip;
  `(colour-picker-rgb-gradient channel x y width height)` draws a red, green,
  or blue gradient for channel 0, 1, or 2. These draw helpers lazily create
  and retain the procedural gradient atlas texture (`renderer-gradient-atlas`)
  for the renderer's lifetime; no PNG asset is required.
  `colour-picker-sv-at` and `colour-picker-hue-at` translate pointer
  coordinates. The caller owns focus, drag state and applying a colour.
- `examples/lib/html_ui.real`, loaded after `arbiter/real/ui.real` and
  `examples/lib/text-ui.real`, provides lightweight HTML-like elements and
  flow layout on the renderer-neutral draw commands. Build documents from
  `(html-heading level content)`, `(html-paragraph content)`,
  `(html-div blocks)`, `(html-list items)`, and inline `(html-text text)` /
  `(html-span text)`, `(html-link id label)`, `(html-button id label)`,
  `(html-code text)` and `(html-mark text)` elements. `(html-layout document
  x y width scale)` wraps text and returns a layout; `(html-layout-blocks
  layout)`, `(html-layout-segments layout)`, `(html-layout-height layout)`,
  and the `html-block-*` / `html-segment-*` accessors expose geometry and
  plain text. Create a stateful view with `(html-view-create)` and route
  pointer events through `(html-on-mouse-move view layout mx my)`,
  `(html-on-mouse-pressed view layout button mx my)` and
  `(html-on-mouse-released view layout button mx my)`. Releasing a click on
  an untouched link or button returns `(link id)` or `(button id)` (inspect
  with `html-key-tag` / `html-key-id`); clicking elsewhere clears focus and
  selection. `(html-focus-next view layout)` / `(html-focus-prev view layout)`
  cycle clickable elements for host keyboard binding (Tab/Shift+Tab) and
  `(html-activate-focused view)` returns the focused clickable key (Enter).
  Dragging highlights text across blocks; `(html-selection-text view layout)`
  returns code-point ranges as plain text, `(html-copy-selection view layout)`
  copies via the platform clipboard, and `(html-clear-selection view)` clears
  it. `(html-paint view layout)` draws elements, hover/active/focus and
  selection highlights. This is a small passive layout/hit-test layer, not a
  DOM, CSS parser or OS accessibility bridge. See
  `examples/game/html_ui_demo.real` for an interactive demo.
- `examples/lib/search-bar.real`, loaded after `input.real`, `ui.real`,
  `text-ui.real` and `editable-field.real`, provides a reusable search field:
  `(sbar-create max-bytes)`, `(sbar-text bar)`, `(sbar-set-text bar text)`,
  `(sbar-clear bar)`, `(sbar-focused? bar)`, `(sbar-set-focus bar focused)`,
  `(sbar-handle-key bar key)`, `(sbar-handle-text bar text)`,
  `(sbar-click bar x width scale mx)`, `(sbar-draw bar x y width height scale
  bg-colour fg-colour placeholder)`, `(sbar-match? query text)` (case-insensitive
  substring) and `(sbar-filter query items label-fn)`. The caller routes
  `on-text-input` to `sbar-handle-text` while focused; `sbar-set-focus` calls
  `input-text-mode`.
- `examples/lib/editable-field.real`, loaded after input, UI models and
  `text-ui.real`, provides `(edit-field initial-text max-bytes accepts?)`,
  `edit-text`, `edit-select`, `edit-replace`, `edit-handle-keys`,
  `edit-hit-offset` and `edit-draw`. The validator takes a string; the host
  routes pointer gestures, calls `input-text-mode` on focus/blur, and handles
  rejection (`edit-handle-keys` returns `#f`). The single-line field supports
  UTF-8 selection, clipboard shortcuts, horizontal scrolling and bounded
  undo/redo; cluster deletion is approximate, not full Unicode segmentation.
- `source-forms` and `source-spans` inspect source spans;
  `examples/lib/source.real` builds source-preserving edits and a structural
  form tree on top (`source-tree`, `source-node-start/end/text/children`,
  `source-node-at`, `source-node-parent`, next/previous sibling helpers,
  `source-replace-node`, `source-line-column`).
- `arbiter/real/reality.real` provides the REALITY document model and scratch
  REPL in REAL: `reality-doc-open`, `reality-doc-set-source`,
  `reality-doc-replace-form`, `reality-doc-insert-after`,
  `reality-doc-delete-form`, `reality-doc-replace-node`, undo/redo, save,
  reload, selected-form evaluation, `reality-repl-eval` and structured results.
  The workflow is exercised by `tests/reality_test.real`, not a standalone
  editor application. `examples/lib/format_migrate.real` contains versioned
  data migrations (`format-migrate`, `format-migrate-layout`).
- `arbiter/real/syntax.real` is the shared syntax metadata source for REAL
  tooling; it combines runtime `special-forms`/`special-form-info` with builtin
  arities and literals.

### File data versus code

A file containing `("score" 5)` is passive data; `read-data-file` returns
the list without executing it. By contrast, `load-file` evaluates forms and
must only load trusted code. Use simple lists/scalars for saves, not entities
or functions. This example overwrites `save.real` in the current directory;
only run it where writing that file is intended:

```lisp
(define (save-score path score)
  (if (file-write path (write-data (list "score" score)))
      #t
      (error "Could not write score")))

(define (load-score path)
  (let ((data (read-data-file path)))
    (if (and (pair? data) (equal? (car data) "score")
             (= (length data) 2) (number? (nth 1 data)))
        (nth 1 data)
        (error "Invalid score file"))))

(define (update)
  (save-score "save.real" 5)
  (print (load-score "save.real")))
```

`file-write` returns `#t`/`#f` and overwrites the destination; it is not an
atomic save. A read or parse failure may produce `nil`, which is also valid
empty-list data. Never evaluate data to load it, and reject unexpected shapes.

### Building a reusable game system

REAL game systems are assembled from ordinary functions, data lists, and
entities; a new mechanic does not need a dedicated C builtin. A useful shape
for an encounter or other turn-based system is:

1. Keep the changing encounter state in an entity: actors, stats, current
   order, available resources, and outcome.
2. Represent action definitions as data, and write predicates that decide
   whether each action is currently available. Predicates used to offer
   choices should be pure because a menu may ask for them more than once.
3. Build the offered menu from the current state. Do not let the renderer
   decide game rules.
4. On confirmation, validate the chosen action against the current state,
   apply its effects, and update the order or outcome.
5. Render a view of the state; keep drawing separate from state transitions.

This same structure can describe attacks, negotiation, intimidation, enemy
actions, or an objective encounter. The important distinction is between
**offering a legal choice** and **resolving its effects**: a choice can become
stale if the world changes, so validate again at commit time.

`examples/game/turn_rpg.real` is a worked, visible prototype of this style. It
stores character and encounter state in entities, describes available
commands with inverse-parser words and rules, filters those choices with
predicates, and resolves the chosen command in REAL functions. It also
demonstrates defining stat schemas as data. It is intentionally small: it has
one player and one enemy, and its turn resource uses fractional action units;
it is not a reference implementation of a full speed-order system.

The engine host supplies callbacks and platform operations. Put game-specific
policy—what actions mean, how stats work, which actor acts next, and what
success or failure changes—in REAL. Keep C/native code for capabilities
exposed by the host, such as input, files, rendering and audio.

### Headless simulations

```sh
./build/linux-debug/game --headless --seed 42 --ticks 10 examples/game/main.real
./build/linux-debug/game --headless --step-us 10000 --duration-us 100000 examples/game/main.real
```

Tick numbering starts at 0. Defaults are one tick, seed 1 and 16667
microseconds per step. `--step-us` must be 1 through 1000000; duration must be
a whole number of steps and cannot be combined with `--ticks`. Options are
unsigned 32-bit integers. Given the same inputs and seed, `random-u32` provides
a reproducible sequence, provided the program itself is deterministic.
Headless does not initialize SDL input, renderer or file watching;
`update` errors produce a nonzero exit. These are simulation ticks, not
wall-clock delays. The engine does not automatically snapshot world state.

### Arbiter Reden Command console projects

Run a project or standalone `.real` file with `--cli` (or `--arc`). The engine
loads it normally, invokes `(console-main)` once, and exits 0 when it returns;
a missing hook or `--headless` combination exits nonzero.

```sh
./build/linux-headless/game --cli --project path/to/world
printf 'Ada\n' | ./build/linux-headless/game --cli path/to/project.real
```

```lisp
(define (console-main)
  (console-write "Name? ")
  (let ((name (console-read-line)))
    (if (null? name)
        #t
        (console-write (string-append "Hello, " name "!\n")))))
```

Engine boot/reload diagnostics go to stderr in console mode so stdout contains
only project output. The first version is line-oriented only: no ANSI/TUI,
raw mode, or live reload during `console-main`; `console-read-line` returns
`nil` on EOF.

### Complete interactive example

Save as a separate `.real` file and run it without `--headless`. Press Up or
Down; the value is rendered in a window. Event-driven input changes state
only when an event arrives, not at a fixed frame rate.

```lisp
(define counter (entity-create "counter"))
(entity-set counter "value" 0)

(define (update)
  (if (engine-action-pressed? "menu-up")
      (entity-set counter "value" (+ 1 (entity-get counter "value"))))
  (if (engine-action-pressed? "menu-down")
      (entity-set counter "value" (- (entity-get counter "value") 1))))

(define (render)
  (draw-clear 0 0 0 255)
  (draw-text
    (string-append "Count: " (write-to-string (entity-get counter "value")))
    40 40 255 255 255 255 1))
```

`render` runs within the engine-owned frame; do not call frame
begin/present yourself. Draw calls enqueue renderer-neutral commands that the
active driver executes at frame end. Text is rendered as one colour per draw
call. Use `(measure-text "text" 1)` to obtain `(width height)` in pixels.

## Existing REAL libraries

Load only what a project uses:

```lisp
(load-file "arbiter/real/ui.real")
(load-file "arbiter/real/inverse_parser.real")
(load-file "examples/lib/text-ui.real")
```

- `arbiter/real/ui.real`: UI state models, menu selection, text fields and
  selection helpers. `examples/lib/text-ui.real`: text measurement, wrapping,
  UI drawing and mouse hit testing on top of the renderer.
  `examples/lib/panel_layout.real` adds draggable/resizable panel layouts;
  `examples/lib/vertical_slice_ui.real` (loaded after text-ui and panel_layout)
  provides the shared purple/blue palette, panel/button chrome, header layout
  button, default panel rects and map geometry/zoom-control helpers
  (`vsu-`-prefixed). `examples/lib/piece_editor.real` (loaded after input, ui,
  text-ui, editable-field and vertical-slice-ui) provides a reusable modal
  editor for `(id kind label description)` text pieces: `pe-read`/`pe-write`
  persist overrides in a passive project file, `pe-open`/`pe-close` manage the
  editor, `pe-key`/`pe-text`/`pe-click`/`pe-wheel` route input, and
  `piece-editor-draw` renders it; the world sets `piece-editor-on-change` to
  refresh live content after save.
- `examples/lib/bnumber.real`: bounded numbers in -1..+1 and Storytron/SWAT
  Blend helpers (`bn-clamp`, `bn-blend`, `bn-move`, `bn-sum`, `bn-diff`,
  `bn-decay`, `bn-positive`, `bn-band`).
- `arbiter/real/runtime.real` is the REAL-owned bootstrap entry: reads
  `examples/config/engine.real`, loads keybindings, global commands and
  `red_fountain_pull.real`, then provides `(runtime-bootstrap)` (calls
  `engine-start`) and `(runtime-bootstrap-update)`. The C host runs it with
  `--real-runtime`. `arbiter/real/runtime_host.real` defines the REAL-owned
  interactive host loop `(runtime-host-loop)` and reload/bootstrap/update
  policy; desktop interactive runs now default to the native REAL runtime,
  while `--real-host-loop`/`--real-runtime` select the C-hosted evaluator loop
  and `--c-host-loop`/`--legacy-host-loop` keep the legacy C loop. These paths
  expose thin host driver builtins:
  `(host-platform-name)`, `(host-running?)`, `(host-poll-events)`,
  `(host-wait-events timeout-ms)`, `(host-render-frame-begin)`,
  `(host-render-modules)`, `(host-render-frame-end)`,
  `(host-poll-file-changes)` and `(host-process-pending-launch)`. The
  `RuntimeHostLoopSdlTest` probe runs the loop through the SDL dummy backend,
  verifies default native selection, explicit `--real-host-loop`, and the
  legacy C-loop fallback, and verifies live project reload plus quit for both
  interpreted and compiled projects; compiled engine worlds with
  `engine-update`/`engine-render` labels are dispatched through
  `engine-compiled-hook` from the REAL loop.
  `CompiledProjectParityTest` compares interpreted and compiled RVM
  headless output for the same project, and `RealBuildProjectTest` checks
  compiled hook and input-event dispatch through the engine bridge.
  `arbiter/real/runtime_native.real`
  compiles through Red Stone Forge/eval.real into the
  `bin/real-runtime-native` seed, which evaluates the same module through the
  REAL evaluator without the C interpreter. Its headless host shims include
  file/directory/config services and world/project manifest discovery, so
  launcher/world-workbench discovery, F1 command state and passive-data
  discovery work on the native seed. The default interactive path loads the
  same image in-process through the thin C platform host
  (`anima/src/native_runtime_host.c`) and runs the REAL-owned
  `runtime-host-loop` with real window/render/input bindings: `display-size`, `display-available?`, `display-mouse-pos`,
  `display-set-size`, `display-set-cursor`, `draw-clear`, `draw-rect`,
  `draw-line`, `draw-text`, `draw-push-clip`/`draw-pop-clip`,
  `draw-push-transform`/`draw-pop-transform`, `measure-text`, texture
  load/free/draw helpers, palette texture swaps, image size/pixel queries,
  keyboard/mouse/input-text/clipboard queries and `input-events`, plus `host-*`
  frame/file-watch primitives. Manifest projects load their listed files in
  order with `project-id`/`project-file` context, and the compiled source
  loader reports every read `.real` file to the native host watcher so
  engine-library and dynamic `load-file` dependencies reload live alongside
  project files. The encrypted `.resvsl`
  vessel save surface (`vessel-save`/`vessel-load`/`vessel-path`/
  `vessel-directory`) is backed by the shared C vessel container. Host values
  cross the native ABI as raw numbers, string data pointers and event
  snapshots; runtime behavior and UI policy stay in REAL.
  Compiled RVM project/engine-world bytecode runs through
  `compiler/redstoneforge/rvm_runtime.real`; variadic host wrappers including
  optional `draw-rect`/`draw-line`/`draw-texture`/`draw-texture-region`/
  `measure-text` arguments and `rvm-world-call` are loaded from
  `arbiter/real/runtime_native_shims.real`. The engine-bootstrap bytecode
  builder (`compiler/real_world_build.real`, with `real_expr_compiler.real`
  and `rvasm.real`) is compiled into the native runtime image so full
  engine-world builds run natively and cache source-stamped artifacts. The C
  interpreter sources and C host bindings live under `archive/c-interpreter/`
  and remain compiled explicitly behind opt-in flags as the differential
  oracle/headless/CLI path.
  The native evaluator now also implements isolated `engine-run-project-test` execution,
  source form/span helpers for error diagnostics, and F1 source-viewer line
  reads, plus top-level procedural macros (`defmacro`/`define-macro`) with
  `&rest`/`&optional`/destructuring parameters, `macroexpand`, `eval`, nested
  quasiquote, multiple values (`values`/`call-with-values`, including
  `let-values`), `define-module` with qualified exports/nested re-exports,
  local expression-scoped macros, TCO for interpreted closure tail calls,
  `catch`/`catch-result`/`throw`, structured `try-eval` results,
  `load-string` with syntax/runtime source locations, `macro?`, `bindings`,
  `special-form?`/`special-form-info`, `value-location`, dotted `read-data`
  and a bounded recursion-limit error. Quasiquote expansion treats quoted
  forms inside a template as data while still processing active unquotes, so
  macro templates such as `'(begin ,@body)` expand correctly.
  The native compiler's compile-time expander (`expand.real`) also evaluates
  top-level `defmacro`/`define-macro` transformers at compile time, including
  helper functions defined earlier in the program and `gensym`, and removes
  the definitions from emitted runtime forms. `syntax-rules` also provides
  definition-site free-identifier hygiene: template free identifiers are
  aliased at the macro definition point (top-level alias definitions or local
  lambda bindings for internal `define-syntax` in lambda/let/begin bodies), so
  caller-local shadowing cannot capture helper functions, operators or lexical
  bindings referenced by the template.
- `examples/lib/redstone_cli.real` provides the in-window Red Stone Forge CLI
  used by F1 → **Red Stone Forge**. It lazily loads the rsfrg compiler modules
  and builds an inverse-parser grammar over discovered `.real` sources,
  manifest projects and generated `.s` files. Public helpers include
  `(rsc-open)`, `(rsc-update)`, `(rsc-render)`, `(rsc-close)`,
  `(rsc-menu-labels)`, `(rsc-menu-header)`, `(rsc-sentence)`, `(rsc-log)`,
  `(rsc-status)`, `(rsc-last-output)` and `(rsc-choose-label label)`. It runs
  summarize/compile source or project and assemble-generated-asm commands
  in-process and writes artifacts through `engine-cache-path` to the engine
  cache folder. Hosts must load `examples/lib/global_command.real` (or define
  the engine command state helpers) for panel open/close integration.
- `compiler/redstoneforge/targets.real` and `package.real` define the target
  triple table (`x86_64-linux-sysv`, `aarch64-linux-aapcs64` and
  `riscv64-linux-lp64d` ready, `x86_64-windows-win64` and
  `aarch64-windows-win64` experimental, macOS/WASM planned), host
  ABI/capability constants and the versioned `RFEP` payload envelope. A payload
  header records target triple, payload format version, compatible host ABI
  range, required capability bits, payload length, header/payload SHA-256 and an
  optional matching host-artifact SHA-256; checksums provide integrity, not
  authenticity. `redstone --wrap-payload`, `--inspect-payload`, `--package` and
  `--sha256` expose these operations; `--package` copies the grey-box platform
  host beside `payload.rfep` and writes a structured `manifest.real`.
  `redstone --elf --backend <x11|sdl3|win32|headless>` compiles REAL directly
  into that bundle layout and copies the matching prebuilt platform host beside
  `payload.rfep` instead of embedding platform/renderer code in the payload;
  the host is found via `--host`, `REDEN_PLATFORM_HOST`, the redstone binary's
  directory or conventional build trees, and its metadata is checked for
  target/backend compatibility when available.
  `redstone --elf --target aarch64-linux` and `--target riscv64-linux` emit
  freestanding AArch64 and RISC-V 64 (LP64D) ELF executables through
  `aarch64_asm.real`/`aarch64.real` and `riscv_asm.real`/`riscv64.real`.
  Both ready backends support fixnum and boxed binary64
  arithmetic/comparisons, closures/boxes/globals, tail calls, pair/list/
  string/UTF-8 primitives, printing/serialization, file/directory/argv/env/
  chmod/entity primitives, dispatch metadata, host-call ABI wrappers,
  mark-sweep GC with free-list reuse, and Linux mmap/exit syscalls; they
  compile/run the native runtime seed headless and load verified
  `payload.rfep` bundles through their C hosts under QEMU (windowed
  cross-hosts SDL/X11 need a target sysroot). `file-chmod` is a native syscall
  external (`chmod` on x86-64, `fchmodat` on AArch64 and RISC-V) used to
  preserve executability of copied platform hosts in packaging bundles.
  `redstone --elf --target x86_64-windows-win64` emits a PE32+ console
  executable through `pe64.real` from the x86-64 assembly backend: Windows
  mode rewrites `syscall` sites to a Win64 kernel32 translation shim
  (`GetStdHandle`/`WriteFile`/`ReadFile`/`CreateFileA`/`VirtualAlloc`/file/
  directory/args/env helpers) and writes an import directory with ILT/IAT.
  The x86-64 target is experimental and verified under Wine.
  `--target aarch64-windows-win64` emits an ARM64 PE32+ executable using
  `aarch64.real` in Windows syscall-shim mode and `pe64.real` ARM64 headers/
  imports. It is covered by `RsfrgWindowsArm64Test` and runtime-tested under
  `qemu-aarch64` through `tests/winarm64_pe_loader.c` /
  `tests/redstone_windows_arm64_cli_test.sh` (including `runtime_native.real`).
  The Win32 x86-64 platform host (`windows-wine` preset) verifies RFEP
  bundles under Wine and launches verified payload PE files as child
  processes for headless bundle execution. Windowed in-process host-call
  bridging on Win32 and true ARM64 Windows/Wine host execution remain
  pending; WSL2/WSLg is untested.
- `arbiter/real/inverse_parser.real`: constructs a command from available
  choices; this is **not** a serializer. A word is `(id label predicate)`;
  a rule is `(slot candidate-id ((earlier-slot required-id) ...))`.
  `"@end"` marks completion. Predicates receive `(sentence context)` and
  should be pure because choices can be recomputed. `ip-options`,
  `ip-select`, `ip-complete?` and `ip-refresh` use
  `(words rules sentence context ...)`.
- `interactive-fiction/core.real`: a small reusable inverse-parser action
  controller. Its API is described below. It is not an Inform 7 interpreter.
- `examples/game/ui_showcase.real`, `examples/game/html_ui_demo.real` and
  `examples/game/turn_rpg.real` show input, UI (including clickable text,
  selection and focus) and inverse-parser use.
  `examples/game/source_demo.real` shows REAL source manipulation.

### UI models and drawing

UI models are values, not operating-system widgets; the application owns
state, input routing and rendering. With both UI libraries loaded:

- `(ui-button id label)` makes an `(id label)` record.
- `(ui-menu-move selected count "up")` or `"down"` wraps an index;
  `(ui-menu-clamp selected count)` clamps it.
- `(ui-text-field max-bytes)` creates an immutable `(text max-bytes)` value.
  `(ui-text-insert field text)` returns a new field or `nil` if full;
  `(ui-text-backspace field)` returns a new field with a grapheme-like
  cluster removed. It is not a complete Unicode grapheme or IME implementation.
  Store the returned field in an entity if it must change.
- `(ui-selection start end)` uses code-point offsets and an exclusive end.
  Checkbox, slider, radio, select and progress state helpers are also provided.
- Dropdowns are immutable `(options selected open active)` values made with
  `(ui-dropdown options selected)`. `ui-dropdown-open`, `ui-dropdown-close`,
  `ui-dropdown-toggle` and `ui-dropdown-activate` manage visibility;
  `ui-dropdown-move` wraps the highlighted row, `ui-dropdown-hover` highlights
  a row by index, `ui-dropdown-commit` accepts the highlight,
  `ui-dropdown-choose` selects an index, and `ui-dropdown-value` returns the
  current option. `(ui-describe-dropdown label dropdown)` reports selected,
  expanded/collapsed and highlighted state as accessible text.
  `(ui-dropdown-trigger-hit? x y width mx my)` and
  `(ui-dropdown-option-hit dropdown x y width mx my)` return a trigger boolean
  and an option row index (or `nil` when closed/outside).
- `(ui-hit? x y width height mouse-x mouse-y)` is a hit test.
  `(ui-draw-button x y width height text scale)` draws and returns whether
  it is hovered; it does not detect clicks. Pair the hit test with
  `(mouse-button-pressed? MOUSE-LEFT)` in `update`, after loading input
  constants. `(display-mouse-pos)` returns `(x y)`.
- `(ui-draw-label x y text width height align scale bg)` draws a label;
  alignment is `"left"`, `"center"` or `"right"`, and `bg` is truthy
  or false. `(draw-text-box text x y width height align scale)` wraps text.
  `(ui-draw-text-field field x y width height scale focused)` draws a field.
  `(ui-draw-dropdown x y width label dropdown focused scale)` draws the
  trigger and, when open, its option rows below it; draw open dropdowns after
  overlapping widgets so the list stays on top.
- `ui-draw-menu` takes `(description selected x y width row-height scale)`;
  `description` is `(list header (list option-label ...))`.
  `(ui-menu-hit description x y width row-height scale mx my)` returns
  the zero-based row or `nil`. **Index 0 is truthy in REAL**; use `(if hit ...)`.

### Inverse-parser example

The inverse parser offers valid next choices, rather than interpreting free
text. A sentence is a list of selected string IDs. Every word has a unique
ID, label and either `nil` or a pure `(lambda (sentence context) ...)`
predicate. Rules identify a zero-based slot, candidate ID, and zero or more
`(earlier-slot required-id)` anchors. Include `"@end"` in the vocabulary and
a rule for it where a command can be committed.

This complete example prints `"Look"` and `"ready"` in one headless tick:

```lisp
(load-file "arbiter/real/inverse_parser.real")
(define words
  (list (list "look" "Look" nil)
        (list "@end" "Do it" nil)))
(define rules
  (list (list 0 "look" nil)
        (list 1 "@end" (list (list 0 "look")))))

(define (update)
  (let ((sentence (ip-select words rules nil nil "look")))
    (print (ip-sentence-text words sentence))
    (if (ip-complete? words rules sentence nil)
        (print "ready")
        (error "Command should be complete"))))
```

`(ip-options words rules sentence context)` returns legal word records,
excluding `"@end"`; `ip-option-labels` returns their labels.
`ip-select ... id` returns a new sentence and rejects invalid/stale choices.
`ip-refresh` returns the longest still-valid prefix after the context changes.
`ip-complete?` checks whether `"@end"` is allowed. `ip-autofill` fills
unambiguous forced choices; `ip-back` returns to the previous meaningful
choice; `ip-replace ... position id` replaces a choice and discards its
suffix. The caller implements UI and execution. Slots are finite; this is
neither a natural-language parser nor a serializer.

### Interactive-fiction controller

Load `arbiter/real/inverse_parser.real` followed by
`interactive-fiction/core.real` (or load `arbiter/real/cli_menu.real`, which
loads both and provides the console menu loop). Create
`(if-controller world actions targets)`, where `world` is caller-owned,
actions are `(id label arity target-predicate handler)` and targets are
`(id label)`. Arity is 0 or 1. Predicates and handlers both receive
`(world target-id)`; for an arity-0 handler the target ID is `""`. Predicates
must be pure. Handlers apply effects and return a message.

`(if-options controller)` returns offered `(id label)` records including
`"@execute"` and `"@back"` when appropriate; call `(if-choose controller id)`
for each selected ID. Choosing `"@execute"` revalidates the sentence, runs
the handler and returns its result. IDs must be unique across actions and
targets and cannot be `"@end"`, `"@execute"` or `"@back"`.

Complete headless example:

```lisp
(load-file "arbiter/real/inverse_parser.real")
(load-file "interactive-fiction/core.real")
(define world (entity-create "story"))
(define controller
  (if-controller world
    (list (list "touch" "Touch" 1
                (lambda (state target) (equal? target "stone"))
                (lambda (state target)
                  (entity-set state "touched" target)
                  "You touch the stone.")))
    (list (list "stone" "stone"))))

(define (update)
  (if-choose controller "touch")
  (if-choose controller "stone")
  (print (if-choose controller "@execute"))
  (if (not (equal? (entity-get world "touched") "stone"))
      (error "Action did not run")))
```

Playable interactive-fiction worlds are external projects. They provide the
world data, actions and presentation on top of this reusable controller.

### Project layout and practical checks

`archive/c-interpreter/` holds the opt-in C interpreter and its C host
bindings; `arbiter/real/` provides REAL libraries. `anima/src/` contains the platform host and bindings.
`red_fountain_pull.real` bootstraps the game and dispatches callbacks;
`examples/` holds reusable libraries, launcher and public examples. Project
code should use REAL for policy and existing native bindings for platform
operations; do not assume inline C is available.

Focused engine checks, run from the engine root after building:

```sh
./build/linux-debug/game --headless --ticks 1 tests/real_language_test.real
./build/linux-debug/game --headless --ticks 1 tests/reality_test.real
./build/linux-debug/game --headless --ticks 1 tests/vessel_test.real --project tests/fixtures/vessel-world
REDEN_WORLDS_DIR="$PWD/tests/fixtures" REDEN_CONFIG_DIR="$PWD/build/test-config" \
  ./build/linux-debug/game --headless --ticks 1 tests/launcher_world_workbench_test.real
ctest --test-dir build/linux-debug --output-on-failure
```

World tests live with their external projects and run with `--project
/path/to/world /path/to/world/tests/test.real`; the host binding
`(engine-run-project-test manifest test-path)` runs the same test flow in an
isolated child environment after `(project-file ...)` and returns
`(ok payload kind file line column)` for UI/automation reporting. `README.md` and `AGENTS.md`
describe the full build, world and save contracts.

## Reload and verification cautions

The engine watches the active project manifest and all files listed in it and
reloads the project atomically on change. Reload and transactions cannot undo
external side effects. Keep state ownership explicit and check failures rather
than silently substituting success. Build small executable examples and verify
with the actual runner; do not infer unsupported features from other Lisp
dialects.
