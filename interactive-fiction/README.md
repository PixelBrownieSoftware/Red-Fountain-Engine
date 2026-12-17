# Interactive-fiction controller

`core.real` is a reusable, inverse-parser action controller. It is not an
Inform interpreter or natural-language parser. Load
`arbiter/real/inverse_parser.real` followed by `interactive-fiction/core.real`.

A story supplies:

- a caller-owned `world` entity;
- actions `(id label arity target-predicate handler)`;
- targets `(id label)`.

Arity is `0` or `1`. Predicates and handlers receive `(world target-id)`; for
arity-0 handlers the target id is `""`. Predicates must be pure because menus
and stale selections are revalidated. Handlers own effects and return a
message. IDs are unique across actions and targets and cannot be `"@end"`,
`"@execute"` or `"@back"`.

`(if-controller world actions targets)` returns a controller.
`(if-options controller)` returns offered `(id label)` records, including
`"@execute"` and `"@back"` when appropriate. Choose IDs with
`(if-choose controller id)`; `"@execute"` revalidates the sentence, runs the
handler and returns its result. `(if-menu controller)` returns the options and
command text from one refreshed snapshot.

Example:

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

Playable worlds and their tests are separate projects outside the engine
repository. Configure `REDEN_WORLDS_DIR` and use the launcher or
`--project <world-dir>`.
