# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause

atf_test_case compat_load cleanup
compat_load_head() {
	atf_set "descr" "Every compat module installed for this kernel loads"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
# Loaded (not built-in) modules, one name per line.
loaded_modules() {
	modstat | awk 'NR > 1 && $6 != "-" { print $1 }' | sort
}

compat_load_body() {
	moddir=/stand/$(sysctl -n hw.machine)/$(sysctl -n kern.osrelease)/modules
	[ -d "$moddir" ] || atf_skip "no modules in $moddir"
	[ "$(sysctl -n kern.securelevel)" -le 0 ] ||
	    atf_skip "the securelevel forbids loading modules"

	loaded_modules >before
	bad=
	n=0
	for d in "$moddir"/compat_*; do
		m=${d##*/}
		[ -f "$d/$m.kmod" ] || continue
		n=$((n + 1))
		# Already present (built in, loaded, or pulled in by an
		# earlier one): it linked.
		if modstat -n "$m" 2>/dev/null | grep -q "^$m[[:space:]]"; then
			continue
		fi
		if ! modload "$m" >out 2>&1; then
			echo "$m: $(cat out)"
			bad="$bad $m"
		fi
	done
	[ $n -gt 0 ] || atf_skip "no compat modules installed"
	[ -z "$bad" ] || atf_fail "do not load:$bad"
}
compat_load_cleanup() {
	# Unload whatever the body added, dependencies included; a module
	# others still need goes on a later pass.
	[ -f before ] || return 0
	while :; do
		progress=false
		for m in $(loaded_modules | comm -13 before -); do
			modunload "$m" >/dev/null 2>&1 && progress=true
		done
		$progress || break
	done
}

atf_init_test_cases() {
	atf_add_test_case compat_load
}
