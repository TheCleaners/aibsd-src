#! /bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# mkstd.sh RUSTDIR SOURCE TARGET VERSION
#
# Compile Rust's standard library for TARGET from SOURCE, the directory
# "library" of the Rust project's rust-src archive, with the compiler
# RUSTDIR/bin/rustc, and install it there.  The crates that others wrote
# are in the archive (vendor/), so nothing is downloaded, and the library
# declares the C functions it calls, so no C headers are needed.
#
# This is what "cargo build -Z build-std=std,panic_unwind,panic_abort
# -Z build-std-features=panic-unwind,backtrace -v" runs.  With a new
# version, compare; the crates' build.rs choose the --cfg words that are
# not features.

set -eu

rustdir=$1 src=$2 target=$3 version=$4

case $target in
aarch64-*-netbsd)
	builtins="f16_enabled f128_enabled mem_unaligned";;
*)	echo "${0##*/}: which --cfg words compiler_builtins needs for" \
	    "$target is not known" >&2
	exit 1;;
esac

out=$rustdir/lib/rustlib/$target/lib
rm -rf "$out"
mkdir -p "$out"
# The library is to have no path of this build host.
cd "$src"

# The library uses what only an unreleased compiler allows.
RUSTC_BOOTSTRAP=1; export RUSTC_BOOTSTRAP
STD_ENV_ARCH=${target%%-*}; export STD_ENV_ARCH

# crate NAME EDITION FILE CRATES [CFG ...]: compile one crate, which uses
# CRATES, from FILE.  "priv:X" is a crate X not seen by std's users, and
# "X=Y" the crate Y, called X.
crate() {
	name=$1 edition=$2 file=$3 deps=$4
	shift 4
	for cfg; do
		shift
		case $cfg in
		+*)	set -- "$@" --cfg "feature=\"${cfg#+}\"";;
		*)	set -- "$@" --cfg "$cfg";;
		esac
	done
	for dep in $deps; do
		as=${dep%%=*} lib=${dep##*[:=]}
		set -- "$@" --extern "$as=$out/lib$lib-$version.rlib"
	done
	"$rustdir/bin/rustc" --crate-name "$name" --edition "$edition" \
	    --crate-type rlib --target "$target" \
	    -C opt-level=3 -C codegen-units=1 -C strip=debuginfo \
	    -C metadata="$version" -C extra-filename="-$version" \
	    -Z force-unstable-if-unmarked -Z unstable-options \
	    --cap-lints allow \
	    --remap-path-prefix "$src=/rustc/$version/library" \
	    -L "$out" --out-dir "$out" "$@" "$file"
}

# vendor NAME: the first file of the crate NAME of others.
vendor() {
	echo vendor/$1-[0-9]*/src/lib.rs
}

core=core=rustc_std_workspace_core
alloc=alloc=rustc_std_workspace_alloc

crate core 2024 core/src/lib.rs ""
crate compiler_builtins 2024 \
    compiler-builtins/compiler-builtins/src/lib.rs core \
    +arch +compiler-builtins +default +unmangled-names \
    intrinsics_enabled optimizations_enabled $builtins
crate rustc_std_workspace_core 2024 rustc-std-workspace-core/lib.rs \
    "core priv:compiler_builtins"
crate alloc 2024 alloc/src/lib.rs "core priv:compiler_builtins"
crate rustc_std_workspace_alloc 2024 rustc-std-workspace-alloc/lib.rs alloc
crate libc 2021 "$(vendor libc)" rustc_std_workspace_core \
    +align +rustc-dep-of-std +rustc-std-workspace-core
crate memchr 2021 "$(vendor memchr)" $core +core +rustc-dep-of-std
crate adler2 2021 "$(vendor adler2)" $core +core +rustc-dep-of-std
crate rustc_demangle 2015 "$(vendor rustc-demangle)" $core \
    +core +rustc-dep-of-std
crate cfg_if 2018 "$(vendor cfg-if)" $core +core +rustc-dep-of-std
crate rustc_literal_escaper 2021 "$(vendor rustc-literal-escaper)" $core \
    +rustc-dep-of-std
crate unwind 2024 unwind/src/lib.rs "$core libc"
crate panic_abort 2024 panic_abort/src/lib.rs "$core alloc"
crate panic_unwind 2024 panic_unwind/src/lib.rs "$core alloc libc unwind"
crate gimli 2024 "$(vendor gimli)" "$core $alloc" \
    +read +read-core +rustc-dep-of-std
crate hashbrown 2024 "$(vendor hashbrown)" "$core $alloc" \
    +alloc +core +nightly +rustc-dep-of-std +rustc-internal-api
crate miniz_oxide 2021 "$(vendor miniz_oxide)" "$core $alloc adler2" \
    +alloc +core +rustc-dep-of-std
crate object 2018 "$(vendor object)" "$core $alloc memchr" \
    +alloc +archive +coff +core +elf +macho +pe +read_core \
    +rustc-dep-of-std +unaligned +xcoff core_error
crate std_detect 2024 std_detect/src/lib.rs "$core $alloc libc"
crate addr2line 2018 "$(vendor addr2line)" "$core $alloc gimli" \
    +alloc +core +rustc-dep-of-std
crate std 2024 std/src/lib.rs "alloc core libc std_detect priv:addr2line
    priv:cfg_if priv:hashbrown priv:miniz_oxide priv:object
    priv:panic_abort priv:panic_unwind priv:rustc_demangle priv:unwind" \
    +addr2line +backtrace +miniz_oxide +object +panic-unwind \
    backtrace_in_libstd
crate proc_macro 2024 proc_macro/src/lib.rs "core rustc_literal_escaper std" \
    +default +rustc-dep-of-std
