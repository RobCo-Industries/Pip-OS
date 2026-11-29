#!/bin/sh
# The ABI variable of pipos-app.mk and PIPOS_ABI_TARGET in the headers:
# the image's abi_version, the targets the headers refuse, the values make
# refuses, and a libpip.a that is the same on every build.
set -eu
unset CI MAKEFLAGS MFLAGS MAKELEVEL BUILD ROM BOARD PIPOS_SDK ROBCO_CORE CFLAGS_EXTRA KIND WINDOW TAPE SUBTYPE ABI
root=$(cd "$(dirname "$0")/../.." && pwd)
rimg="$root/external/robco-core/tools/rimg.py"
tmp=$(cd "$(mktemp -d)" && pwd -P)
trap 'rm -rf "$tmp"' EXIT

fail() {
    echo "sdk_abi_target_test: $*" >&2
    exit 1
}

# abi FILE WANT: the header's abi_version is WANT.
abi() {
    python3 "$rimg" verify "$1" >/dev/null || fail "$1 does not verify"
    python3 "$rimg" info "$1" | grep -qx "abi_version=$2" || fail "$1: abi_version is not $2"
}

sum() {
    python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$1"
}

cp -R "$root/sdk/examples/hello" "$tmp/proj"
rm -rf "$tmp/proj/build"
hello() {
    make -s -C "$tmp/proj" PIPOS_SDK="$root/sdk" "$@" >/dev/null
}

# 1. No ABI: the headers' ABI. ABI=2.0 gives the same bytes, for a ROM
#    and a holotape.
hello BUILD=none
abi "$tmp/proj/none/ROM1.ROM" 0x20000
hello BUILD=same ABI=2.0
abi "$tmp/proj/same/ROM1.ROM" 0x20000
[ "$(sum "$tmp/proj/none/ROM1.ROM")" = "$(sum "$tmp/proj/same/ROM1.ROM")" ] ||
    fail "ABI=2.0 and no ABI give different images"
hello BUILD=nonetape KIND=holotape IMAGE=HELLO.HTP
abi "$tmp/proj/nonetape/HELLO.HTP" 0x20000
hello BUILD=sametape ABI=2.0 KIND=holotape IMAGE=HELLO.HTP
abi "$tmp/proj/sametape/HELLO.HTP" 0x20000
[ "$(sum "$tmp/proj/nonetape/HELLO.HTP")" = "$(sum "$tmp/proj/sametape/HELLO.HTP")" ] ||
    fail "ABI=2.0 and no ABI give different holotapes"

mkdir "$tmp/new"
cat > "$tmp/new/Makefile" <<EOF
PIPOS_SDK := $root/sdk
IMAGE := NEW.ROM
NAME := NEW
SRCS := main.c
include \$(PIPOS_SDK)/pipos-app.mk
EOF
use() {
    printf '#include <pipos/pip.h>\nint pip_main(const pipos_startup_t *s) { (void)s; %s; return 0; }\n' "$1" > "$tmp/new/main.c"
}
# refused WANT1 WANT2 ARGS...: make ARGS fails and prints WANT1 and WANT2.
refused() {
    w1=$1
    w2=$2
    shift 2
    rm -rf "$tmp/new/build"
    if out=$(make -s -C "$tmp/new" "$@" 2>&1); then
        fail "$* did not fail"
    fi
    for w in "$w1" "$w2"; do
        printf '%s\n' "$out" | grep -q "$w" || fail "$*: no '$w' in: $out"
    done
}

# 2. Bad values stop make before it compiles anything. A major other than
#    2 is one.
use '(void)0'
for v in 1.6 1.0 3.0 2 2. 2.x .3 0.9 02.0 2.03 2.0.3 2.65536 x2.0 2.0x "2.0 1"; do
    if out=$(make -s -C "$tmp/new" ABI="$v" BUILD=bad 2>&1); then
        fail "ABI=$v did not fail"
    fi
    printf '%s\n' "$out" | grep -q "ABI=$v is not valid" || fail "ABI=$v: no message in: $out"
    [ ! -e "$tmp/new/bad" ] || fail "ABI=$v built something"
done

# 3. A target above the headers' ABI names both versions.
refused "target ABI 0x00020001" "is above the ABI of these headers, 0x00020000" ABI=2.1

# 4. A target of another major names both versions.
refused "target ABI 0x00010006" "has another major than the ABI of these headers, 0x00020000" \
    CFLAGS_EXTRA=-DPIPOS_ABI_TARGET=0x00010006

# 5. Nothing is newer than 2.0: the calls of 1.1 to 1.6 build at ABI=2.0.
for call in 'pip_sample_queue(0, 0)' 'pip_sample_rate(8000)' 'pip_sound_kind(PIP_SND_RADIO)' \
            'pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK)' 'pip_sound_store()'; do
    use "$call"
    rm -rf "$tmp/new/b20"
    make -s -C "$tmp/new" ABI=2.0 BUILD=b20 >/dev/null || fail "$call does not build at ABI 2.0"
done

# 6. A source written for 1.x does not compile: a button of 1.x, or
#    pip_read_dial() with no argument.
use 'pip_log(PIP_BTN_SELECT ? "x" : "y")'
refused "PIP_BTN_SELECT" "error" ABI=2.0
use 'pip_read_dial()'
refused "pip_read_dial" "error" ABI=2.0

# 7. A change of ABI rebuilds the startup code and the sources. 2.0 has
#    no second valid value, so a build with no ABI, then ABI=2.1 in the
#    same folder, must fail at compile time.
hello BUILD=re
if out=$(make -s -C "$tmp/proj" PIPOS_SDK="$root/sdk" BUILD=re ABI=2.1 2>&1); then
    fail "ABI=2.1 after a build with no ABI did not fail"
fi
printf '%s\n' "$out" | grep -q "is above the ABI of these headers" ||
    fail "ABI=2.1 after a build with no ABI: no message in: $out"

# 8. libpip.a is the same on two builds, with other file dates.
hello BUILD=liba
hello BUILD=libb
touch -t 200001020304 "$tmp/proj/libb/libpip/"*.o
rm "$tmp/proj/libb/libpip/libpip.a"
hello BUILD=libb
[ "$(sum "$tmp/proj/liba/libpip/libpip.a")" = "$(sum "$tmp/proj/libb/libpip/libpip.a")" ] ||
    fail "two builds of libpip.a differ"

echo "sdk_abi_target_test: passed"
