# Inverse Parser - Corrected Design (Siboot/RFF Model)

**Date:** December 9, 2026

This document corrects the initial misunderstanding of the Inverse Parser. It is NOT a serialization tool. It is an **interaction and option-generation system** inspired by Siboot and Red Fountain Foundation.

---

## What It Actually Does

The Inverse Parser is a **context-aware option presenter** that:

1. **Builds statements/sentences** step by step
2. **Dynamically filters available options** based on what can legally come next
3. **Presents only valid options** to users - no guessing needed
4. **Shows forced choices** in the sentence when only one option exists
5. **Handles multi-step interactions** (verb → target → modifiers)

**Key insight:** Instead of showing ALL possible options or making users guess, the parser intelligently prunes the available choices based on the current context and game state.

---

## How It Works in RFF/Siboot

### The Sentence Model

A **statement** = **verb** + zero or more **sockets**

```
"Use skill [move] on [target]"
  │        │            │
  └verb    └socket 1    └socket 2
           (move)        (target)
```

Each socket has:
- **id** - Internal key (e.g., "move", "target")
- **kind** - Type: `choice`, `target`, `self`, `forced`
- **options** - Valid values for this slot *right now*
- **question** - Placeholder text ("whom?", "which move?")
- **forced** - If only one option exists, it's shown not skipped

### The Display

Two regions:

**Region 1: The Sentence Under Construction**
```
Use skill  [Steady]  on  [enemy 1]  ← Do it
```

**Region 2: Available Options**
```
○ Steady
○ Focus
○ Analyze
```

As the player fills each socket, the parser re-calculates what can come next.

### The Algorithm

```
For each word in dictionary:
  IF (grammatically_can_follow_previous_word)
  AND (player_has_access_to_it)
  AND (it_makes_sense_in_context)
  AND (target_is_valid_for_it)
  THEN show_this_word
```

The genius: Use short-circuit boolean evaluation. Most words fail the first check and are pruned instantly.

---

## How It Should Work in RedFountainEngine

### For Lisp Code Generation

The Inverse Parser should **present valid Lisp constructs** based on context:

```
Phase: Starting a define
Verb: (define
Sockets:
  - [name] - What is this function/variable called?
  - [value] - What does it do?
```

**User fills name:**
```
(define myFunction  [fill value])
        └required name
```

**Parser then offers valid values:**
- Variables in scope
- Lambda expressions
- Numbers
- Strings
- Procedure calls

### For Game Interactions (In-Game)

The Inverse Parser presents **player actions** based on:
- What the player has access to
- What makes sense in the current location
- Who/what is present
- Game state constraints

**Example: Quest interaction**

```
Verb: speak
Sockets:
  - [character] - To whom?
  - [topic] - About what?
```

**Available characters:** NPC in this room
**Available topics:** Based on quest state, character's knowledge

---

## Comparison: Old vs. New Inverse Parser

| Aspect | Initial Design | Corrected Design |
|--------|-----------------|-----------------|
| **Purpose** | Serialize data to YAML/JSON | Present valid options dynamically |
| **Direction** | Arbiter → Data File | User Input → Filtered Options |
| **User Interaction** | Implicit (Lisp calls it) | Explicit (UI presents choices) |
| **Context Use** | No context (just write data) | Heavy context (prunes invalid options) |
| **Sentence Building** | None | Yes (shows partial statements) |
| **Option Filtering** | None | Yes (uses grammar + game state) |
| **Example** | write_int("speed", 50) | "Use skill [Steady] on [enemy 1]" |

---

## Architecture in RedFountainEngine

```
┌─────────────────────────────────────────────┐
│   ARBITER (REAL Lisp - Game Logic)          │
│   - Game state & entity data                │
│   - Knows: what options are legal           │
└─────────────────────────────────────────────┘
              ↓
┌─────────────────────────────────────────────┐
│   INVERSE PARSER (Bridge Layer)             │
│   - Receives: "What should the user see?"   │
│   - Calls: grammar_check() + game_state()   │
│   - Returns: Array of valid options         │
│   - Maintains: Current sentence state       │
└─────────────────────────────────────────────┘
              ↓
┌─────────────────────────────────────────────┐
│   ANIMA (C - Display & Input)               │
│   - Renders: Sentence + option list         │
│   - Captures: Player clicks/input           │
│   - Updates: Inverse Parser state           │
└─────────────────────────────────────────────┘
              ↓
              User sees only valid options
```

---

## Two Key Decisions

### 1. Grammar Matrix (Follows Table)

Define what can follow what:

```c
// Valid in Lisp:
FOLLOWS[define][symbol] = true      // (define x ...)
FOLLOWS[define][number] = false     // (define 42 ...) - invalid!
FOLLOWS[lambda][list] = true        // (lambda (x) ...)
FOLLOWS[if][expression] = true      // (if <test> ...)
```

For game actions:

```c
// In battle:
FOLLOWS[use_skill][move] = true     // "use skill Steady"
FOLLOWS[use_skill][terrain] = false // Can't use skill on a wall
FOLLOWS[target][ally] = true        // Can target allies for healing
FOLLOWS[target][enemy] = depends_on_move  // Some moves only work on enemies
```

### 2. Context Filtering

Beyond grammar, check game state:

```c
bool can_use_skill(skill, actor, target) {
    // Grammar check: can this skill be used in this position?
    if (!grammar_allows(skill, context)) return false;
    
    // State check: does the actor know/have this skill?
    if (!actor.has_skill(skill)) return false;
    
    // State check: is the target valid?
    if (!skill.can_target(target)) return false;
    
    // State check: does actor have stamina?
    if (actor.stamina < skill.cost) return false;
    
    return true;
}
```

---

## Implementation for RedFountainEngine

### Phase 2: Inverse Parser (Real Implementation)

The Inverse Parser will live in the **Arbiter layer** because:
1. It needs access to game state
2. It needs to call back into Lisp
3. It manages sentence state during interaction

```c
// archive/c-interpreter/arbiter/include/inverse_parser.h

typedef struct {
    const char* verb;           // Current action
    SExpr** sockets;            // Array of values filling the sockets
    int socket_count;
    bool is_complete;
} Statement;

typedef struct {
    Statement current;
    // Grammar matrix: what can follow what
    bool follows[NUM_VERBS][NUM_TOKENS];
} InverseParser;

// Generate valid options at current socket
SExpr** parser_options_for_socket(
    InverseParser* p,
    int socket_index,
    GameState* state
);

// User selected an option
void parser_select_option(
    InverseParser* p,
    SExpr* choice
);

// Is the statement ready to execute?
bool parser_is_complete(InverseParser* p);

// Get the full sentence
SExpr* parser_to_sexpr(InverseParser* p);
```

### How It Integrates with Lisp

**Lisp defines what options are available:**

```lisp
(defun available-skills (actor)
  (filter has-stamina
          (actor-skills actor)))

(defun available-targets (skill)
  (filter (lambda (t) (skill-can-target? skill t))
          (all-entities)))
```

**Anima calls parser functions:**

```c
// In input handling:
SExpr** options = parser_options_for_socket(
    parser,
    current_socket,
    state
);
// Display options to user
render_options(options);
```

**Parser calls back to Lisp:**

```c
// When calculating what's valid:
Value lisp_result = lisp_call(
    interpreter,
    "available-skills",
    actor
);
SExpr** options = lisp_value_to_array(lisp_result);
```

---

## Why This Matters

### For Players

- **No guessing:** Only valid options appear
- **Clear interface:** Sentence shows their intention
- **Forced choices:** Obvious what's locked in
- **Powerful exploration:** Complex actions become intuitive

### For Developers

- **State-driven UI:** UI mirrors game state automatically
- **Composable:** Mix and match verbs, sockets, filters
- **Testable:** Generate expected options without rendering
- **Mod-friendly:** Mods add verbs by adding grammar rules

---

## Traps to Avoid (From RFF)

1. **Stale choices:** When game state changes, recalculate options
   - User picks "Heal ally" then all allies die
   - Parser should immediately drop "ally target" option

2. **Shared state:** Options array must be duplicated, not referenced
   - Opening a new socket shouldn't empty the previous one

3. **Forced isn't skipped:** One option still shows in the sentence
   - User sees: "Use skill [only_move_available] on ___"
   - Not: "Use skill on ___" with the move hidden

4. **Context must be accessible:** Parser needs read access to:
   - Game state
   - Actor abilities
   - Target properties
   - Current location

---

## Connection to "The Man V2" Philosophy

> "The computer does the work of getting all the context and presenting the verbs upfront."

The Inverse Parser **IS this philosophy:**

1. **Context:** Parser reads game state, actor skills, target properties
2. **Verbs:** Parser presents valid options (the verbs available)
3. **Upfront:** Options shown before user has to guess

User never has to know:
- "Can I use this skill?"
- "Can I target that?"
- "Is this legal?"

If they can do it, it appears. If it doesn't appear, it's impossible.

---

## From Serialization to Interaction

**Initial misunderstanding:**
- Inverse Parser = data serialization (write Lisp data to YAML)
- Purpose: Save/load round-trip

**Corrected understanding:**
- Inverse Parser = option generation and sentence building
- Purpose: Interactive query system (what can the user do right now?)

**Serialization is still needed**, but that's a separate concern:
- Use `io_save_file()` to persist state
- Use `config_manager` for settings
- Inverse Parser is about **interaction**, not persistence

---

## Next Steps

### Immediate (Phase 1)

Build Lisp interpreter first (more fundamental).

### Short-term (Phase 2)

Implement real Inverse Parser:
1. Define grammar matrix for Lisp
2. Define grammar matrix for game actions
3. Build context filtering system
4. Connect to Anima input system

### Examples to Build

**Lisp interaction:**
- User types `(def` → Parser offers: `define`, `defun`, `defmacro`
- User picks `define` → Parser asks for name
- User enters name → Parser asks for value

**Battle interaction:**
- User enters `Use skill` → Parser offers available skills
- User picks skill → Parser offers valid targets
- User picks target → Sentence complete, show "Do it"

---

## References

- **Siboot:** Original inverse parser implementation (1990)
- **Red Fountain Foundation:** Modern Godot implementation
- **Erasmatazz article:** "How to Build an Inverse Parser"
- **RFF documentation:** `docs/the-inverse-parser.md`

---

**Key takeaway:** The Inverse Parser is not a serialization tool. It is a **context-aware UI system that presents only valid options to the user, eliminating guesswork and presenting the verbs upfront.**

This is the bridge between the system (knowing what's possible) and the user (seeing what's available).
