# BEAL compiler POC fixture

Fixture project for `compiler/beal.real` (REAL compiler compiling BEAL dialect
sources to legacy VM bytecode). `beal/core.beal` and `beal/prelude.beal` are
copied from sibling BlueFountainEngine (MIT) as the BEAL dialect bootstrap.
`lib.beal`/`main.beal` exercise BFE bootstrap macros, quasiquote, `&optional`
defaults and `&rest`, root-relative `load-file`/`require` deduplication, and a
host entity binding.
