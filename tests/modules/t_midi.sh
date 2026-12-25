#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# midi(4) and sequencer(4), with the port of the midi_tester module.

module=midi_tester

# load [property ...]: sets midi and dev
load()
{
	[ "$(sysctl -n kern.securelevel)" -le 0 ] ||
	    atf_skip "the securelevel forbids loading a module"
	modload "$@" $(atf_get_srcdir)/$module/$module.kmod 2>load.err || {
		cat load.err
		atf_skip "can't load $module"
	}
	midi=$(drvctl -nl fakemidi0)
	[ -n "$midi" ] || atf_skip "the kernel needs midi* at midibus?"
	dev=/dev/r$midi
	[ -c $dev ] || atf_skip "there is no $dev"
}

need_sequencer()
{
	[ -c /dev/music ] || atf_skip "there is no /dev/music"
	$(atf_get_srcdir)/h_midi open /dev/music || atf_skip "no sequencer"
}

# Not loaded when the body skipped; a cleanup must succeed.
unload()
{
	modunload $module >/dev/null 2>&1 || true
}

no_bad_close()
{
	atf_check -o inline:"0\n" sysctl -n kern.midi_tester_bad
}

midi_head()
{
	atf_set "descr" "$1"
	atf_set "require.user" "root"
	atf_set "timeout" "120"
}

atf_test_case fail cleanup
fail_head()
{
	midi_head "midi(4) can be opened after an open that failed"
}
fail_body()
{
	load -b fail=true
	atf_check -s exit:1 -e match:"Input/output error" \
	    $(atf_get_srcdir)/h_midi open $dev
	atf_check $(atf_get_srcdir)/h_midi open $dev
	no_bad_close
	atf_check modunload $module
}
fail_cleanup()
{
	unload
}

atf_test_case revoke cleanup
revoke_head()
{
	midi_head "Revoke midi(4) while it is being opened"
}
revoke_body()
{
	load -b slow=true
	atf_check $(atf_get_srcdir)/h_midi revoke $dev
	no_bad_close
	atf_check modunload $module
}
revoke_cleanup()
{
	unload
}

atf_test_case open_detach cleanup
open_detach_head()
{
	midi_head "Detach a port while it is being opened"
}
open_detach_body()
{
	load -b slow=true
	$(atf_get_srcdir)/h_midi open $dev 2>/dev/null &
	sleep 0.3
	atf_check drvctl -d fakemidi0
	wait
	no_bad_close
	atf_check modunload $module
}
open_detach_cleanup()
{
	unload
}

atf_test_case seq_revoke cleanup
seq_revoke_head()
{
	midi_head "Revoke sequencer(4) while it is being opened"
}
seq_revoke_body()
{
	load -b slow=true
	need_sequencer
	atf_check $(atf_get_srcdir)/h_midi revoke /dev/music
	no_bad_close
	atf_check modunload $module
}
seq_revoke_cleanup()
{
	unload
}

atf_test_case seq_write cleanup
seq_write_head()
{
	midi_head "Revoke sequencer(4) while a writer waits for room"
}
seq_write_body()
{
	load
	need_sequencer
	atf_check $(atf_get_srcdir)/h_midi write /dev/music
	no_bad_close
	atf_check modunload $module
}
seq_write_cleanup()
{
	unload
}

atf_init_test_cases()
{
	atf_add_test_case fail
	atf_add_test_case revoke
	atf_add_test_case open_detach
	atf_add_test_case seq_revoke
	atf_add_test_case seq_write
}
