------------------------------ MODULE PathWalk ------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * A walk along names in the cache that writes to no shared memory.
 *
 * Every directory has a sequence count, odd while somebody who holds its lock
 * changes its names or its permission.  The walk reads the count of a
 * directory, its permission and the name; then the count of the directory
 * found; and only then looks whether the first count is still the same.  At
 * the end it takes a reference, if there is any, and looks once more.
 *
 * The memory of a vnode stays a vnode, but it can be freed and be another
 * vnode at once.  The count goes on through that.
 *
 * The path has two names: "Root" has the first, what it finds has the second.
 *
 * Variants, which break Right or Alive:
 *	CONFIRM = FALSE		the count of the directory is not read again
 *	HAND = FALSE		it is, but before the count of the next one is
 *				read
 *	RECHECK = FALSE		nothing is looked at after the reference
 *	KEEPSEQ = FALSE		a vnode that is used again starts with count 0
 *	MODESEQ = FALSE		chmod does not change the count
 *	ODD = FALSE		the walk does not mind an odd count
 * and one that breaks only Both:
 *	NEWSEQ = FALSE		a new name does not change the count
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS Vnodes, Root, None, MaxSeq, MaxGen,
	  CONFIRM, HAND, RECHECK, KEEPSEQ, MODESEQ, ODD, NEWSEQ

VARIABLES
	seq,		\* sequence count of each vnode
	name,		\* the vnode its one name leads to, or None
	mode,		\* TRUE: the caller may search it
	gen,		\* which vnode this memory is now (ghost)
	live,		\* FALSE: free memory
	use,		\* references
	wpc, wd, wnew,	\* the writer: what it does, where, with what
	pc, dir, s, nxt, t, hop, dgen, ngen,
	then		\* what nxt was when dir was confirmed (ghost)

wvars == <<wpc, wd, wnew>>
rvars == <<pc, dir, s, nxt, t, hop, dgen, ngen, then>>
mem == <<seq, name, mode, gen, live, use>>
vars == <<mem, wvars, rvars>>

Init ==
	/\ seq = [v \in Vnodes |-> 0]
	/\ name \in [Vnodes -> Vnodes \cup {None}]
	/\ \A v \in Vnodes : name[v] # Root /\ name[v] # v
	/\ \A v, w \in Vnodes : v # w /\ name[v] = name[w] => name[v] = None
	/\ mode \in [Vnodes -> BOOLEAN]
	/\ gen = [v \in Vnodes |-> 0]
	/\ live = [v \in Vnodes |-> TRUE]
	/\ use = [v \in Vnodes |-> 0]
	/\ wpc = "idle" /\ wd = Root /\ wnew = None
	/\ pc = "start" /\ dir = Root /\ s = 0 /\ nxt = None /\ t = 0
	/\ hop = 1 /\ dgen = 0 /\ ngen = 0 /\ then = <<None, FALSE>>

Even(n) == n % 2 = 0
Linked(v) == \E d \in Vnodes : name[d] = v

(* The writer holds the lock of wd between "begin" and "end". *)
Begin(what, d, new) ==
	/\ wpc = "idle" /\ live[d] /\ seq[d] < MaxSeq
	/\ wpc' = what /\ wd' = d /\ wnew' = new
	/\ seq' = IF (what = "link" /\ ~NEWSEQ) \/ (what = "chmod" /\ ~MODESEQ) THEN seq
		  ELSE [seq EXCEPT ![d] = @ + 1]
	/\ UNCHANGED <<name, mode, gen, live, use, rvars>>

Change ==
	/\ \/ wpc = "unlink" /\ name' = [name EXCEPT ![wd] = None]
	      /\ UNCHANGED mode
	   \/ wpc = "link" /\ name' = [name EXCEPT ![wd] = wnew]
	      /\ UNCHANGED mode
	   \/ wpc = "chmod" /\ mode' = [mode EXCEPT ![wd] = ~@]
	      /\ UNCHANGED name
	/\ wpc' = IF (wpc = "link" /\ ~NEWSEQ) \/ (wpc = "chmod" /\ ~MODESEQ) THEN "idle" ELSE "end"
	/\ UNCHANGED <<seq, gen, live, use, wd, wnew, rvars>>

End ==
	/\ wpc = "end" /\ wpc' = "idle"
	/\ seq' = [seq EXCEPT ![wd] = @ + 1]
	/\ UNCHANGED <<name, mode, gen, live, use, wd, wnew, rvars>>

(* Reclaim: nobody has a reference or a name for it; its own name goes first. *)
Free(v) ==
	/\ wpc = "idle" /\ v # Root /\ live[v] /\ use[v] = 0
	/\ ~Linked(v) /\ name[v] = None
	/\ live' = [live EXCEPT ![v] = FALSE]
	/\ UNCHANGED <<seq, name, mode, gen, use, wvars, rvars>>

(* Another vnode in the same memory, with a permission of its own. *)
Reuse(v, m) ==
	/\ wpc = "idle" /\ ~live[v] /\ gen[v] < MaxGen
	/\ live' = [live EXCEPT ![v] = TRUE]
	/\ gen' = [gen EXCEPT ![v] = @ + 1]
	/\ mode' = [mode EXCEPT ![v] = m]
	/\ seq' = [seq EXCEPT ![v] = IF KEEPSEQ THEN @ + 2 ELSE 0]
	/\ UNCHANGED <<name, use, wvars, rvars>>

Writer ==
	\/ \E d \in Vnodes :
		\/ name[d] # None /\ Begin("unlink", d, None)
		\/ Begin("chmod", d, None)
		\/ \E v \in Vnodes \ {Root, d} : live[v] /\ ~Linked(v) /\
			name[d] = None /\ name[v] # d /\ Begin("link", d, v)
	\/ Change \/ End
	\/ \E v \in Vnodes : Free(v) \/ \E m \in BOOLEAN : Reuse(v, m)

(* The walk. *)
R(from, to) == pc = from /\ pc' = to
GiveUp == pc' = "gaveup" /\ UNCHANGED <<mem, wvars, dir, s, nxt, t, hop, dgen, ngen, then>>

Start ==	(* the count of the first directory *)
	/\ R("start", "mode") /\ s' = seq[dir] /\ dgen' = gen[dir]
	/\ UNCHANGED <<mem, wvars, dir, nxt, t, hop, ngen, then>>

Mode ==
	/\ pc = "mode"
	/\ IF (ODD /\ ~Even(s)) \/ ~mode[dir] THEN GiveUp
	   ELSE pc' = "name" /\ UNCHANGED <<mem, wvars, dir, s, nxt, t, hop, dgen, ngen, then>>

Name ==
	/\ pc = "name"
	/\ IF name[dir] = None THEN GiveUp
	   ELSE /\ nxt' = name[dir] /\ ngen' = gen[name[dir]]
		/\ pc' = IF hop = 2 THEN "ref" ELSE IF HAND THEN "nseq" ELSE "confirm"
		/\ UNCHANGED <<mem, wvars, dir, s, t, hop, dgen, then>>

NextSeq ==
	/\ R("nseq", IF HAND THEN "confirm" ELSE "step")
	/\ t' = seq[nxt]
	/\ UNCHANGED <<mem, wvars, dir, s, nxt, hop, dgen, ngen, then>>

Confirm ==
	/\ pc = "confirm"
	/\ IF CONFIRM /\ seq[dir] # s THEN GiveUp
	   ELSE /\ pc' = IF HAND THEN "step" ELSE "nseq"
		/\ then' = <<name[nxt], mode[nxt]>>
		/\ UNCHANGED <<mem, wvars, dir, s, nxt, t, hop, dgen, ngen>>

Step ==
	/\ R("step", "mode")
	/\ dir' = nxt /\ s' = t /\ dgen' = ngen /\ hop' = 2
	/\ UNCHANGED <<mem, wvars, nxt, t, ngen, then>>

Ref ==		(* vcache_tryvget() *)
	/\ pc = "ref"
	/\ IF ~live[nxt] THEN GiveUp
	   ELSE /\ use' = [use EXCEPT ![nxt] = @ + 1] /\ pc' = "last"
		/\ UNCHANGED <<seq, name, mode, gen, live, wvars, dir, s, nxt, t, hop, dgen, ngen, then>>

Last ==
	/\ pc = "last"
	/\ IF RECHECK /\ seq[dir] # s
	   THEN /\ use' = [use EXCEPT ![nxt] = @ - 1] /\ pc' = "gaveup"
		/\ UNCHANGED <<seq, name, mode, gen, live, wvars, dir, s, nxt, t, hop, dgen, ngen, then>>
	   ELSE pc' = "done" /\ UNCHANGED <<mem, wvars, dir, s, nxt, t, hop, dgen, ngen, then>>

Walk == Start \/ Mode \/ Name \/ NextSeq \/ Confirm \/ Step \/ Ref \/ Last
Next == Writer \/ Walk
Spec == Init /\ [][Next]_vars

(* When a directory has been confirmed, this very moment: the caller could
 * search it, the name was there and led to nxt, and dir is still the vnode it
 * was when its name was read.  Holding the locks of both gives the same. *)
Hop == live[dir] /\ gen[dir] = dgen /\ mode[dir] /\ name[dir] = nxt
Right ==
	[][/\ (pc = "confirm" /\ pc' \in {"step", "nseq"} => Hop)
	   /\ (pc = "last" /\ pc' = "done" => Hop /\ gen[nxt] = ngen)]_vars
(* And both steps at one moment, when the first directory was confirmed. *)
Both == pc = "done" => then = <<nxt, TRUE>>
Alive == pc = "done" => live[nxt] /\ use[nxt] > 0
=============================================================================
