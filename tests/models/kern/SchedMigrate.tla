---------------------------- MODULE SchedMigrate ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The run queues while LWPs migrate and their priorities change
 * (sys/kern/kern_runq.c: sched_enqueue, sched_dequeue, sched_nextlwp,
 * sched_catchlwp, sched_idle_migrate, sched_preempted, sched_takecpu,
 * sched_goes_to;
 * kern_synch.c: nextlwp, mi_switch, setrunnable, sched_changepri,
 * sched_lendpri; kern_lwp.c: lwp_migrate; kern_sleepq.c: sleepq_enter,
 * sleepq_enqueue, sleepq_remove; sys_sched.c: sched_affinity_assign;
 * kern_cpu.c: cpu_xc_offline).
 *
 * An LWP that runs cannot be moved: lwp_migrate() notes the CPU it is
 * to go to in l_target_cpu.  When it next switches away it goes on its
 * CPU's run queue as usual, spc_migrating points to it, and as long as
 * that is set the CPU runs only its idle LWP, which moves it.  From the
 * switch until then the LWP is an ordinary member of a run queue: its
 * priority may change, which takes it off the queue and puts it back,
 * and another CPU may steal it.
 *
 * The state is one record, S, and the functions of the kernel are
 * operators from S to S.  A function that asserts something puts the
 * name of an assertion that fails in S.bad.  Locks are apart: q the
 * spc_mutex and l the spc_lwplock of each CPU, one sleep queue lock,
 * and cpu_lock.  What is done with a lock held and is not seen without
 * it is one step.  lwp_lock() is one step: it tries again until it has
 * the lock l_mutex points to.  mutex_tryenter() may also fail when the
 * lock is free, since its holder's steps are joined into one here.
 *
 * Steps (labels) and the code:
 *   "top"	an LWP runs: yields, sleeps, stops, exits, or enters or
 *		leaves a curlwp_bind() section
 *   "yield"	lwp_lock(l) before mi_switch()
 *   "slpq", "slp"  sleepq_enter, sleepq_enqueue; or, with a signal
 *		pending, lwp_unsleep() of itself (sleepq_block)
 *   "halt"	l_stat = LSSTOP or LSZOMB, and the lock dropped again
 *   "sw"	spc_lock; mi_switch() up to cpu_switchto()
 *   "swto"	the new LWP clears the old one's LP_RUNNING and unlocks it
 *   "idle"	sched_idle: is spc_migrating set?
 *   "im"	spc_lock in sched_idle_migrate
 *   "imlook"	its loop, up to the lock of the target's queue
 *   "imlock"	spc_lock(tci) with ci < tci
 *   "imtci", "imci"  the two locks taken again in order
 *   "immove"	the move
 *   "steal", "catch"  spc_dlock, sched_catchlwp
 *   "off", "offl"  cpu_xc_offline
 *   "pri", "priq"  lwp_changepri or lwp_lendpri; sched_resched_cpu
 *   "aff", "affq"  sched_affinity_assign and lwp_migrate, also as
 *		_pset_bind() calls it; sched_resched_cpu
 *   "wake", "setrun"  sleepq_remove; lwp_continue, proc_stop of a
 *		sleeping LWP; setrunnable up to spc_lock, and after
 *
 * The choices of a CPU that rest on load, cache warmth or topology
 * (sched_takecpu, sched_bestcpu, sched_preempted, what sched_catchlwp
 * passes over) are any choice sched_migratable() allows.  Affinity
 * sets are for LWPs that are not bound.  LSSUSPENDED is LSSTOP without a sleep
 * queue; LSIDL, soft interrupt LWPs and the order within one priority
 * are left out.
 *
 * Ghosts: moving[l] is the CPU whose spc_migrating was set for l by
 * mi_switch(); asked[l] that a target was set since l last arrived by
 * migration or theft; left[l] that l has switched away, not bound,
 * since its affinity last changed while it was runnable; bcpu[l] the
 * CPU where l called curlwp_bind().
 *
 * Checked:
 * - Asserts: no assertion in the code fails; among them, that the run
 *   queue's lock is held and is the LWP's where a queue is changed.
 * - OneQueue: an LWP is on one run queue if it is runnable, that of its
 *   CPU and of its priority, else on none.
 * - Counts: spc_count, spc_mcount and spc_maxpriority are those of the
 *   queue.
 * - LockRule: l_mutex is the lock its state asks for (kern_lwp.c).
 * - OneCpu: a CPU runs one LWP, and l_cpu says which CPU that is.
 * - Migrating: an LWP spc_migrating points to is runnable on that CPU,
 *   not bound, and has a target.
 * - NotUndone: once mi_switch() has set out to migrate an LWP it stays
 *   so until the LWP is on another CPU or asked to stay.
 * - Affine: an LWP that has switched away since its affinity was set
 *   runs in its set; until then it has a target in the set (Kept).
 * - Settled: a target is one asked for since the LWP last moved.
 * - BoundStays: a bound LWP stays on its CPU.
 * - Online (SchedMigrate_offline.cfg): on a CPU that went offline an
 *   LWP runs only once more, if it was on its queue then.  An LWP that
 *   was in a curlwp_bind() section on that CPU stays until it sleeps;
 *   the configuration has no such sections.  Affine is left out there:
 *   an LWP all of whose CPUs are offline runs on another.
 * - Ends (SchedMigrate_live.cfg): a migration under way ends, and no
 *   lock is held for ever.
 *
 * Variants (Variant), each of which must break the property named,
 * with the operations (Ops) of SchedMigrate.cfg on two CPUs, "oldlock"
 * on three, "offcpu" and "order" with those of SchedMigrate_offline.cfg
 * and SchedMigrate_live.cfg:
 *   "code"       the code;
 *   "undo"       sched_dequeue() clears spc_migrating, as it did
 *                before (NotUndone);
 *   "undoaff"    the same with NotUndone left aside (Affine);
 *   "catchmigr"  sched_catchlwp() leaves spc_migrating (Migrating);
 *   "catchtarget" sched_catchlwp() leaves l_target_cpu (Settled);
 *   "norecheck"  after the locks are taken again sched_idle_migrate()
 *                moves the LWP it had seen (Asserts);
 *   "oldlock"    it does not notice another target then (Asserts);
 *   "nextlwp"    sched_nextlwp() does not look at spc_migrating
 *                (Migrating);
 *   "bound"      mi_switch() does not look at LP_BOUND (Migrating);
 *   "sameearly"  lwp_migrate() looks whether the LWP is there already
 *                before it looks for an earlier target (Kept);
 *   "running"    lwp_migrate() goes by l_stat alone (OneCpu);
 *   "prifirst"   the priority is changed before the LWP is taken off
 *                its queue (Asserts);
 *   "setlock"    sched_idle_migrate() leaves l_mutex as it is (Asserts);
 *   "wakecpu"    sleepq_remove() keeps the CPU (Affine);
 *   "mcount"     sched_dequeue() counts a bound LWP off spc_mcount
 *                (Counts);
 *   "stoplock"   lwp_migrate() leaves a stopped LWP the lock of the CPU
 *                it was on (LockRule);
 *   "runcpu"     lwp_migrate() moves an LWP on a run queue by l_cpu
 *                alone, like one asleep (OneQueue);
 *   "takebound"  sched_takecpu() does not look at LP_BOUND (BoundStays);
 *   "offcpu"     cpu_xc_offline() passes over an LWP on another CPU
 *                whose target is this one, as it did before (Online);
 *   "order"      sched_idle_migrate() waits for the target's lock in
 *                either order (Ends).
 *)
EXTENDS Integers, FiniteSets, TLC

CONSTANTS NCpu, NLwp, MaxPri, Ops, Variant

Cpus == 0..(NCpu - 1)
Lwps == 1..NLwp
Pris == 1..MaxPri
Idle == 0		\* the idle LWP, and "no LWP"
NoCpu == -1
Free == -1
PriAgent == 10
AffAgent == 11
WakeAgent == 12

Q(c) == <<"q", c>>
Lw(c) == <<"l", c>>
Slq == <<"s", 0>>
CpuLock == <<"cpu", 0>>
Locks == {Q(c) : c \in Cpus} \cup {Lw(c) : c \in Cpus} \cup {Slq, CpuLock}

Max(a, b) == IF a > b THEN a ELSE b
MaxOf(X) == IF X = {} THEN 0 ELSE CHOOSE x \in X : \A y \in X : y <= x
If(b, x) == IF b THEN {x} ELSE {}

EPri(s, l) == Max(s.pri[l], s.inh[l])		\* lwp_eprio
Allowed(s, l) == s.aff[l] \cap s.online		\* sched_migratable

Enqueue(s, l, H) ==
    LET c == s.cpu[l]
        p == EPri(s, l)
    IN [s EXCEPT !.rq[c] = @ \cup {<<l, p>>},
                 !.count[c] = @ + 1,
                 !.mcount[c] = IF s.bound[l] THEN @ ELSE @ + 1,
                 !.maxpri[c] = Max(@, p),
                 !.bad = @ \cup If(~(s.mtx[l] = Q(c) /\ Q(c) \in H),
                                   "enqueue: lock")]

Dequeue(s, l, H) ==
    LET c == s.cpu[l]
        p == EPri(s, l)
        r == s.rq[c] \ {<<l, p>>}
    IN [s EXCEPT !.rq[c] = r,
                 !.count[c] = @ - 1,
                 !.mcount[c] = IF s.bound[l] /\ Variant # "mcount"
                               THEN @ ELSE @ - 1,
                 !.maxpri[c] = IF p = @ /\ ~\E e \in r : e[2] = p
                               THEN MaxOf({e[2] : e \in r}) ELSE @,
                 !.migr[c] = IF Variant \in {"undo", "undoaff"} /\ @ = l
                             THEN Idle ELSE @,
                 !.bad = @ \cup If(~(s.mtx[l] = Q(c) /\ Q(c) \in H),
                                   "dequeue: lock")
                           \cup If(<<l, p>> \notin s.rq[c], "dequeue: queue")
                           \cup If(p > s.maxpri[c], "dequeue: maxpriority")]

\* An LWP gets to another CPU's queue; both locks held.
Move(s, l, c, setlock, H) ==
    LET d == Dequeue(s, l, H)
        e == [d EXCEPT !.cpu[l] = c,
                       !.mtx[l] = IF setlock THEN Q(c) ELSE @,
                       !.moving[l] = NoCpu, !.asked[l] = FALSE,
                       !.bad = @ \cup If(s.stat[l] # "run", "move: LSRUN")]
    IN Enqueue(e, l, H)

\* mi_switch: an LWP that is LSONPROC yields.  A set: sched_preempted()
\* may pick a CPU of its own accord.
Yielded(s, l, c, H) ==
    IF l = Idle THEN {s}
    ELSE IF s.stat[l] # "onproc" THEN {[s EXCEPT !.left[l] = @ \/ ~s.bound[l]]}
    ELSE LET a == Enqueue([s EXCEPT !.stat[l] = "run", !.mtx[l] = Q(c),
                                    !.left[l] = @ \/ ~s.bound[l],
                                    !.bad = @ \cup If(s.mtx[l] # Lw(c),
                                                      "mi_switch: lwplock")],
                          l, H)
             T == {s.target[l]} \cup
                  (IF "preempted" \in Ops /\ s.target[l] = NoCpu
                   THEN Allowed(s, l) \ {c} ELSE {})
         IN {LET b == [a EXCEPT !.target[l] = t,
                                !.asked[l] = @ \/ t # s.target[l]]
             IN IF t # NoCpu /\ (~s.bound[l] \/ Variant = "bound")
                THEN [b EXCEPT !.migr[c] = l, !.moving[l] = c] ELSE b
             : t \in T}

\* sched_nextlwp
Next1(s, c) ==
    IF (s.migr[c] # Idle /\ Variant # "nextlwp") \/ s.count[c] = 0
    THEN {Idle}
    ELSE {e[1] : e \in {x \in s.rq[c] : x[2] = s.maxpri[c]}}

\* nextlwp, for an LWP from the queue
Chosen(s, l, c, H) ==
    LET d == Dequeue(s, l, H)
    IN [d EXCEPT !.stat[l] = "onproc", !.running[l] = TRUE,
                 !.mtx[l] = Lw(c),
                 !.bad = @ \cup If(s.cpu[l] # c, "nextlwp: cpu")]

\* sched_catchlwp
Catchable(s, c, t) ==
    {e[1] : e \in {x \in s.rq[t] : /\ x[2] = s.maxpri[t]
                                   /\ ~s.bound[x[1]]
                                   /\ c \in Allowed(s, x[1])}}
Caught(s, l, c, t, H) ==
    Move([s EXCEPT !.migr[t] = IF @ = l /\ Variant # "catchmigr"
                               THEN Idle ELSE @,
                   !.target[l] = IF Variant = "catchtarget"
                                 THEN @ ELSE NoCpu],
         l, c, TRUE, H)

\* lwp_migrate; NeedQ: it then locks the run queue to send a resched
LStat(s, l) == IF s.running[l] /\ Variant # "running"
               THEN "onproc" ELSE s.stat[l]
NeedQ(s, l, t) == s.target[l] = NoCpu /\ s.cpu[l] # t /\ LStat(s, l) = "onproc"
Migrate(s, l, t) ==
    IF Variant = "sameearly" /\ s.cpu[l] = t THEN s
    ELSE IF s.target[l] # NoCpu
    THEN [s EXCEPT !.target[l] = t, !.asked[l] = TRUE]
    ELSE IF s.cpu[l] = t THEN s
    ELSE CASE LStat(s, l) = "run" /\ Variant = "runcpu" ->
                [s EXCEPT !.cpu[l] = t]
           [] LStat(s, l) \in {"run", "onproc"} ->
                [s EXCEPT !.target[l] = t, !.asked[l] = TRUE]
           [] LStat(s, l) = "sleep" -> [s EXCEPT !.cpu[l] = t]
           [] LStat(s, l) = "stop" ->
                [s EXCEPT !.cpu[l] = t,
                          !.mtx[l] = IF s.wchan[l] \/ Variant = "stoplock"
                                     THEN @ ELSE Lw(t)]
           [] OTHER -> s

\* sched_goes_to: the LWPs cpu_xc_offline() sends elsewhere
GoesTo(s, l, c) ==
    IF s.target[l] # NoCpu /\ Variant # "offcpu" THEN s.target[l] = c
    ELSE s.cpu[l] = c /\ ~s.bound[l]

\* sched_takecpu: any CPU that will do; the one it was on if none does
TakeCpu(s, l) ==
    IF (s.bound[l] /\ Variant # "takebound") \/ Allowed(s, l) = {} \/
       Variant = "wakecpu"
    THEN {s.cpu[l]} ELSE Allowed(s, l)

\* sched_changepri, sched_lendpri
NewPri(s, l, f, p) ==
    IF f = "pri" THEN [s EXCEPT !.pri[l] = p] ELSE [s EXCEPT !.inh[l] = p]
ChangePri(s, l, f, p, H) ==
    IF s.stat[l] # "run" THEN NewPri(s, l, f, p)
    ELSE IF Variant = "prifirst"
    THEN Enqueue(Dequeue(NewPri(s, l, f, p), l, H), l, H)
    ELSE Enqueue(NewPri(Dequeue(s, l, H), l, f, p), l, H)

(*
--algorithm SchedMigrate {
variables
    \* Every LWP starts on the run queue of CPU 0.
    S = [stat |-> [l \in Lwps |-> "run"],
         running |-> [l \in Lwps |-> FALSE],	\* LP_RUNNING
         cpu |-> [l \in Lwps |-> 0],
         mtx |-> [l \in Lwps |-> Q(0)],
         target |-> [l \in Lwps |-> NoCpu],
         bound |-> [l \in Lwps |-> FALSE],
         aff |-> [l \in Lwps |-> Cpus],
         wchan |-> [l \in Lwps |-> FALSE],
         pri |-> [l \in Lwps |-> 1],
         inh |-> [l \in Lwps |-> 0],
         rq |-> [c \in Cpus |->
                 IF c = 0 THEN {<<l, 1>> : l \in Lwps} ELSE {}],
         count |-> [c \in Cpus |-> IF c = 0 THEN NLwp ELSE 0],
         mcount |-> [c \in Cpus |-> IF c = 0 THEN NLwp ELSE 0],
         maxpri |-> [c \in Cpus |-> IF c = 0 THEN 1 ELSE 0],
         migr |-> [c \in Cpus |-> Idle],	\* spc_migrating
         online |-> Cpus,
         moving |-> [l \in Lwps |-> NoCpu],
         asked |-> [l \in Lwps |-> FALSE],
         left |-> [l \in Lwps |-> TRUE],
         bcpu |-> [l \in Lwps |-> NoCpu],
         bad |-> {}];
    lock = [k \in Locks |-> Free];
    cur = [c \in Cpus |-> Idle];		\* curlwp

define {
    Held(self) == {k \in Locks : lock[k] = self}
    MtxOf(c, l) == IF l = Idle THEN Lw(c) ELSE S.mtx[l]
}

macro acquire(k) {
    await lock[k] = Free;
    lock[k] := self;
}

fair+ process (cpu \in Cpus)
variables new = Idle, tci = NoCpu, ml = Idle, dlock = FALSE, todo = {},
    st = "";
{
top:
    if (cur[self] = Idle) {
        goto idle;
    } else {
        either {
            goto yield;
        } or {
            await "sleep" \in Ops;
            goto slpq;
        } or {
            await "stop" \in Ops;
            st := "stop";
            goto halt;
        } or {
            await "exit" \in Ops;
            st := "zomb";
            goto halt;
        } or {
            await "bind" \in Ops;
            S.bound[cur[self]] := ~S.bound[cur[self]] ||
            S.bcpu[cur[self]] := IF S.bound[cur[self]] THEN NoCpu ELSE self ||
            S.left[cur[self]] := S.left[cur[self]] /\ self \in S.online;
            goto top;
        };
    };
yield:
    acquire(S.mtx[cur[self]]);
    goto sw;

slpq:
    acquire(Slq);
slp:
    await lock[S.mtx[cur[self]]] = Free;
    either {
        S.bad := S.bad \cup If(S.mtx[cur[self]] # Lw(self),
                               "sleepq: lwplock") ||
        S.mtx[cur[self]] := Slq ||
        S.stat[cur[self]] := "sleep" ||
        S.wchan[cur[self]] := TRUE;
        goto sw;
    } or {
        \* a signal: sleepq_remove() finds it LP_RUNNING, and it is
        \* as it was
        lock[Slq] := Free;
        goto top;
    };

halt:
    await lock[S.mtx[cur[self]]] = Free;
    S.stat[cur[self]] := st;
    st := "";
    goto yield;

sw:
    await lock[Q(self)] = Free;
    with (H = Held(self) \cup {Q(self)};
          s1 \in Yielded(S, cur[self], self, H);
          n \in Next1(s1, self)) {
        S := IF n = Idle THEN s1 ELSE Chosen(s1, n, self, H);
        if (n = cur[self]) {
            \* nothing to do but to unlock
            lock := [k \in Locks |-> IF lock[k] = self THEN Free
                                     ELSE lock[k]];
            goto top;
        } else {
            new := n;
            \* leave the old LWP locked
            lock := [k \in Locks |->
                     IF lock[k] = self \/ k = Q(self)
                     THEN IF k = (IF cur[self] = Idle THEN Lw(self)
                                  ELSE s1.mtx[cur[self]])
                          THEN self ELSE Free
                     ELSE lock[k]];
        };
    };
swto:
    if (cur[self] # Idle) {
        S.running[cur[self]] := FALSE ||
        S.bad := S.bad \cup If(~S.running[cur[self]], "mi_switch: running")
                       \cup If(lock[MtxOf(self, cur[self])] # self,
                               "mi_switch: unlock");
    };
    lock[MtxOf(self, cur[self])] := Free;
    cur[self] := new;
    new := Idle;
    goto top;

idle:
    if (S.migr[self] # Idle) {
        goto im;
    } else if (self \notin S.online \/ S.count[self] # 0) {
        goto toidle;
    } else {
        either {
            await "steal" \in Ops;
            with (t \in {x \in Cpus \ {self} : S.mcount[x] # 0}) tci := t;
            goto steal;
        } or {
            await "offline" \in Ops /\ S.online = Cpus;
            goto off;
        };
    };
toidle:
    \* the idle LWP switches if there is something to run
    if (S.count[self] = 0) {
        goto top;
    } else {
        acquire(Lw(self));
        goto sw;
    };

im:
    acquire(Q(self));
imlook:
    ml := S.migr[self];
    if (S.migr[self] = Idle) {
        if (dlock) {
            lock[Q(self)] := Free || lock[Q(tci)] := Free;
        } else {
            lock[Q(self)] := Free;
        };
        dlock := FALSE;
        tci := NoCpu;
        goto toidle;
    } else {
        with (l = S.migr[self]; t = S.target[S.migr[self]];
              keep = dlock /\ (tci = t \/ Variant = "oldlock");
              lk = IF dlock /\ ~keep
                   THEN [lock EXCEPT ![Q(tci)] = Free] ELSE lock) {
            if (t = NoCpu \/ t = self) {
                S.migr[self] := Idle || S.target[l] := NoCpu ||
                S.moving[l] := NoCpu || S.asked[l] := FALSE;
                lock := [lk EXCEPT ![Q(self)] = Free];
                dlock := FALSE;
                tci := NoCpu;
                goto toidle;
            } else if (keep) {
                tci := t;
                goto immove;
            } else {
                tci := t;
                dlock := TRUE;
                if (self < t \/ Variant = "order") {
                    lock := lk;
                    goto imlock;
                } else {
                    either {
                        await lk[Q(t)] = Free;
                        lock := [lk EXCEPT ![Q(t)] = self];
                        goto immove;
                    } or {
                        lock := [lk EXCEPT ![Q(self)] = Free];
                        goto imtci;
                    };
                };
            };
        };
    };
imlock:
    acquire(Q(tci));
    goto immove;
imtci:
    acquire(Q(tci));
imci:
    acquire(Q(self));
    if (Variant = "norecheck") {
        goto immove;
    } else {
        goto imlook;
    };
immove:
    S := Move([S EXCEPT !.migr[self] = Idle, !.target[ml] = NoCpu],
              ml, tci, Variant # "setlock", Held(self));
    lock := [k \in Locks |-> IF lock[k] = self THEN Free ELSE lock[k]];
    dlock := FALSE;
    tci := NoCpu;
    ml := Idle;
    goto toidle;

steal:
    acquire(Q(IF self < tci THEN self ELSE tci));
catch:
    await lock[Q(IF self < tci THEN tci ELSE self)] = Free;
    either {
        with (l \in Catchable(S, self, tci)) {
            S := Caught(S, l, self, tci, {Q(self), Q(tci)});
        };
    } or {
        skip;		\* too warm, or none that may come here
    };
    lock[Q(self)] := Free || lock[Q(tci)] := Free;
    tci := NoCpu;
    goto toidle;

off:
    \* in the cross-call thread of this CPU; one CPU of all goes
    await lock[CpuLock] = Free /\ S.online = Cpus;
    lock[CpuLock] := self;
    S.online := S.online \ {self};
    todo := Lwps;
offl:
    while (todo # {}) {
        with (l = CHOOSE x \in todo : \A y \in todo : x <= y) {
            await lock[S.mtx[l]] = Free;
            if (~GoesTo(S, l, self)) {
                S.left[l] := S.left[l] /\ (S.cpu[l] # self \/ S.stat[l] # "run");
                todo := todo \ {l};
            } else if (Allowed(S, l) = {}) {
                S.online := S.online \cup {self};
                todo := {};
            } else {
                with (d \in Allowed(S, l)) {
                    S := [Migrate(S, l, d) EXCEPT
                          !.left[l] = @ /\ S.stat[l] # "run",
                          !.bad = @ \cup If(NeedQ(S, l, d),
                                            "offline: LSONPROC")];
                };
                todo := todo \ {l};
            };
        };
    };
    lock[CpuLock] := Free;
    goto top;
}

fair+ process (lender = PriAgent)
variables pl = Idle;
{
pri:
    while (Ops \cap {"pri", "inh"} # {}) {
        with (l \in Lwps; f \in Ops \cap {"pri", "inh"};
              p \in IF f = "pri" THEN Pris ELSE {0, MaxPri}) {
            await lock[S.mtx[l]] = Free;
            await (IF f = "pri" THEN S.pri[l] ELSE S.inh[l]) # p;
            S := ChangePri(S, l, f, p, {S.mtx[l]});
            if (S.stat[l] = "onproc") {
                lock[S.mtx[l]] := PriAgent;
                pl := l;
            };
        };
priq:
        if (pl # Idle) {
            await lock[Q(S.cpu[pl])] = Free;
            lock[S.mtx[pl]] := Free;
            pl := Idle;
        };
    };
}

fair+ process (affinity = AffAgent)
variables al = Idle;
{
aff:
    while ("aff" \in Ops) {
        with (l \in Lwps; A \in SUBSET Cpus \ {{}}) {
            await lock[CpuLock] = Free;
            await lock[S.mtx[l]] = Free;
            await S.stat[l] # "zomb" /\ ~S.bound[l] /\ A # S.aff[l];
            if (A = Cpus) {
                S.aff[l] := A;		\* the restriction is lifted
            } else {
                with (d \in A \cap S.online; need = NeedQ(S, l, d)) {
                    S := [Migrate([S EXCEPT !.aff[l] = A], l, d) EXCEPT
                          !.left[l] = ~(S.stat[l] = "run" \/ S.running[l])];
                    if (need) {
                        lock[S.mtx[l]] := AffAgent;
                        al := l;
                    };
                };
            };
        };
affq:
        if (al # Idle) {
            await lock[Q(S.cpu[al])] = Free;
            lock[S.mtx[al]] := Free;
            al := Idle;
        };
    };
}

fair+ process (waker = WakeAgent)
variables wl = Idle, wn = NoCpu;
{
wake:
    while (Ops \cap {"sleep", "stop"} # {}) {
        with (l \in Lwps) {
            await lock[S.mtx[l]] = Free;
            either {				\* sleepq_remove
                await S.wchan[l];
                if (S.stat[l] = "stop") {
                    S.wchan[l] := FALSE || S.mtx[l] := Lw(S.cpu[l]);
                } else {
                    lock[S.mtx[l]] := WakeAgent;
                    wl := l;
                    with (c \in TakeCpu(S, l)) wn := c;
                };
            } or {				\* proc_stop, asleep
                await "stop" \in Ops /\ S.stat[l] = "sleep";
                S.stat[l] := "stop";
            } or {				\* setrunnable
                await S.stat[l] = "stop";
                if (S.wchan[l]) {
                    S.stat[l] := "sleep";
                } else if (S.running[l]) {
                    S.stat[l] := "onproc";
                } else {
                    lock[S.mtx[l]] := WakeAgent;
                    wl := l;
                    with (c \in TakeCpu(S, l)) wn := c;
                };
            };
        };
setrun:
        if (wl # Idle) {
            await lock[Q(wn)] = Free;
            lock[S.mtx[wl]] := Free;	\* the lock it had
            S := Enqueue([S EXCEPT !.cpu[wl] = wn, !.mtx[wl] = Q(wn),
                                   !.stat[wl] = "run", !.wchan[wl] = FALSE],
                         wl, {Q(wn)});
            wl := Idle;
            wn := NoCpu;
        };
    };
}
}
*)
\* BEGIN TRANSLATION
VARIABLES S, lock, cur, pc

(* define statement *)
Held(self) == {k \in Locks : lock[k] = self}
MtxOf(c, l) == IF l = Idle THEN Lw(c) ELSE S.mtx[l]

VARIABLES new, tci, ml, dlock, todo, st, pl, al, wl, wn

vars == << S, lock, cur, pc, new, tci, ml, dlock, todo, st, pl, al, wl, wn >>

ProcSet == (Cpus) \cup {PriAgent} \cup {AffAgent} \cup {WakeAgent}

Init == (* Global variables *)
        /\ S = [stat |-> [l \in Lwps |-> "run"],
                running |-> [l \in Lwps |-> FALSE],
                cpu |-> [l \in Lwps |-> 0],
                mtx |-> [l \in Lwps |-> Q(0)],
                target |-> [l \in Lwps |-> NoCpu],
                bound |-> [l \in Lwps |-> FALSE],
                aff |-> [l \in Lwps |-> Cpus],
                wchan |-> [l \in Lwps |-> FALSE],
                pri |-> [l \in Lwps |-> 1],
                inh |-> [l \in Lwps |-> 0],
                rq |-> [c \in Cpus |->
                        IF c = 0 THEN {<<l, 1>> : l \in Lwps} ELSE {}],
                count |-> [c \in Cpus |-> IF c = 0 THEN NLwp ELSE 0],
                mcount |-> [c \in Cpus |-> IF c = 0 THEN NLwp ELSE 0],
                maxpri |-> [c \in Cpus |-> IF c = 0 THEN 1 ELSE 0],
                migr |-> [c \in Cpus |-> Idle],
                online |-> Cpus,
                moving |-> [l \in Lwps |-> NoCpu],
                asked |-> [l \in Lwps |-> FALSE],
                left |-> [l \in Lwps |-> TRUE],
                bcpu |-> [l \in Lwps |-> NoCpu],
                bad |-> {}]
        /\ lock = [k \in Locks |-> Free]
        /\ cur = [c \in Cpus |-> Idle]
        (* Process cpu *)
        /\ new = [self \in Cpus |-> Idle]
        /\ tci = [self \in Cpus |-> NoCpu]
        /\ ml = [self \in Cpus |-> Idle]
        /\ dlock = [self \in Cpus |-> FALSE]
        /\ todo = [self \in Cpus |-> {}]
        /\ st = [self \in Cpus |-> ""]
        (* Process lender *)
        /\ pl = Idle
        (* Process affinity *)
        /\ al = Idle
        (* Process waker *)
        /\ wl = Idle
        /\ wn = NoCpu
        /\ pc = [self \in ProcSet |-> CASE self \in Cpus -> "top"
                                        [] self = PriAgent -> "pri"
                                        [] self = AffAgent -> "aff"
                                        [] self = WakeAgent -> "wake"]

top(self) == /\ pc[self] = "top"
             /\ IF cur[self] = Idle
                   THEN /\ pc' = [pc EXCEPT ![self] = "idle"]
                        /\ UNCHANGED << S, st >>
                   ELSE /\ \/ /\ pc' = [pc EXCEPT ![self] = "yield"]
                              /\ UNCHANGED <<S, st>>
                           \/ /\ "sleep" \in Ops
                              /\ pc' = [pc EXCEPT ![self] = "slpq"]
                              /\ UNCHANGED <<S, st>>
                           \/ /\ "stop" \in Ops
                              /\ st' = [st EXCEPT ![self] = "stop"]
                              /\ pc' = [pc EXCEPT ![self] = "halt"]
                              /\ S' = S
                           \/ /\ "exit" \in Ops
                              /\ st' = [st EXCEPT ![self] = "zomb"]
                              /\ pc' = [pc EXCEPT ![self] = "halt"]
                              /\ S' = S
                           \/ /\ "bind" \in Ops
                              /\ S' = [S EXCEPT !.bound[cur[self]] = ~S.bound[cur[self]],
                                                !.bcpu[cur[self]] = IF S.bound[cur[self]] THEN NoCpu ELSE self,
                                                !.left[cur[self]] = S.left[cur[self]] /\ self \in S.online]
                              /\ pc' = [pc EXCEPT ![self] = "top"]
                              /\ st' = st
             /\ UNCHANGED << lock, cur, new, tci, ml, dlock, todo, pl, al, wl, 
                             wn >>

yield(self) == /\ pc[self] = "yield"
               /\ lock[(S.mtx[cur[self]])] = Free
               /\ lock' = [lock EXCEPT ![(S.mtx[cur[self]])] = self]
               /\ pc' = [pc EXCEPT ![self] = "sw"]
               /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, 
                               wl, wn >>

slpq(self) == /\ pc[self] = "slpq"
              /\ lock[Slq] = Free
              /\ lock' = [lock EXCEPT ![Slq] = self]
              /\ pc' = [pc EXCEPT ![self] = "slp"]
              /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, 
                              wl, wn >>

slp(self) == /\ pc[self] = "slp"
             /\ lock[S.mtx[cur[self]]] = Free
             /\ \/ /\ S' = [S EXCEPT !.bad = S.bad \cup If(S.mtx[cur[self]] # Lw(self),
                                                           "sleepq: lwplock"),
                                     !.mtx[cur[self]] = Slq,
                                     !.stat[cur[self]] = "sleep",
                                     !.wchan[cur[self]] = TRUE]
                   /\ pc' = [pc EXCEPT ![self] = "sw"]
                   /\ lock' = lock
                \/ /\ lock' = [lock EXCEPT ![Slq] = Free]
                   /\ pc' = [pc EXCEPT ![self] = "top"]
                   /\ S' = S
             /\ UNCHANGED << cur, new, tci, ml, dlock, todo, st, pl, al, wl, 
                             wn >>

halt(self) == /\ pc[self] = "halt"
              /\ lock[S.mtx[cur[self]]] = Free
              /\ S' = [S EXCEPT !.stat[cur[self]] = st[self]]
              /\ st' = [st EXCEPT ![self] = ""]
              /\ pc' = [pc EXCEPT ![self] = "yield"]
              /\ UNCHANGED << lock, cur, new, tci, ml, dlock, todo, pl, al, wl, 
                              wn >>

sw(self) == /\ pc[self] = "sw"
            /\ lock[Q(self)] = Free
            /\ LET H == Held(self) \cup {Q(self)} IN
                 \E s1 \in Yielded(S, cur[self], self, H):
                   \E n \in Next1(s1, self):
                     /\ S' = (IF n = Idle THEN s1 ELSE Chosen(s1, n, self, H))
                     /\ IF n = cur[self]
                           THEN /\ lock' = [k \in Locks |-> IF lock[k] = self THEN Free
                                                            ELSE lock[k]]
                                /\ pc' = [pc EXCEPT ![self] = "top"]
                                /\ new' = new
                           ELSE /\ new' = [new EXCEPT ![self] = n]
                                /\ lock' = [k \in Locks |->
                                            IF lock[k] = self \/ k = Q(self)
                                            THEN IF k = (IF cur[self] = Idle THEN Lw(self)
                                                         ELSE s1.mtx[cur[self]])
                                                 THEN self ELSE Free
                                            ELSE lock[k]]
                                /\ pc' = [pc EXCEPT ![self] = "swto"]
            /\ UNCHANGED << cur, tci, ml, dlock, todo, st, pl, al, wl, wn >>

swto(self) == /\ pc[self] = "swto"
              /\ IF cur[self] # Idle
                    THEN /\ S' = [S EXCEPT !.running[cur[self]] = FALSE,
                                           !.bad = S.bad \cup If(~S.running[cur[self]], "mi_switch: running")
                                                         \cup If(lock[MtxOf(self, cur[self])] # self,
                                                                 "mi_switch: unlock")]
                    ELSE /\ TRUE
                         /\ S' = S
              /\ lock' = [lock EXCEPT ![MtxOf(self, cur[self])] = Free]
              /\ cur' = [cur EXCEPT ![self] = new[self]]
              /\ new' = [new EXCEPT ![self] = Idle]
              /\ pc' = [pc EXCEPT ![self] = "top"]
              /\ UNCHANGED << tci, ml, dlock, todo, st, pl, al, wl, wn >>

idle(self) == /\ pc[self] = "idle"
              /\ IF S.migr[self] # Idle
                    THEN /\ pc' = [pc EXCEPT ![self] = "im"]
                         /\ tci' = tci
                    ELSE /\ IF self \notin S.online \/ S.count[self] # 0
                               THEN /\ pc' = [pc EXCEPT ![self] = "toidle"]
                                    /\ tci' = tci
                               ELSE /\ \/ /\ "steal" \in Ops
                                          /\ \E t \in {x \in Cpus \ {self} : S.mcount[x] # 0}:
                                               tci' = [tci EXCEPT ![self] = t]
                                          /\ pc' = [pc EXCEPT ![self] = "steal"]
                                       \/ /\ "offline" \in Ops /\ S.online = Cpus
                                          /\ pc' = [pc EXCEPT ![self] = "off"]
                                          /\ tci' = tci
              /\ UNCHANGED << S, lock, cur, new, ml, dlock, todo, st, pl, al, 
                              wl, wn >>

toidle(self) == /\ pc[self] = "toidle"
                /\ IF S.count[self] = 0
                      THEN /\ pc' = [pc EXCEPT ![self] = "top"]
                           /\ lock' = lock
                      ELSE /\ lock[(Lw(self))] = Free
                           /\ lock' = [lock EXCEPT ![(Lw(self))] = self]
                           /\ pc' = [pc EXCEPT ![self] = "sw"]
                /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, 
                                wl, wn >>

im(self) == /\ pc[self] = "im"
            /\ lock[(Q(self))] = Free
            /\ lock' = [lock EXCEPT ![(Q(self))] = self]
            /\ pc' = [pc EXCEPT ![self] = "imlook"]
            /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, wl, 
                            wn >>

imlook(self) == /\ pc[self] = "imlook"
                /\ ml' = [ml EXCEPT ![self] = S.migr[self]]
                /\ IF S.migr[self] = Idle
                      THEN /\ IF dlock[self]
                                 THEN /\ lock' = [lock EXCEPT ![Q(self)] = Free,
                                                              ![Q(tci[self])] = Free]
                                 ELSE /\ lock' = [lock EXCEPT ![Q(self)] = Free]
                           /\ dlock' = [dlock EXCEPT ![self] = FALSE]
                           /\ tci' = [tci EXCEPT ![self] = NoCpu]
                           /\ pc' = [pc EXCEPT ![self] = "toidle"]
                           /\ S' = S
                      ELSE /\ LET l == S.migr[self] IN
                                LET t == S.target[S.migr[self]] IN
                                  LET keep == dlock[self] /\ (tci[self] = t \/ Variant = "oldlock") IN
                                    LET lk == IF dlock[self] /\ ~keep
                                              THEN [lock EXCEPT ![Q(tci[self])] = Free] ELSE lock IN
                                      IF t = NoCpu \/ t = self
                                         THEN /\ S' = [S EXCEPT !.migr[self] = Idle,
                                                                !.target[l] = NoCpu,
                                                                !.moving[l] = NoCpu,
                                                                !.asked[l] = FALSE]
                                              /\ lock' = [lk EXCEPT ![Q(self)] = Free]
                                              /\ dlock' = [dlock EXCEPT ![self] = FALSE]
                                              /\ tci' = [tci EXCEPT ![self] = NoCpu]
                                              /\ pc' = [pc EXCEPT ![self] = "toidle"]
                                         ELSE /\ IF keep
                                                    THEN /\ tci' = [tci EXCEPT ![self] = t]
                                                         /\ pc' = [pc EXCEPT ![self] = "immove"]
                                                         /\ UNCHANGED << lock, 
                                                                         dlock >>
                                                    ELSE /\ tci' = [tci EXCEPT ![self] = t]
                                                         /\ dlock' = [dlock EXCEPT ![self] = TRUE]
                                                         /\ IF self < t \/ Variant = "order"
                                                               THEN /\ lock' = lk
                                                                    /\ pc' = [pc EXCEPT ![self] = "imlock"]
                                                               ELSE /\ \/ /\ lk[Q(t)] = Free
                                                                          /\ lock' = [lk EXCEPT ![Q(t)] = self]
                                                                          /\ pc' = [pc EXCEPT ![self] = "immove"]
                                                                       \/ /\ lock' = [lk EXCEPT ![Q(self)] = Free]
                                                                          /\ pc' = [pc EXCEPT ![self] = "imtci"]
                                              /\ S' = S
                /\ UNCHANGED << cur, new, todo, st, pl, al, wl, wn >>

imlock(self) == /\ pc[self] = "imlock"
                /\ lock[(Q(tci[self]))] = Free
                /\ lock' = [lock EXCEPT ![(Q(tci[self]))] = self]
                /\ pc' = [pc EXCEPT ![self] = "immove"]
                /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, 
                                wl, wn >>

imtci(self) == /\ pc[self] = "imtci"
               /\ lock[(Q(tci[self]))] = Free
               /\ lock' = [lock EXCEPT ![(Q(tci[self]))] = self]
               /\ pc' = [pc EXCEPT ![self] = "imci"]
               /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, 
                               wl, wn >>

imci(self) == /\ pc[self] = "imci"
              /\ lock[(Q(self))] = Free
              /\ lock' = [lock EXCEPT ![(Q(self))] = self]
              /\ IF Variant = "norecheck"
                    THEN /\ pc' = [pc EXCEPT ![self] = "immove"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "imlook"]
              /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, 
                              wl, wn >>

immove(self) == /\ pc[self] = "immove"
                /\ S' = Move([S EXCEPT !.migr[self] = Idle, !.target[ml[self]] = NoCpu],
                             ml[self], tci[self], Variant # "setlock", Held(self))
                /\ lock' = [k \in Locks |-> IF lock[k] = self THEN Free ELSE lock[k]]
                /\ dlock' = [dlock EXCEPT ![self] = FALSE]
                /\ tci' = [tci EXCEPT ![self] = NoCpu]
                /\ ml' = [ml EXCEPT ![self] = Idle]
                /\ pc' = [pc EXCEPT ![self] = "toidle"]
                /\ UNCHANGED << cur, new, todo, st, pl, al, wl, wn >>

steal(self) == /\ pc[self] = "steal"
               /\ lock[(Q(IF self < tci[self] THEN self ELSE tci[self]))] = Free
               /\ lock' = [lock EXCEPT ![(Q(IF self < tci[self] THEN self ELSE tci[self]))] = self]
               /\ pc' = [pc EXCEPT ![self] = "catch"]
               /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, al, 
                               wl, wn >>

catch(self) == /\ pc[self] = "catch"
               /\ lock[Q(IF self < tci[self] THEN tci[self] ELSE self)] = Free
               /\ \/ /\ \E l \in Catchable(S, self, tci[self]):
                          S' = Caught(S, l, self, tci[self], {Q(self), Q(tci[self])})
                  \/ /\ TRUE
                     /\ S' = S
               /\ lock' = [lock EXCEPT ![Q(self)] = Free,
                                       ![Q(tci[self])] = Free]
               /\ tci' = [tci EXCEPT ![self] = NoCpu]
               /\ pc' = [pc EXCEPT ![self] = "toidle"]
               /\ UNCHANGED << cur, new, ml, dlock, todo, st, pl, al, wl, wn >>

off(self) == /\ pc[self] = "off"
             /\ lock[CpuLock] = Free /\ S.online = Cpus
             /\ lock' = [lock EXCEPT ![CpuLock] = self]
             /\ S' = [S EXCEPT !.online = S.online \ {self}]
             /\ todo' = [todo EXCEPT ![self] = Lwps]
             /\ pc' = [pc EXCEPT ![self] = "offl"]
             /\ UNCHANGED << cur, new, tci, ml, dlock, st, pl, al, wl, wn >>

offl(self) == /\ pc[self] = "offl"
              /\ IF todo[self] # {}
                    THEN /\ LET l == CHOOSE x \in todo[self] : \A y \in todo[self] : x <= y IN
                              /\ lock[S.mtx[l]] = Free
                              /\ IF ~GoesTo(S, l, self)
                                    THEN /\ S' = [S EXCEPT !.left[l] = S.left[l] /\ (S.cpu[l] # self \/ S.stat[l] # "run")]
                                         /\ todo' = [todo EXCEPT ![self] = todo[self] \ {l}]
                                    ELSE /\ IF Allowed(S, l) = {}
                                               THEN /\ S' = [S EXCEPT !.online = S.online \cup {self}]
                                                    /\ todo' = [todo EXCEPT ![self] = {}]
                                               ELSE /\ \E d \in Allowed(S, l):
                                                         S' = [Migrate(S, l, d) EXCEPT
                                                               !.left[l] = @ /\ S.stat[l] # "run",
                                                               !.bad = @ \cup If(NeedQ(S, l, d),
                                                                                 "offline: LSONPROC")]
                                                    /\ todo' = [todo EXCEPT ![self] = todo[self] \ {l}]
                         /\ pc' = [pc EXCEPT ![self] = "offl"]
                         /\ lock' = lock
                    ELSE /\ lock' = [lock EXCEPT ![CpuLock] = Free]
                         /\ pc' = [pc EXCEPT ![self] = "top"]
                         /\ UNCHANGED << S, todo >>
              /\ UNCHANGED << cur, new, tci, ml, dlock, st, pl, al, wl, wn >>

cpu(self) == top(self) \/ yield(self) \/ slpq(self) \/ slp(self)
                \/ halt(self) \/ sw(self) \/ swto(self) \/ idle(self)
                \/ toidle(self) \/ im(self) \/ imlook(self) \/ imlock(self)
                \/ imtci(self) \/ imci(self) \/ immove(self) \/ steal(self)
                \/ catch(self) \/ off(self) \/ offl(self)

pri == /\ pc[PriAgent] = "pri"
       /\ IF Ops \cap {"pri", "inh"} # {}
             THEN /\ \E l \in Lwps:
                       \E f \in Ops \cap {"pri", "inh"}:
                         \E p \in IF f = "pri" THEN Pris ELSE {0, MaxPri}:
                           /\ lock[S.mtx[l]] = Free
                           /\ (IF f = "pri" THEN S.pri[l] ELSE S.inh[l]) # p
                           /\ S' = ChangePri(S, l, f, p, {S.mtx[l]})
                           /\ IF S'.stat[l] = "onproc"
                                 THEN /\ lock' = [lock EXCEPT ![S'.mtx[l]] = PriAgent]
                                      /\ pl' = l
                                 ELSE /\ TRUE
                                      /\ UNCHANGED << lock, pl >>
                  /\ pc' = [pc EXCEPT ![PriAgent] = "priq"]
             ELSE /\ pc' = [pc EXCEPT ![PriAgent] = "Done"]
                  /\ UNCHANGED << S, lock, pl >>
       /\ UNCHANGED << cur, new, tci, ml, dlock, todo, st, al, wl, wn >>

priq == /\ pc[PriAgent] = "priq"
        /\ IF pl # Idle
              THEN /\ lock[Q(S.cpu[pl])] = Free
                   /\ lock' = [lock EXCEPT ![S.mtx[pl]] = Free]
                   /\ pl' = Idle
              ELSE /\ TRUE
                   /\ UNCHANGED << lock, pl >>
        /\ pc' = [pc EXCEPT ![PriAgent] = "pri"]
        /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, al, wl, wn >>

lender == pri \/ priq

aff == /\ pc[AffAgent] = "aff"
       /\ IF "aff" \in Ops
             THEN /\ \E l \in Lwps:
                       \E A \in SUBSET Cpus \ {{}}:
                         /\ lock[CpuLock] = Free
                         /\ lock[S.mtx[l]] = Free
                         /\ S.stat[l] # "zomb" /\ ~S.bound[l] /\ A # S.aff[l]
                         /\ IF A = Cpus
                               THEN /\ S' = [S EXCEPT !.aff[l] = A]
                                    /\ UNCHANGED << lock, al >>
                               ELSE /\ \E d \in A \cap S.online:
                                         LET need == NeedQ(S, l, d) IN
                                           /\ S' = [Migrate([S EXCEPT !.aff[l] = A], l, d) EXCEPT
                                                    !.left[l] = ~(S.stat[l] = "run" \/ S.running[l])]
                                           /\ IF need
                                                 THEN /\ lock' = [lock EXCEPT ![S'.mtx[l]] = AffAgent]
                                                      /\ al' = l
                                                 ELSE /\ TRUE
                                                      /\ UNCHANGED << lock, al >>
                  /\ pc' = [pc EXCEPT ![AffAgent] = "affq"]
             ELSE /\ pc' = [pc EXCEPT ![AffAgent] = "Done"]
                  /\ UNCHANGED << S, lock, al >>
       /\ UNCHANGED << cur, new, tci, ml, dlock, todo, st, pl, wl, wn >>

affq == /\ pc[AffAgent] = "affq"
        /\ IF al # Idle
              THEN /\ lock[Q(S.cpu[al])] = Free
                   /\ lock' = [lock EXCEPT ![S.mtx[al]] = Free]
                   /\ al' = Idle
              ELSE /\ TRUE
                   /\ UNCHANGED << lock, al >>
        /\ pc' = [pc EXCEPT ![AffAgent] = "aff"]
        /\ UNCHANGED << S, cur, new, tci, ml, dlock, todo, st, pl, wl, wn >>

affinity == aff \/ affq

wake == /\ pc[WakeAgent] = "wake"
        /\ IF Ops \cap {"sleep", "stop"} # {}
              THEN /\ \E l \in Lwps:
                        /\ lock[S.mtx[l]] = Free
                        /\ \/ /\ S.wchan[l]
                              /\ IF S.stat[l] = "stop"
                                    THEN /\ S' = [S EXCEPT !.wchan[l] = FALSE,
                                                           !.mtx[l] = Lw(S.cpu[l])]
                                         /\ UNCHANGED << lock, wl, wn >>
                                    ELSE /\ lock' = [lock EXCEPT ![S.mtx[l]] = WakeAgent]
                                         /\ wl' = l
                                         /\ \E c \in TakeCpu(S, l):
                                              wn' = c
                                         /\ S' = S
                           \/ /\ "stop" \in Ops /\ S.stat[l] = "sleep"
                              /\ S' = [S EXCEPT !.stat[l] = "stop"]
                              /\ UNCHANGED <<lock, wl, wn>>
                           \/ /\ S.stat[l] = "stop"
                              /\ IF S.wchan[l]
                                    THEN /\ S' = [S EXCEPT !.stat[l] = "sleep"]
                                         /\ UNCHANGED << lock, wl, wn >>
                                    ELSE /\ IF S.running[l]
                                               THEN /\ S' = [S EXCEPT !.stat[l] = "onproc"]
                                                    /\ UNCHANGED << lock, wl, 
                                                                    wn >>
                                               ELSE /\ lock' = [lock EXCEPT ![S.mtx[l]] = WakeAgent]
                                                    /\ wl' = l
                                                    /\ \E c \in TakeCpu(S, l):
                                                         wn' = c
                                                    /\ S' = S
                   /\ pc' = [pc EXCEPT ![WakeAgent] = "setrun"]
              ELSE /\ pc' = [pc EXCEPT ![WakeAgent] = "Done"]
                   /\ UNCHANGED << S, lock, wl, wn >>
        /\ UNCHANGED << cur, new, tci, ml, dlock, todo, st, pl, al >>

setrun == /\ pc[WakeAgent] = "setrun"
          /\ IF wl # Idle
                THEN /\ lock[Q(wn)] = Free
                     /\ lock' = [lock EXCEPT ![S.mtx[wl]] = Free]
                     /\ S' = Enqueue([S EXCEPT !.cpu[wl] = wn, !.mtx[wl] = Q(wn),
                                               !.stat[wl] = "run", !.wchan[wl] = FALSE],
                                     wl, {Q(wn)})
                     /\ wl' = Idle
                     /\ wn' = NoCpu
                ELSE /\ TRUE
                     /\ UNCHANGED << S, lock, wl, wn >>
          /\ pc' = [pc EXCEPT ![WakeAgent] = "wake"]
          /\ UNCHANGED << cur, new, tci, ml, dlock, todo, st, pl, al >>

waker == wake \/ setrun

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == lender \/ affinity \/ waker
           \/ (\E self \in Cpus: cpu(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Cpus : SF_vars(cpu(self))
        /\ SF_vars(lender)
        /\ SF_vars(affinity)
        /\ SF_vars(waker)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

Asserts == S.bad = {}

OneQueue ==
    \A l \in Lwps :
        {x \in Cpus \X (0..MaxPri) : <<l, x[2]>> \in S.rq[x[1]]} =
            IF S.stat[l] = "run" THEN {<<S.cpu[l], EPri(S, l)>>} ELSE {}

Counts ==
    \A c \in Cpus :
        /\ S.count[c] = Cardinality(S.rq[c])
        /\ S.mcount[c] = Cardinality({e \in S.rq[c] : ~S.bound[e[1]]})
        /\ S.maxpri[c] = MaxOf({e[2] : e \in S.rq[c]})

LockRule ==
    \A l \in Lwps :
        S.mtx[l] = CASE S.stat[l] = "run" -> Q(S.cpu[l])
                     [] S.wchan[l] -> Slq
                     [] OTHER -> Lw(S.cpu[l])

OneCpu ==
    /\ \A l \in Lwps : S.running[l] =>
           {c \in Cpus : cur[c] = l \/ new[c] = l} = {S.cpu[l]}
    /\ \A l \in Lwps : S.stat[l] = "onproc" => S.running[l]

Migrating ==
    \A c \in Cpus : S.migr[c] # Idle =>
        LET l == S.migr[c]
        IN S.stat[l] = "run" /\ S.cpu[l] = c /\ ~S.bound[l] /\
           S.target[l] # NoCpu

NotUndone ==
    \A l \in Lwps : S.moving[l] # NoCpu =>
        S.stat[l] = "run" /\ S.migr[S.moving[l]] = l

Affine ==
    \A l \in Lwps : (S.stat[l] = "onproc" /\ S.left[l] /\ ~S.bound[l]) =>
        S.cpu[l] \in S.aff[l]

Kept ==
    \A l \in Lwps : (S.stat[l] \in {"run", "onproc"} /\ ~S.bound[l] /\
                     S.cpu[l] \notin S.aff[l]) =>
        S.target[l] \in S.aff[l]

TargetAllowed ==
    \A l \in Lwps : S.target[l] # NoCpu => S.target[l] \in S.aff[l]

Settled == \A l \in Lwps : S.target[l] # NoCpu => S.asked[l]

BoundStays == \A l \in Lwps : S.bound[l] => S.cpu[l] = S.bcpu[l]

\* Not on a CPU that is offline, but for a first run there of an LWP
\* that was on its queue.
Online ==
    \A l \in Lwps : (S.stat[l] = "onproc" /\ S.left[l] /\ ~S.bound[l]) =>
        S.cpu[l] \in S.online

Ends ==
    /\ \A l \in Lwps : (S.moving[l] # NoCpu) ~> (S.moving[l] = NoCpu)
    /\ \A k \in Locks : (lock[k] # Free) ~> (lock[k] = Free)
=============================================================================
