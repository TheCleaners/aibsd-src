----------------------------- MODULE MemType ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * One memory type for every mapping of a page, while the type is
 * changed and the page is mapped (cacheattr_set_locked in
 * sys/arch/x86/x86/pmap_cacheattr.c; pmap_enter in
 * sys/arch/x86/x86/pmap.c).
 *
 * A page's cache mode is recorded with the page (pp_attrs) and
 * carried by each of its mappings.  x86 leaves the result undefined
 * when two mappings of a page have different types.
 * pmap_page_set_cacheattr() refuses a page that has managed mappings
 * in a user pmap, changes the managed mappings its owner has in the
 * kernel's pmap and the page's alias in the direct map, and records
 * the new mode; pmap_enter() gives a new mapping the mode it finds
 * recorded.
 * The test for mappings is made under the page's lock (pp_lock), the
 * rest is not, and pmap_enter() reads the mode without a lock: a
 * mapping entered between the test and the record has the old type
 * beside a direct-map alias of the new.
 *
 * So the function's contract -- the pages "must not be mapped" -- has
 * to be read as: and no pmap_enter() of them overlaps the call, from
 * the mode it reads to the mapping it enters.  Keeping mappers out
 * only while the type is being changed is not enough: one that read
 * the mode before the change and enters its mapping after it has the
 * old type.  The callers own the pages they change (buffers not yet
 * given to anyone, or changed under the lock their fault handler
 * takes).
 *
 * Checked: a managed mapping of the page that someone else enters
 * has the type of its direct-map alias at every moment (OneType), and
 * the owner's kernel mapping has it whenever no change is in progress
 * (KOwn).
 *
 * The labels follow the code.  cacheattr_set_locked: C1
 * page_mappings, with pp_lock, C2k cacheattr_set_pte on the owner's
 * kernel mappings, C2 the same on the direct-map alias, C3 page_set_code, C4 pmap_update and the cache
 * flush, the return.  pmap_enter: E1 the recorded mode is read
 * (pmap_page_cacheattr), E2 the mapping and its pv entry go in, with
 * pp_lock.  pmap_remove: X1.
 *
 * MemType.cfg is the code with its contract kept (Excl = "caller":
 * a change and a pmap_enter() of the page exclude each other as
 * wholes, C0c and E0c).
 * MemType_guard.cfg is a way to make the code keep it by itself
 * (Excl = "guard"): the test at C1 also marks the page as changing,
 * under pp_lock, the mark is taken off at C4, and pmap_enter(), which
 * takes pp_lock for the pv entry anyway, reads the mode there and
 * fails with the mark set, for its caller to try again.  Kept outside
 * the tree, to fail: the code with a mapper that does not keep the
 * contract (Excl = "none"), and an owner's kernel mapping left as it
 * was (OwnK = FALSE).
 *
 * Not modelled: the split of the direct map's large page, the TLB
 * shootdown of the alias and the cache flush (their order is argued
 * in the code), further kernel mappings changed with the page, more
 * than two types, more than one page.
 *)
EXTENDS Naturals, TLC

CONSTANTS Mappers,      \* threads that map and unmap the page
          Rounds,       \* how often each tries
          Excl,         \* "caller", "guard" or "none"
          OwnK          \* the owner's kernel mapping is changed too

(* --algorithm MemType
variables
    code = "wb",        \* the mode recorded with the page
    dmap = "wb",        \* the type of the direct-map alias
    maps = {},          \* managed mappings: <<thread, type>>
    kmap = "wb",        \* the owner's managed kernel mapping
    changing = FALSE,   \* the guard's mark
    own = "free",       \* the caller's own exclusion (Excl = "caller")
    refused = FALSE;    \* the change was refused: the page is mapped

process setter = "setter"
variables want = "wc";
begin
C0: while TRUE do
C0c:    await Excl # "caller" \/ own = "free";
        if Excl = "caller" then
            own := "setter";
        end if;
C1:     if maps # {} then               \* page_mappings: EBUSY
            refused := TRUE;
            own := "free";
        else
            refused := FALSE;
            changing := TRUE;
C2k:        if OwnK then                \* cacheattr_set_pte, own[]
                kmap := want;
            end if;
C2:         dmap := want;               \* cacheattr_set_pte
C3:         code := want;               \* page_set_code
C4:         changing := FALSE;
            own := "free";
            want := IF want = "wc" THEN "wb" ELSE "wc";
        end if;
    end while;
end process;

process mapper \in Mappers
variables n = 0, mode = "wb", in = FALSE;
begin
E0: while n < Rounds do
        n := n + 1;
E0c:    await Excl # "caller" \/ own = "free";
        if Excl = "caller" then
            own := self;
        end if;
E1:     mode := code;                   \* pmap_page_cacheattr
E2:     if Excl = "guard" then
            if ~changing then           \* read again, with pp_lock
                maps := maps \cup {<<self, code>>};
                in := TRUE;
            end if;
        else
            maps := maps \cup {<<self, mode>>};
            in := TRUE;
        end if;
        if Excl = "caller" then
            own := "free";
        end if;
X1:     if in then                      \* pmap_remove
            maps := {m \in maps : m[1] # self};
            in := FALSE;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES code, dmap, maps, kmap, changing, own, refused, pc, want, n, mode, 
          in

vars == << code, dmap, maps, kmap, changing, own, refused, pc, want, n, mode, 
           in >>

ProcSet == {"setter"} \cup (Mappers)

Init == (* Global variables *)
        /\ code = "wb"
        /\ dmap = "wb"
        /\ maps = {}
        /\ kmap = "wb"
        /\ changing = FALSE
        /\ own = "free"
        /\ refused = FALSE
        (* Process setter *)
        /\ want = "wc"
        (* Process mapper *)
        /\ n = [self \in Mappers |-> 0]
        /\ mode = [self \in Mappers |-> "wb"]
        /\ in = [self \in Mappers |-> FALSE]
        /\ pc = [self \in ProcSet |-> CASE self = "setter" -> "C0"
                                        [] self \in Mappers -> "E0"]

C0 == /\ pc["setter"] = "C0"
      /\ pc' = [pc EXCEPT !["setter"] = "C0c"]
      /\ UNCHANGED << code, dmap, maps, kmap, changing, own, refused, want, n, 
                      mode, in >>

C0c == /\ pc["setter"] = "C0c"
       /\ Excl # "caller" \/ own = "free"
       /\ IF Excl = "caller"
             THEN /\ own' = "setter"
             ELSE /\ TRUE
                  /\ own' = own
       /\ pc' = [pc EXCEPT !["setter"] = "C1"]
       /\ UNCHANGED << code, dmap, maps, kmap, changing, refused, want, n, 
                       mode, in >>

C1 == /\ pc["setter"] = "C1"
      /\ IF maps # {}
            THEN /\ refused' = TRUE
                 /\ own' = "free"
                 /\ pc' = [pc EXCEPT !["setter"] = "C0"]
                 /\ UNCHANGED changing
            ELSE /\ refused' = FALSE
                 /\ changing' = TRUE
                 /\ pc' = [pc EXCEPT !["setter"] = "C2k"]
                 /\ own' = own
      /\ UNCHANGED << code, dmap, maps, kmap, want, n, mode, in >>

C2k == /\ pc["setter"] = "C2k"
       /\ IF OwnK
             THEN /\ kmap' = want
             ELSE /\ TRUE
                  /\ kmap' = kmap
       /\ pc' = [pc EXCEPT !["setter"] = "C2"]
       /\ UNCHANGED << code, dmap, maps, changing, own, refused, want, n, mode, 
                       in >>

C2 == /\ pc["setter"] = "C2"
      /\ dmap' = want
      /\ pc' = [pc EXCEPT !["setter"] = "C3"]
      /\ UNCHANGED << code, maps, kmap, changing, own, refused, want, n, mode, 
                      in >>

C3 == /\ pc["setter"] = "C3"
      /\ code' = want
      /\ pc' = [pc EXCEPT !["setter"] = "C4"]
      /\ UNCHANGED << dmap, maps, kmap, changing, own, refused, want, n, mode, 
                      in >>

C4 == /\ pc["setter"] = "C4"
      /\ changing' = FALSE
      /\ own' = "free"
      /\ want' = (IF want = "wc" THEN "wb" ELSE "wc")
      /\ pc' = [pc EXCEPT !["setter"] = "C0"]
      /\ UNCHANGED << code, dmap, maps, kmap, refused, n, mode, in >>

setter == C0 \/ C0c \/ C1 \/ C2k \/ C2 \/ C3 \/ C4

E0(self) == /\ pc[self] = "E0"
            /\ IF n[self] < Rounds
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "E0c"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ n' = n
            /\ UNCHANGED << code, dmap, maps, kmap, changing, own, refused, 
                            want, mode, in >>

E0c(self) == /\ pc[self] = "E0c"
             /\ Excl # "caller" \/ own = "free"
             /\ IF Excl = "caller"
                   THEN /\ own' = self
                   ELSE /\ TRUE
                        /\ own' = own
             /\ pc' = [pc EXCEPT ![self] = "E1"]
             /\ UNCHANGED << code, dmap, maps, kmap, changing, refused, want, 
                             n, mode, in >>

E1(self) == /\ pc[self] = "E1"
            /\ mode' = [mode EXCEPT ![self] = code]
            /\ pc' = [pc EXCEPT ![self] = "E2"]
            /\ UNCHANGED << code, dmap, maps, kmap, changing, own, refused, 
                            want, n, in >>

E2(self) == /\ pc[self] = "E2"
            /\ IF Excl = "guard"
                  THEN /\ IF ~changing
                             THEN /\ maps' = (maps \cup {<<self, code>>})
                                  /\ in' = [in EXCEPT ![self] = TRUE]
                             ELSE /\ TRUE
                                  /\ UNCHANGED << maps, in >>
                  ELSE /\ maps' = (maps \cup {<<self, mode[self]>>})
                       /\ in' = [in EXCEPT ![self] = TRUE]
            /\ IF Excl = "caller"
                  THEN /\ own' = "free"
                  ELSE /\ TRUE
                       /\ own' = own
            /\ pc' = [pc EXCEPT ![self] = "X1"]
            /\ UNCHANGED << code, dmap, kmap, changing, refused, want, n, mode >>

X1(self) == /\ pc[self] = "X1"
            /\ IF in[self]
                  THEN /\ maps' = {m \in maps : m[1] # self}
                       /\ in' = [in EXCEPT ![self] = FALSE]
                  ELSE /\ TRUE
                       /\ UNCHANGED << maps, in >>
            /\ pc' = [pc EXCEPT ![self] = "E0"]
            /\ UNCHANGED << code, dmap, kmap, changing, own, refused, want, n, 
                            mode >>

mapper(self) == E0(self) \/ E0c(self) \/ E1(self) \/ E2(self) \/ X1(self)

Next == setter
           \/ (\E self \in Mappers: mapper(self))

Spec == Init /\ [][Next]_vars

\* END TRANSLATION

OneType == \A m \in maps : m[2] = dmap

KOwn == pc["setter"] \in {"C0", "C0c", "C1"} => kmap = dmap

=============================================================================
