#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# The Rust compiler that MKRUST=yes builds with: its version, the build
# hosts, and the SHA-256 of each of the Rust project's own archives
# (RUST_URL).  To add a build host, name it in RUST_HOST.<system>-<cpu>
# (`uname -s' and `uname -m'), and add the two checksums.

RUST_VERSION=	1.100.1
RUST_URL=	https://static.rust-lang.org/dist

RUST_HOST.Linux-x86_64=		x86_64-unknown-linux-gnu
RUST_HOST.Linux-aarch64=	aarch64-unknown-linux-gnu
RUST_HOST.NetBSD-amd64=		x86_64-unknown-netbsd

# The compiler, for a build host.
RUST_SHA256.rustc.x86_64-unknown-linux-gnu= \
	e8e8f0a79da23a7526aea34f2da59e96ea8f51e4ef5e5a3831f71f41e63a495e
RUST_SHA256.rustc.aarch64-unknown-linux-gnu= \
	1c195c642704e29d908f784e4df6b3fd90bc792f8ac8a1b222b1dfa36c8f9e40
RUST_SHA256.rustc.x86_64-unknown-netbsd= \
	1da8d979a1120517c906d4158192190364c759eb034fec8dd637e064f05d534c

# The standard library: the build host's own, and the target's.
RUST_SHA256.rust-std.x86_64-unknown-linux-gnu= \
	27c6ff8ce7d6a968dc98c74e0c214a92a1e7b61d7c2b027189040bc649a4bdc1
RUST_SHA256.rust-std.aarch64-unknown-linux-gnu= \
	0d3133492cb063e54073458f05dc59d7ec05a944f6942f47854b6aef74b6ec26
RUST_SHA256.rust-std.x86_64-unknown-netbsd= \
	1f8c8078a053c6e7d76607a1ca9d5010a6873dbb7ab2de96f0f40ce531de8f05

# The library's sources, for the targets the compiler knows but the Rust
# project makes no library for: it is compiled here (mkstd.sh).
RUST_STD_BUILD=	aarch64-unknown-netbsd
RUST_SHA256.rust-src= \
	7fa2b6310c255785f6567c5745b38a7c75070703f777d0c8c53a867019b31128
