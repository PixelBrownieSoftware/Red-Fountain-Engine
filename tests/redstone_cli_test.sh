#!/bin/sh
# Verify the native Red Stone Forge (REAL compiler rsfrg) command-line interface.
set -eu

redstone=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-redstone.XXXXXX")
trap 'rm -rf "$dir"' EXIT

"$redstone" --help >"$dir/help.out"
grep -q 'Red Stone Forge' "$dir/help.out"
grep -q -- '--elf' "$dir/help.out"
grep -q -- '--assemble' "$dir/help.out"
grep -q -- '--project' "$dir/help.out"
grep -q -- '--target' "$dir/help.out"
grep -q -- '--package' "$dir/help.out"
grep -q -- '--inspect-payload' "$dir/help.out"
grep -q -- '--sha256' "$dir/help.out"

"$redstone" --version >"$dir/version.out"
grep -q 'Red Stone Forge' "$dir/version.out"

if "$redstone" >"$dir/noargs.out" 2>&1; then
    echo "redstone accepted no arguments" >&2
    exit 1
else
    status=$?
fi
test "$status" -eq 5
grep -q 'USAGE' "$dir/noargs.out"

cat >"$dir/args.real" <<'EOF'
(print (arg-count))
(print (nth 1 (args)))
(print (nth 2 (args)))
EOF

"$redstone" "$dir/args.real" >"$dir/summary.out"
grep -q '^OK$' "$dir/summary.out"

"$redstone" --asm "$dir/args.real" "$dir/args.s" >"$dir/asm.out"
grep -q '^ASM$' "$dir/asm.out"
test -s "$dir/args.s"

"$redstone" --assemble "$dir/args.s" "$dir/args-assembled" >"$dir/assemble.out"
grep -q '^ELF$' "$dir/assemble.out"
test -s "$dir/args-assembled"
chmod +x "$dir/args-assembled"

"$redstone" --elf "$dir/args.real" "$dir/args-direct" >"$dir/elf.out"
grep -q '^ELF$' "$dir/elf.out"
test -s "$dir/args-direct"
chmod +x "$dir/args-direct"
cmp "$dir/args-assembled" "$dir/args-direct"

printf '3\n"alpha"\n"beta"\n' >"$dir/expected"
"$dir/args-assembled" alpha beta >"$dir/assembled-run.out"
cmp "$dir/expected" "$dir/assembled-run.out"
"$dir/args-direct" alpha beta >"$dir/direct-run.out"
cmp "$dir/expected" "$dir/direct-run.out"

# Manifest-aware project compilation preserves project-file root resolution
# and loads manifest files in listed order.
mkdir -p "$dir/world"
cat >"$dir/world/manifest.real" <<'EOF'
(project
  (id "redstone-cli-world")
  (title "Redstone CLI World")
  (version "0.1.0")
  (entry "main.real")
  (files ("lib.real" "main.real"))
  (save (schema 1)))
EOF
cat >"$dir/world/lib.real" <<'EOF'
(define (double x) (* x 2))
EOF
cat >"$dir/world/main.real" <<'EOF'
(load-file (project-file "lib.real"))
(print (double 21))
(print (string? (file-read (project-file "data.txt"))))
EOF
printf 'world data' >"$dir/world/data.txt"

"$redstone" --project "$dir/world" >"$dir/project-summary.out"
grep -q '^OK$' "$dir/project-summary.out"

"$redstone" --asm --project "$dir/world" "$dir/project.s" >"$dir/project-asm.out"
grep -q '^ASM$' "$dir/project-asm.out"
test -s "$dir/project.s"

"$redstone" --elf --project "$dir/world" "$dir/project" >"$dir/project-elf.out"
grep -q '^ELF$' "$dir/project-elf.out"
test -s "$dir/project"
chmod +x "$dir/project"
"$dir/project" >"$dir/project-run.out"
printf '42\n#t\n' >"$dir/project.expected"
cmp "$dir/project.expected" "$dir/project-run.out"

if "$redstone" --elf --project "$dir/no-such-world" "$dir/nope" >"$dir/nope.out" 2>&1; then
    echo "missing manifest project unexpectedly compiled" >&2
    exit 1
else
    status=$?
    test "$status" -eq 2
fi

cat >"$dir/dispatch.real" <<'EOF'
(define x 10)
(define (bump) (set! x (+ x 1)) x)
(define-persistent saved 5)
(print (dispatch-count))
(print (dispatch-name (dispatch-find "x")))
(print (dispatch-flags (dispatch-find "x")))
(print (dispatch-flags (dispatch-find "saved")))
(print (dispatch-ref (dispatch-find "x")))
(print (dispatch-set! (dispatch-find "x") 42))
(print x)
(print (dispatch-find "bump"))
(print (dispatch-find "missing"))
EOF
"$redstone" --asm "$dir/dispatch.real" "$dir/dispatch.s" >"$dir/dispatch-asm.out"
grep -q '^rsfrg_dispatch_entries:$' "$dir/dispatch.s"
grep -q '^rsfrg_dispatch_name_0:$' "$dir/dispatch.s"
grep -q '^\.quad rsfrg_dispatch_name_0$' "$dir/dispatch.s"
"$redstone" --elf "$dir/dispatch.real" "$dir/dispatch" >"$dir/dispatch-elf.out"
chmod +x "$dir/dispatch"
"$dir/dispatch" >"$dir/dispatch-run.out"
cat >"$dir/dispatch.expected" <<'EOF'
3
"x"
0
1
10
42
42
1
nil
EOF
cmp "$dir/dispatch.expected" "$dir/dispatch-run.out"

# Target selection: x86-64 is ready and byte-identical to the default target;
# planned targets fail cleanly with TARGETERR.
"$redstone" --elf --target x86_64-linux "$dir/args.real" "$dir/args-target" >"$dir/target-elf.out"
grep -q '^ELF$' "$dir/target-elf.out"
chmod +x "$dir/args-target"
cmp "$dir/args-direct" "$dir/args-target"

"$redstone" --elf --target riscv64-linux "$dir/args.real" "$dir/args-rv" >"$dir/target-rv.out"
grep -q '^ELF$' "$dir/target-rv.out"
test -s "$dir/args-rv"
rv_machine=$(od -An -tx1 -j18 -N2 "$dir/args-rv" | tr -d ' \n')
test "$rv_machine" = "f300"
rv_flags=$(od -An -tx1 -j48 -N4 "$dir/args-rv" | tr -d ' \n')
test "$rv_flags" = "04000000"

if "$redstone" --elf --target x86_64-macos "$dir/args.real" "$dir/args-win" >"$dir/target-win.out" 2>&1; then
    echo "redstone compiled a planned target silently" >&2
    exit 1
else
    status=$?
    test "$status" -eq 13
fi
grep -q '^TARGETERR$' "$dir/target-win.out"


cat >"$dir/arm.real" <<'EOF'
(print (+ 1 2))
EOF
"$redstone" --elf --target aarch64-linux "$dir/arm.real" "$dir/arm-bin" >"$dir/target-arm.out"
grep -q '^ELF$' "$dir/target-arm.out"
test -s "$dir/arm-bin"
arm_machine=$(od -An -tx1 -j18 -N2 "$dir/arm-bin" | tr -d ' \n')
test "$arm_machine" = "b700"
"$redstone" --elf --target x86_64-windows-win64 "$dir/arm.real" "$dir/win.exe" >"$dir/target-pe.out"
grep -q '^PE$' "$dir/target-pe.out"
test -s "$dir/win.exe"
win_machine=$(od -An -tx1 -j68 -N2 "$dir/win.exe" | tr -d ' \n')
test "$win_machine" = "6486"

"$redstone" --elf --target aarch64-windows-win64 "$dir/arm.real" "$dir/winarm.exe" >"$dir/target-pearm.out"
grep -q '^PE$' "$dir/target-pearm.out"
test -s "$dir/winarm.exe"
winarm_machine=$(od -An -tx1 -j68 -N2 "$dir/winarm.exe" | tr -d ' \n')
test "$winarm_machine" = "64aa"

# SHA-256 command and payload envelope commands.
printf 'abc' >"$dir/abc.txt"
"$redstone" --sha256 "$dir/abc.txt" >"$dir/sha.out"
grep -q '^ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad$' "$dir/sha.out"

"$redstone" --wrap-payload x86_64-linux "$dir/args-direct" "$dir/args.rfep" >"$dir/wrap.out"
grep -q '^PAYLOAD$' "$dir/wrap.out"
test -s "$dir/args.rfep"
"$redstone" --inspect-payload "$dir/args.rfep" >"$dir/inspect.out"
grep -q '^PAYLOAD-OK$' "$dir/inspect.out"
grep -q '^target=x86_64-linux-sysv$' "$dir/inspect.out"
grep -q '^host-sha256=none$' "$dir/inspect.out"
grep -q '^payload-length=' "$dir/inspect.out"
grep -q '^payload-sha256=[0-9a-f]\{64\}$' "$dir/inspect.out"

# Packaging copies the grey-box host artifact, writes payload.rfep and a
# structured manifest with version/target/checksum metadata.  Use an ELF host
# fixture so the copy also exercises binary (NUL-containing) file I/O.
cp "$dir/args-direct" "$dir/host.bin"
"$redstone" --package x86_64-linux "$dir/host.bin" "0.1.0-test" \
    "$dir/args-direct" "$dir/bundle" >"$dir/package.out"
grep -q '^PACKAGED$' "$dir/package.out"
grep -q '^target=x86_64-linux-sysv$' "$dir/package.out"
test -f "$dir/bundle/payload.rfep"
test -f "$dir/bundle/platform-host"
test -x "$dir/bundle/platform-host"
test -f "$dir/bundle/manifest.real"
cmp "$dir/host.bin" "$dir/bundle/platform-host"
"$redstone" --inspect-payload "$dir/bundle/payload.rfep" >"$dir/bundle-inspect.out"
grep -q '^PAYLOAD-OK$' "$dir/bundle-inspect.out"
grep -q '^host-id=red-fountain-platform-host$' "$dir/bundle-inspect.out"
grep -q '^host-sha256=[0-9a-f]\{64\}$' "$dir/bundle-inspect.out"
grep -q '^payload-sha256=[0-9a-f]\{64\}$' "$dir/bundle-inspect.out"
grep -q 'target "x86_64-linux-sysv"' "$dir/bundle/manifest.real"
grep -q 'payload-file "payload.rfep"' "$dir/bundle/manifest.real"
grep -q 'host-file "platform-host"' "$dir/bundle/manifest.real"
grep -q 'host-version "0.1.0-test"' "$dir/bundle/manifest.real"
grep -q 'host-id "red-fountain-platform-host"' "$dir/bundle/manifest.real"
expected_payload_sha=$("$redstone" --sha256 "$dir/args-direct")
grep -q "payload-sha256 \"$expected_payload_sha\"" "$dir/bundle/manifest.real"
expected_host_sha=$("$redstone" --sha256 "$dir/host.bin")
grep -q "host-sha256 \"$expected_host_sha\"" "$dir/bundle/manifest.real"

# Backend-aware compile bundles copy the matching prebuilt platform host next
# to the compiled payload instead of embedding platform/renderer code.
redstone_dir=$(CDPATH= cd -- "$(dirname -- "$redstone")" && pwd)
if [ -x "$redstone_dir/platform-host" ]; then
    cat >"$dir/bundle-program.real" <<'EOF'
(print "BUNDLE-COMPILE-OK")
EOF
    "$redstone" --elf --backend headless \
        "$dir/bundle-program.real" "$dir/compiled-bundle" >"$dir/compile-bundle.out"
    grep -q '^BUNDLED$' "$dir/compile-bundle.out"
    grep -q '^backend=HEADLESS$' "$dir/compile-bundle.out"
    grep -q '^target=x86_64-linux-sysv$' "$dir/compile-bundle.out"
    test -f "$dir/compiled-bundle/payload.rfep"
    test -f "$dir/compiled-bundle/platform-host"
    test -x "$dir/compiled-bundle/platform-host"
    test -f "$dir/compiled-bundle/manifest.real"
    test ! -f "$dir/compiled-bundle/.payload.tmp"
    cmp "$redstone_dir/platform-host" "$dir/compiled-bundle/platform-host"
    "$redstone" --inspect-payload "$dir/compiled-bundle/payload.rfep" \
        >"$dir/compiled-inspect.out"
    grep -q '^PAYLOAD-OK$' "$dir/compiled-inspect.out"
    grep -q '^target=x86_64-linux-sysv$' "$dir/compiled-inspect.out"
    grep -q '^host-sha256=[0-9a-f]\{64\}$' "$dir/compiled-inspect.out"
    (cd "$dir/compiled-bundle" && ./platform-host >"$dir/compiled-run.out")
    grep -q '^"BUNDLE-COMPILE-OK"$' "$dir/compiled-run.out"

    # A project bundle with explicit host path, host version and backend.
    "$redstone" --elf --backend headless --host "$redstone_dir/platform-host" \
        --host-version "0.2.0-test" --project "$dir/world" \
        "$dir/project-bundle" >"$dir/project-bundle.out"
    grep -q '^BUNDLED$' "$dir/project-bundle.out"
    grep -q '^host-version=0.2.0-test$' "$dir/project-bundle.out"
    grep -q 'host-version "0.2.0-test"' "$dir/project-bundle/manifest.real"
    (cd "$dir/project-bundle" && ./platform-host >"$dir/project-bundle-run.out")
    tail -n 2 "$dir/project-bundle-run.out" >"$dir/project-bundle-run.tail"
    cmp "$dir/project.expected" "$dir/project-bundle-run.tail"

    # Auto-discovery skips sibling hosts whose metadata names another backend.
    if [ -x build/linux-x11/bin/platform-host ]; then
        "$redstone" --elf --backend x11 \
            "$dir/bundle-program.real" "$dir/auto-x11-bundle" \
            >"$dir/auto-x11.out"
        grep -q '^BUNDLED$' "$dir/auto-x11.out"
        grep -q '^backend=X11$' "$dir/auto-x11.out"
        cmp build/linux-x11/bin/platform-host \
            "$dir/auto-x11-bundle/platform-host"
    fi
    if [ -x build/windows-wine/bin/platform-host.exe ]; then
        "$redstone" --elf --backend win32 \
            "$dir/bundle-program.real" "$dir/auto-win-bundle" \
            >"$dir/auto-win.out"
        grep -q '^BUNDLED$' "$dir/auto-win.out"
        grep -q '^backend=WIN32$' "$dir/auto-win.out"
        grep -q '^target=x86_64-windows-win64$' "$dir/auto-win.out"
        cmp build/windows-wine/bin/platform-host.exe \
            "$dir/auto-win-bundle/platform-host"
    fi

    # Backend/target metadata mismatches are rejected cleanly.
    if "$redstone" --elf --backend x11 --host "$redstone_dir/platform-host" \
            "$dir/bundle-program.real" "$dir/bad-bundle" \
            >"$dir/bad-backend.out" 2>&1; then
        echo "redstone accepted mismatched platform host backend" >&2
        exit 1
    else
        status=$?
        test "$status" -eq 16
    fi
    grep -q '^HOSTERR$' "$dir/bad-backend.out"
    if "$redstone" --elf --backend win32 --target x86_64-linux \
            --host "$redstone_dir/platform-host" \
            "$dir/bundle-program.real" "$dir/bad-target" \
            >"$dir/bad-target.out" 2>&1; then
        echo "redstone accepted incompatible backend/target" >&2
        exit 1
    else
        status=$?
        test "$status" -eq 15
    fi
    grep -q '^BACKENDERR$' "$dir/bad-target.out"
fi

echo "Red Stone Forge CLI tests passed"
