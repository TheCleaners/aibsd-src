------------------------------ MODULE UnixName ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Names of local sockets that are not files (sys/kern/uipc_usrreq.c):
 * sockets bind the same name, listen and are closed while others connect
 * to it.
 *
 * unp_name_lock (table) protects the names.  A socket that binds has a
 * lock of its own; listen exchanges it for uipc_lock, before it sets
 * SO_ACCEPTCONN (solisten, unp_listen, unp_resetlock).  A connect finds the
 * socket under the table's lock, takes uipc_lock before it lets go of
 * that, and queues a new socket if the one found listens.  Close empties
 * the queue, then drops the socket's lock to take the name out of the
 * table (unp_detach), then frees the socket.  Lock order: table, socket.
 *
 * Alive: a connect looks at no freed socket.  Locked: it queues only with
 * the lock that the socket has.  NoOrphan: no freed socket has something
 * in its queue.  Unique: a name belongs to one socket.  No deadlock.
 *
 * Kept outside the tree, to fail (Variant):
 *   "optionfirst" listen sets SO_ACCEPTCONN before it exchanges the lock,
 *                 and connect looks at the option only, not at the lock
 *   "stillopen"   close leaves SO_ACCEPTCONN set
 *   "letgo"       connect lets go of the table before it has uipc_lock
 *   "closeorder"  close takes the table's lock with the socket's held
 *   "checkfirst"  bind looks for the name, and enters it under the lock
 *                 taken a second time
 *)
EXTENDS Naturals

CONSTANTS Servers, Clients, Variant

None == "none"
V(x) == Variant = x

(* --algorithm UnixName {
variables
  table = {},                           \* sockets that have the name
  tlock = None,                         \* unp_name_lock
  uipc = None,                          \* uipc_lock
  own = [s \in Servers |-> None],       \* the sockets' first locks
  changed = [s \in Servers |-> FALSE],  \* so_lock is uipc_lock
  listens = [s \in Servers |-> FALSE],  \* SO_ACCEPTCONN
  queue = [s \in Servers |-> 0],
  freed = [s \in Servers |-> FALSE],
  dead = FALSE, unlocked = FALSE;

define {
  Alive == ~dead
  Locked == ~unlocked
  NoOrphan == \A s \in Servers : freed[s] => queue[s] = 0
  Unique == \A s, t \in table : s = t
}

process (server \in Servers)
  variable mine = FALSE;
{
bfind:
  await tlock = None;
  if (V("checkfirst")) {
    if (table # {}) goto done;
  } else {
    if (table # {}) goto done; else tlock := self;
  };
block:
  if (V("checkfirst")) { await tlock = None; tlock := self };
bsolock:
  await own[self] = None;
  table := table \cup {self};
  tlock := None;
listen:
  either { await own[self] = None; own[self] := self }
  or goto close;                        \* closed without listen
option:
  if (V("optionfirst")) listens[self] := TRUE;
reset:
  await uipc = None;
  uipc := self;
  changed[self] := TRUE;
  own[self] := None;
unlisten:
  listens[self] := TRUE;
  uipc := None;
close:
  if (changed[self]) { await uipc = None; uipc := self }
  else { await own[self] = None; own[self] := self };
flush:
  queue[self] := 0;
  if (~V("stillopen")) listens[self] := FALSE;
detach:
  if (~V("closeorder")) {
    if (changed[self]) uipc := None; else own[self] := None;
  };
remove:
  await tlock = None;
  tlock := self;
removed:
  table := table \ {self};
  tlock := None;
relock:
  if (~V("closeorder")) {
    if (changed[self]) { await uipc = None; uipc := self }
    else { await own[self] = None; own[self] := self };
  };
free:
  freed[self] := TRUE;
  if (changed[self]) uipc := None; else own[self] := None;
done:
  skip;
}

process (client \in Clients)
  variables so2 = None, ok = FALSE;
{
find:
  await tlock = None;
  if (table = {}) goto cdone;
  else {
    with (s \in table) so2 := s;
    tlock := self;
  };
letgo:
  if (V("letgo")) tlock := None;
take:
  await uipc = None;
  uipc := self;
look:
  if (freed[so2]) dead := TRUE;
  ok := listens[so2] /\ (changed[so2] \/ V("optionfirst"));
  if (~V("letgo")) tlock := None;
queueit:
  if (ok) {
    if (freed[so2]) dead := TRUE;
    if (~changed[so2]) unlocked := TRUE;
    queue[so2] := queue[so2] + 1;
  };
cunlock:
  uipc := None;
cdone:
  skip;
}
} *)
\* BEGIN TRANSLATION (chksum(pcal) = "ab8a5f5e" /\ chksum(tla) = "d7b23323")
VARIABLES table, tlock, uipc, own, changed, listens, queue, freed, dead, 
          unlocked, pc

(* define statement *)
Alive == ~dead
Locked == ~unlocked
NoOrphan == \A s \in Servers : freed[s] => queue[s] = 0
Unique == \A s, t \in table : s = t

VARIABLES mine, so2, ok

vars == << table, tlock, uipc, own, changed, listens, queue, freed, dead, 
           unlocked, pc, mine, so2, ok >>

ProcSet == (Servers) \cup (Clients)

Init == (* Global variables *)
        /\ table = {}
        /\ tlock = None
        /\ uipc = None
        /\ own = [s \in Servers |-> None]
        /\ changed = [s \in Servers |-> FALSE]
        /\ listens = [s \in Servers |-> FALSE]
        /\ queue = [s \in Servers |-> 0]
        /\ freed = [s \in Servers |-> FALSE]
        /\ dead = FALSE
        /\ unlocked = FALSE
        (* Process server *)
        /\ mine = [self \in Servers |-> FALSE]
        (* Process client *)
        /\ so2 = [self \in Clients |-> None]
        /\ ok = [self \in Clients |-> FALSE]
        /\ pc = [self \in ProcSet |-> CASE self \in Servers -> "bfind"
                                        [] self \in Clients -> "find"]

bfind(self) == /\ pc[self] = "bfind"
               /\ tlock = None
               /\ IF V("checkfirst")
                     THEN /\ IF table # {}
                                THEN /\ pc' = [pc EXCEPT ![self] = "done"]
                                ELSE /\ pc' = [pc EXCEPT ![self] = "block"]
                          /\ tlock' = tlock
                     ELSE /\ IF table # {}
                                THEN /\ pc' = [pc EXCEPT ![self] = "done"]
                                     /\ tlock' = tlock
                                ELSE /\ tlock' = self
                                     /\ pc' = [pc EXCEPT ![self] = "block"]
               /\ UNCHANGED << table, uipc, own, changed, listens, queue, 
                               freed, dead, unlocked, mine, so2, ok >>

block(self) == /\ pc[self] = "block"
               /\ IF V("checkfirst")
                     THEN /\ tlock = None
                          /\ tlock' = self
                     ELSE /\ TRUE
                          /\ tlock' = tlock
               /\ pc' = [pc EXCEPT ![self] = "bsolock"]
               /\ UNCHANGED << table, uipc, own, changed, listens, queue, 
                               freed, dead, unlocked, mine, so2, ok >>

bsolock(self) == /\ pc[self] = "bsolock"
                 /\ own[self] = None
                 /\ table' = (table \cup {self})
                 /\ tlock' = None
                 /\ pc' = [pc EXCEPT ![self] = "listen"]
                 /\ UNCHANGED << uipc, own, changed, listens, queue, freed, 
                                 dead, unlocked, mine, so2, ok >>

listen(self) == /\ pc[self] = "listen"
                /\ \/ /\ own[self] = None
                      /\ own' = [own EXCEPT ![self] = self]
                      /\ pc' = [pc EXCEPT ![self] = "option"]
                   \/ /\ pc' = [pc EXCEPT ![self] = "close"]
                      /\ own' = own
                /\ UNCHANGED << table, tlock, uipc, changed, listens, queue, 
                                freed, dead, unlocked, mine, so2, ok >>

option(self) == /\ pc[self] = "option"
                /\ IF V("optionfirst")
                      THEN /\ listens' = [listens EXCEPT ![self] = TRUE]
                      ELSE /\ TRUE
                           /\ UNCHANGED listens
                /\ pc' = [pc EXCEPT ![self] = "reset"]
                /\ UNCHANGED << table, tlock, uipc, own, changed, queue, freed, 
                                dead, unlocked, mine, so2, ok >>

reset(self) == /\ pc[self] = "reset"
               /\ uipc = None
               /\ uipc' = self
               /\ changed' = [changed EXCEPT ![self] = TRUE]
               /\ own' = [own EXCEPT ![self] = None]
               /\ pc' = [pc EXCEPT ![self] = "unlisten"]
               /\ UNCHANGED << table, tlock, listens, queue, freed, dead, 
                               unlocked, mine, so2, ok >>

unlisten(self) == /\ pc[self] = "unlisten"
                  /\ listens' = [listens EXCEPT ![self] = TRUE]
                  /\ uipc' = None
                  /\ pc' = [pc EXCEPT ![self] = "close"]
                  /\ UNCHANGED << table, tlock, own, changed, queue, freed, 
                                  dead, unlocked, mine, so2, ok >>

close(self) == /\ pc[self] = "close"
               /\ IF changed[self]
                     THEN /\ uipc = None
                          /\ uipc' = self
                          /\ own' = own
                     ELSE /\ own[self] = None
                          /\ own' = [own EXCEPT ![self] = self]
                          /\ uipc' = uipc
               /\ pc' = [pc EXCEPT ![self] = "flush"]
               /\ UNCHANGED << table, tlock, changed, listens, queue, freed, 
                               dead, unlocked, mine, so2, ok >>

flush(self) == /\ pc[self] = "flush"
               /\ queue' = [queue EXCEPT ![self] = 0]
               /\ IF ~V("stillopen")
                     THEN /\ listens' = [listens EXCEPT ![self] = FALSE]
                     ELSE /\ TRUE
                          /\ UNCHANGED listens
               /\ pc' = [pc EXCEPT ![self] = "detach"]
               /\ UNCHANGED << table, tlock, uipc, own, changed, freed, dead, 
                               unlocked, mine, so2, ok >>

detach(self) == /\ pc[self] = "detach"
                /\ IF ~V("closeorder")
                      THEN /\ IF changed[self]
                                 THEN /\ uipc' = None
                                      /\ own' = own
                                 ELSE /\ own' = [own EXCEPT ![self] = None]
                                      /\ uipc' = uipc
                      ELSE /\ TRUE
                           /\ UNCHANGED << uipc, own >>
                /\ pc' = [pc EXCEPT ![self] = "remove"]
                /\ UNCHANGED << table, tlock, changed, listens, queue, freed, 
                                dead, unlocked, mine, so2, ok >>

remove(self) == /\ pc[self] = "remove"
                /\ tlock = None
                /\ tlock' = self
                /\ pc' = [pc EXCEPT ![self] = "removed"]
                /\ UNCHANGED << table, uipc, own, changed, listens, queue, 
                                freed, dead, unlocked, mine, so2, ok >>

removed(self) == /\ pc[self] = "removed"
                 /\ table' = table \ {self}
                 /\ tlock' = None
                 /\ pc' = [pc EXCEPT ![self] = "relock"]
                 /\ UNCHANGED << uipc, own, changed, listens, queue, freed, 
                                 dead, unlocked, mine, so2, ok >>

relock(self) == /\ pc[self] = "relock"
                /\ IF ~V("closeorder")
                      THEN /\ IF changed[self]
                                 THEN /\ uipc = None
                                      /\ uipc' = self
                                      /\ own' = own
                                 ELSE /\ own[self] = None
                                      /\ own' = [own EXCEPT ![self] = self]
                                      /\ uipc' = uipc
                      ELSE /\ TRUE
                           /\ UNCHANGED << uipc, own >>
                /\ pc' = [pc EXCEPT ![self] = "free"]
                /\ UNCHANGED << table, tlock, changed, listens, queue, freed, 
                                dead, unlocked, mine, so2, ok >>

free(self) == /\ pc[self] = "free"
              /\ freed' = [freed EXCEPT ![self] = TRUE]
              /\ IF changed[self]
                    THEN /\ uipc' = None
                         /\ own' = own
                    ELSE /\ own' = [own EXCEPT ![self] = None]
                         /\ uipc' = uipc
              /\ pc' = [pc EXCEPT ![self] = "done"]
              /\ UNCHANGED << table, tlock, changed, listens, queue, dead, 
                              unlocked, mine, so2, ok >>

done(self) == /\ pc[self] = "done"
              /\ TRUE
              /\ pc' = [pc EXCEPT ![self] = "Done"]
              /\ UNCHANGED << table, tlock, uipc, own, changed, listens, queue, 
                              freed, dead, unlocked, mine, so2, ok >>

server(self) == bfind(self) \/ block(self) \/ bsolock(self) \/ listen(self)
                   \/ option(self) \/ reset(self) \/ unlisten(self)
                   \/ close(self) \/ flush(self) \/ detach(self)
                   \/ remove(self) \/ removed(self) \/ relock(self)
                   \/ free(self) \/ done(self)

find(self) == /\ pc[self] = "find"
              /\ tlock = None
              /\ IF table = {}
                    THEN /\ pc' = [pc EXCEPT ![self] = "cdone"]
                         /\ UNCHANGED << tlock, so2 >>
                    ELSE /\ \E s \in table:
                              so2' = [so2 EXCEPT ![self] = s]
                         /\ tlock' = self
                         /\ pc' = [pc EXCEPT ![self] = "letgo"]
              /\ UNCHANGED << table, uipc, own, changed, listens, queue, freed, 
                              dead, unlocked, mine, ok >>

letgo(self) == /\ pc[self] = "letgo"
               /\ IF V("letgo")
                     THEN /\ tlock' = None
                     ELSE /\ TRUE
                          /\ tlock' = tlock
               /\ pc' = [pc EXCEPT ![self] = "take"]
               /\ UNCHANGED << table, uipc, own, changed, listens, queue, 
                               freed, dead, unlocked, mine, so2, ok >>

take(self) == /\ pc[self] = "take"
              /\ uipc = None
              /\ uipc' = self
              /\ pc' = [pc EXCEPT ![self] = "look"]
              /\ UNCHANGED << table, tlock, own, changed, listens, queue, 
                              freed, dead, unlocked, mine, so2, ok >>

look(self) == /\ pc[self] = "look"
              /\ IF freed[so2[self]]
                    THEN /\ dead' = TRUE
                    ELSE /\ TRUE
                         /\ dead' = dead
              /\ ok' = [ok EXCEPT ![self] = listens[so2[self]] /\ (changed[so2[self]] \/ V("optionfirst"))]
              /\ IF ~V("letgo")
                    THEN /\ tlock' = None
                    ELSE /\ TRUE
                         /\ tlock' = tlock
              /\ pc' = [pc EXCEPT ![self] = "queueit"]
              /\ UNCHANGED << table, uipc, own, changed, listens, queue, freed, 
                              unlocked, mine, so2 >>

queueit(self) == /\ pc[self] = "queueit"
                 /\ IF ok[self]
                       THEN /\ IF freed[so2[self]]
                                  THEN /\ dead' = TRUE
                                  ELSE /\ TRUE
                                       /\ dead' = dead
                            /\ IF ~changed[so2[self]]
                                  THEN /\ unlocked' = TRUE
                                  ELSE /\ TRUE
                                       /\ UNCHANGED unlocked
                            /\ queue' = [queue EXCEPT ![so2[self]] = queue[so2[self]] + 1]
                       ELSE /\ TRUE
                            /\ UNCHANGED << queue, dead, unlocked >>
                 /\ pc' = [pc EXCEPT ![self] = "cunlock"]
                 /\ UNCHANGED << table, tlock, uipc, own, changed, listens, 
                                 freed, mine, so2, ok >>

cunlock(self) == /\ pc[self] = "cunlock"
                 /\ uipc' = None
                 /\ pc' = [pc EXCEPT ![self] = "cdone"]
                 /\ UNCHANGED << table, tlock, own, changed, listens, queue, 
                                 freed, dead, unlocked, mine, so2, ok >>

cdone(self) == /\ pc[self] = "cdone"
               /\ TRUE
               /\ pc' = [pc EXCEPT ![self] = "Done"]
               /\ UNCHANGED << table, tlock, uipc, own, changed, listens, 
                               queue, freed, dead, unlocked, mine, so2, ok >>

client(self) == find(self) \/ letgo(self) \/ take(self) \/ look(self)
                   \/ queueit(self) \/ cunlock(self) \/ cdone(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Servers: server(self))
           \/ (\E self \in Clients: client(self))
           \/ Terminating

Spec == Init /\ [][Next]_vars

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
