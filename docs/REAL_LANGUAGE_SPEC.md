# REAL: Red Energy Action Lisp

## Philosophy

**REAL** is a minimal Lisp dialect designed for game scripting in RedFountainEngine. It emphasizes:

1. **No Syntax Errors:** Visual editor generates valid S-expressions automatically
2. **Code as Data:** Homoiconicity enables live-editing and metaprogramming
3. **Message-Passing OOP:** Alan Kay's philosophy (not rigid class hierarchies)
4. **Minimal Recompile:** Hot-reload Lisp without C recompilation
5. **Truth-Seeking:** See what's really there, build with it (from "The Man")

## Design Goals

- **Simple:** A 10-year-old can understand the syntax (`(verb arg1 arg2)`)
- **Safe:** Visual editor prevents invalid syntax before execution
- **Fast:** Interpreted Lisp is fast enough for game logic
- **Powerful:** Macros and closures for complex abstractions
- **Debuggable:** Easy to trace execution and inspect state

## Syntax: S-Expressions

Everything is a list: `(function arg1 arg2 ...)`

```lisp
; Numbers
42
3.14
-5

; Strings
"hello world"

; Symbols (identifiers)
player
move-entity
+

; Lists (executable code)
(+ 1 2 3)              ; → 6
(print "Hello!")       ; → prints "Hello!"
(define x 10)          ; → binds x to 10

; Quoted data (not evaluated)
'(1 2 3)               ; → (1 2 3) as data
'player                ; → player (not a variable)
```

## Core Forms

### Definition & Binding

```lisp
; Define a variable
(define x 42)

; Define a function
(define (add a b)
  (+ a b))

; Define a constant
(define PLAYER-SPEED 50)

; Let binding (local scope)
(let ((x 10)
      (y 20))
  (+ x y))             ; → 30

; Set (update existing variable)
(set x 100)
```

### Conditionals

```lisp
; If
(if (> x 0)
  (print "positive")
  (print "non-positive"))

; When (true branch only)
(when (> hp 0)
  (print "Still alive"))

; Cond (multiple branches)
(cond
  ((= state :idle) (print "Waiting"))
  ((= state :moving) (print "Moving"))
  ((= state :attacking) (print "Attacking"))
  (else (print "Unknown")))
```

### Loops & Iteration

```lisp
; For each element
(for-each entities
  (lambda (entity)
    (entity-update entity dt)))

; Map (transform each)
(map enemies
  (lambda (e) (get-property e :hp)))

; Filter
(filter players
  (lambda (p) (> (get-property p :hp) 0)))

; Recursion (tail-call optimized)
(define (countdown n)
  (if (= n 0)
    (print "Done!")
    (begin
      (print n)
      (countdown (- n 1)))))
```

### Functions & Closures

```lisp
; Lambda (anonymous function)
(lambda (x) (* x 2))

; Closures capture environment
(define (make-counter)
  (let ((n 0))
    (lambda ()
      (set n (+ n 1))
      n)))

(define counter (make-counter))
(counter)   ; → 1
(counter)   ; → 2
(counter)   ; → 3

; High-order functions
(define (apply-twice f x)
  (f (f x)))

(apply-twice (lambda (n) (* n 2)) 5)  ; → 20
```

### Data Structures

```lisp
; Lists
(list 1 2 3)           ; → (1 2 3)
(car '(1 2 3))         ; → 1 (first)
(cdr '(1 2 3))         ; → (2 3) (rest)
(cons 0 '(1 2 3))      ; → (0 1 2 3) (prepend)

; Vectors (fixed-size arrays)
(vector 1 2 3)         ; → #(1 2 3)
(vector-ref vec 0)     ; → 1 (access by index)
(vector-set vec 0 99)  ; → modifies in place

; Property lists / Association lists
(list :name "player" :hp 100 :speed 50)
(property-get props :name)      ; → "player"
(property-set props :hp 75)     ; → updated props

; Hash tables (future)
(hash-table :type entity :id 1 :name "player")
```

## Game-Domain Built-ins

### Entity System

```lisp
; Create and destroy
(entity-create "player")                    ; → entity
(entity-destroy entity)                     ; → void

; Properties
(entity-get entity :hp)                     ; → 100
(entity-set entity :hp 75)                  ; → void
(entity-get-all entity)                     ; → list of properties

; Components
(component-add entity :damage :value 10)    ; → void
(component-get entity :damage)              ; → {value: 10}
(component-remove entity :damage)           ; → void

; Hierarchy
(entity-parent entity)                      ; → parent-entity or null
(entity-children entity)                    ; → (child1 child2 ...)
(entity-add-child parent child)             ; → void
```

### Transform & Movement

```lisp
; Position
(entity-position entity)                    ; → (x y z)
(entity-set-position entity x y z)          ; → void

; Rotation (quaternions)
(entity-rotation entity)                    ; → (qx qy qz qw)
(entity-set-rotation entity qx qy qz qw)   ; → void

; Scale
(entity-scale entity)                       ; → (sx sy sz)
(entity-set-scale entity sx sy sz)          ; → void

; Velocity-based movement
(entity-velocity entity)                    ; → (vx vy vz)
(entity-set-velocity entity vx vy vz)       ; → void
(entity-move entity dt)                     ; Apply velocity over time

; Instant teleport
(entity-teleport entity x y z)              ; → void
```

### Input & Events

```lisp
; Polling (from input_manager.c)
(input-key-pressed? :space)                 ; → true/false
(input-key-held? :w)                        ; → true/false
(input-gamepad-axis 0 :left-stick-x)        ; → -1.0 to 1.0
(input-gamepad-button-pressed? 0 :a)        ; → true/false

; Event subscription (future)
(on :entity-created (lambda (e) ...))
(on :entity-collided (lambda (e1 e2) ...))
(on :key-pressed (lambda (key) ...))

; Triggering events
(trigger-event :entity-created entity)
```

### World & Scenes

```lisp
; Scene management
(scene-load "level01.real")                 ; → void, loads entities
(scene-unload)                              ; → void, destroys all entities
(scene-get-entity "player")                 ; → entity or null

; Querying
(entities-with-tag :enemy)                  ; → (enemy1 enemy2 ...)
(entities-in-range pos radius)              ; → nearby entities
(raycast origin direction)                  ; → (hit-entity distance)

; Physics (simple)
(enable-physics entity)
(entity-add-force entity fx fy fz)
(entity-collisions entity)                  ; → list of colliding entities
```

### Rendering Commands (to Anima)

```lisp
; These don't draw directly—they queue commands
; for Anima to execute in its rendering loop

; Mesh rendering
(render-mesh entity "models/player.obj")
(render-mesh-colored entity "player.obj" r g b a)

; Primitives
(draw-box pos size color)
(draw-sphere pos radius color)
(draw-line from to color)

; UI
(draw-text "Score: 100" x y size color)
(draw-rect x y w h color)
(draw-image "texture.png" x y w h)

; Camera (Anima-managed)
(camera-set-position x y z)
(camera-look-at target-x target-y target-z)
(camera-set-fov degrees)
```

### Config & Persistence

```lisp
; Load from config
(config-get "player" "speed" 50)            ; with default
(config-set "player" "speed" 75)

; Save to file (via inverse parser)
; Saves use the engine vessel API (.resvsl), not plaintext files:
(vessel-save "player" (write-to-string entity-data))

; Save/load game state
; examples/lib/save.real wraps vessel-save/vessel-load:
(save-game "checkpoint01" data)
(load-game "checkpoint01")
```

## Example: Simple Player Controller

```lisp
; Define player entity at startup
(define player nil)

(define (init-player)
  (set player (entity-create "player"))
  (entity-set player :hp 100)
  (entity-set player :speed 50))

; Update every frame
(define (update-player dt)
  (let ((speed (entity-get player :speed)))
    ; Handle input
    (when (input-key-held? :w)
      (entity-move player 0 (- speed dt) 0))
    (when (input-key-held? :s)
      (entity-move player 0 (+ speed dt) 0))
    (when (input-key-held? :a)
      (entity-move player (- speed dt) 0 0))
    (when (input-key-held? :d)
      (entity-move player (+ speed dt) 0 0))
    
    ; Jump
    (when (input-key-pressed? :space)
      (entity-add-force player 0 500 0))
    
    ; Attack
    (when (input-key-pressed? :e)
      (attack-nearby-enemies player))))

(define (attack-nearby-enemies entity)
  (let ((nearby (entities-in-range (entity-position entity) 10)))
    (for-each nearby
      (lambda (enemy)
        (entity-set enemy :hp (- (entity-get enemy :hp) 10))
        (when (<= (entity-get enemy :hp) 0)
          (entity-destroy enemy))))))

; Render (called after update)
(define (render-player)
  (render-mesh player "models/player.obj"))
```

## Example: Enemy AI

```lisp
; Enemy state machine
(define (make-enemy pos)
  (let ((enemy (entity-create "enemy"))
        (state :idle)
        (target nil))
    (entity-set-position enemy (car pos) (cadr pos) (caddr pos))
    (entity-set enemy :hp 50)
    
    (define (update dt)
      (cond
        ((= state :idle)
         (let ((nearby-player (entities-in-range (entity-position enemy) 20)))
           (if (> (length nearby-player) 0)
             (begin (set target (car nearby-player))
                    (set state :chase)))))
        
        ((= state :chase)
         (if (null? target)
           (set state :idle)
           (let* ((my-pos (entity-position enemy))
                  (target-pos (entity-position target))
                  (dist (distance my-pos target-pos)))
             (if (< dist 2)
               (begin (set state :attack)
                      (entity-set enemy :attack-cooldown 1.0))
               (pursue enemy target-pos dt)))))
        
        ((= state :attack)
         (let ((cooldown (entity-get enemy :attack-cooldown)))
           (if (<= cooldown 0)
             (begin (entity-set target :hp (- (entity-get target :hp) 20))
                    (set state :chase))
             (entity-set enemy :attack-cooldown (- cooldown dt)))))))
    
    (define (render)
      (render-mesh enemy "models/enemy.obj"))
    
    (list update render)))
```

## Hot-Reload Workflow

**Before:**
```bash
# Change C code
$ vim arbiter_entity.c

# Recompile
$ gcc arbiter_entity.c -o game

# Restart game
$ ./game

# (5-30 seconds later: see your changes)
```

**After (with REAL):**
```bash
# Change Lisp code
$ vim game/player.real

# (Game running in another window)
# Just save the file!

# (Instantly: file watcher reloads, entity behavior updates)
# Your player is moving differently RIGHT NOW
```

That's the difference. No wait, no recompile, no restart.

## Macros

```lisp
; Define a macro using quasiquote and rest arguments.
(defmacro (when test &rest body)
  `(if ,test (begin ,@body) nil))

; Use it
(when (> hp 0)
  (print "Still alive"))
```

REAL also supports `define-macro`, `macroexpand`, `gensym`, `eval`, `read-data`
and `apply`. Macros expand dynamically at evaluation time in the caller's
environment; `define-macro`/`defmacro` macros are unhygienic by default, so
use `gensym` for generated temporary names there. `define-syntax` with
`syntax-rules` renames introduced local binders and resolves free identifiers
in the macro definition environment. Tail calls through `if`, `begin`, `cond`,
`let*`, `letrec`, `and`, `or`, macro expansion and function application are
evaluated iteratively. Dynamic conditions use `catch`, `catch-result` and
`throw`; `restart-case` and `invoke-restart` are built on those primitives. `let` is parallel binding and `let*` is sequential binding;
`cond` clauses may contain multiple result expressions. See
[`REAL_REFERENCE.md`](../REAL_REFERENCE.md) for the authoritative runtime reference.

## Comparison: REAL vs Other Languages

| Feature | REAL | GDScript | C | Lua |
|---------|------|----------|---|-----|
| No syntax errors | ✓ | ✗ | ✗ | ✗ |
| Hot-reload | ✓ | ✓ | ✗ | ✓ |
| Simple syntax | ✓ | ✗ | ✗ | ✓ |
| Code as data | ✓ | ✗ | ✗ | ✗ |
| Performance | Medium | Medium | Fast | Medium |
| Debuggable | ✓ | ✓ | ✓ | ✓ |
| Alan Kay OOP | ✓ | ✗ | ✗ | ✓ |

## Implementation Roadmap

### Phase 1: Lexer & Parser
- Read S-expressions from text
- Build abstract syntax tree (AST)
- Error reporting with line numbers

### Phase 2: Evaluator
- Evaluate AST recursively
- Variable binding and scope
- Function calls
- Core built-ins (+, -, *, print, etc.)

### Phase 3: Entity System
- entity-create, entity-get, entity-set
- Component management
- Property storage

### Phase 4: Game Loop Integration
- Register update/render callbacks
- Input binding (from input_manager.c)
- Event system

### Phase 5: Hot-Reload
- File watcher (inotify on Linux)
- Re-evaluate changed modules
- Persistent state across reloads

### Phase 6: Optimization
- Tail-call optimization
- Bytecode compilation (optional)
- Caching for performance

### Phase 7: Editor
- Visual S-expression builder
- Prevents syntax errors at UI level
- Drag-and-drop entities
- Real-time preview

## Connection to "The Man"

**From the story:**
> *"The Man sees the earth and its complexity for what it is. He sees nothing but truth."*

REAL embodies this:
- **Truth:** S-expressions are unambiguous and transparent
- **Simplicity:** No hidden syntax, every operation explicit
- **Vision:** You see exactly what the code does
- **Building:** You build systems that are easy to understand and modify

The Inverse Parser serializes data with verbs upfront. REAL evaluates code with the same clarity. Together, Arbiter speaks pure truth to Anima.

---

**Status:** ✅ Specification Complete  
**Next:** Build the Lisp interpreter  
**Tests:** (to be written as interpreter is built)
