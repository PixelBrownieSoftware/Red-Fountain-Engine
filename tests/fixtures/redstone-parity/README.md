# Red Stone Forge parity fixtures

Each `cases/*.real` file is executable by both the C-hosted REAL interpreter
and a native Red Stone Forge ELF. The parity harness compares their program
output (ignoring the C game's `[...]` startup/reload log lines):

```sh
cmake --build --preset linux-headless-release --target redstone-parity
```

`gaps/*.real` files document known semantic/feature gaps between the reference
interpreter and native Red Stone Forge. They are expected to fail to compile or
differ on the native side while parity work is in progress. When a gap starts
matching, the harness reports `GAP-CLOSED` so the fixture can be moved into
`cases/`.
