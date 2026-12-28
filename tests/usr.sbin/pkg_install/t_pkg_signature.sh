#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# Signed packages.  The signature has a hash for each block of 64 KB.

# Make a package of the given size, which must leave room for the end of
# the archive.  The data reach into the last block.
make_package()
{
	echo '@name test-1.0' > +CONTENTS
	dd if=/dev/urandom of=data bs=1024 count=$(($1 / 1024 - 16)) \
	    2> /dev/null
	tar --format ustar -cf test.tgz +CONTENTS data
	# Zeros up to this size.
	dd if=/dev/null of=test.tgz bs=1 seek=$1 2> /dev/null
	atf_check_equal $1 "$(stat -f %z test.tgz)"
}

make_certificate()
{
	cat > cert.conf << EOT
[req]
distinguished_name = dn
prompt = no
x509_extensions = ext
[dn]
CN = test
[ext]
basicConstraints = critical,CA:FALSE
keyUsage = digitalSignature
extendedKeyUsage = codeSigning,emailProtection
EOT
	atf_check -o ignore -e ignore openssl req -x509 -newkey rsa:2048 \
	    -nodes -days 2 -config cert.conf -keyout key.pem -out cert.pem
	echo "CERTIFICATE_ANCHOR_PKGS=$PWD/cert.pem" > pkg_install.conf
}

check_size()
{
	make_certificate
	make_package $1
	atf_check -o ignore -e ignore -x \
	    "timeout 20 pkg_admin x509-sign-package test.tgz signed.tgz \
	    key.pem cert.pem"
	atf_check -o ignore -e not-match:"Invalid signature" \
	    -e not-match:"Short read" \
	    pkg_admin -C "$PWD/pkg_install.conf" check-signature signed.tgz
}

atf_test_case partial_block
partial_block_head()
{
	atf_set descr "Sign and check a package with a partial last block"
	atf_set require.progs openssl pkg_admin
}
partial_block_body()
{
	check_size 163840
}

atf_test_case full_block
full_block_head()
{
	atf_set descr "Sign and check a package with a full last block"
	atf_set require.progs openssl pkg_admin
}
full_block_body()
{
	check_size 131072
}

atf_test_case changed
changed_head()
{
	atf_set descr "A changed package does not pass the check"
	atf_set require.progs openssl pkg_admin
}
changed_body()
{
	check_size 163840
	# The end of the data, in the last block of the package.
	size=$(stat -f %z signed.tgz)
	printf 'changed' | dd of=signed.tgz bs=1 seek=$((size - 24000)) \
	    conv=notrunc 2> /dev/null
	atf_check -s not-exit:0 -o ignore -e match:"Invalid signature" \
	    pkg_admin -C "$PWD/pkg_install.conf" check-signature signed.tgz
}

atf_init_test_cases()
{
	atf_add_test_case partial_block
	atf_add_test_case full_block
	atf_add_test_case changed
}
