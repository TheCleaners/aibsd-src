---------------------------- MODULE FreshPage ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The pages of a new buffer that a program fills through an uncached
 * (write-combining) mapping and that a device without cache-coherent
 * DMA then reads: a GPU's command lists, shaders and textures.
 *
 * Three views of a page are in play.  The kernel zero-fills it through
 * the cached direct map, so the zeros sit in the CPU's data cache and
 * reach RAM whenever the CPU writes the lines back.  The program's
 * mapping goes past the cache, straight to RAM (linux_vma_enter with
 * pgprot_writecombine; the pmap does not clean the cache when it
 * enters an uncached mapping of a page).  The device reads RAM.  The
 * one step that empties the cache of the page is the sync when the
 * buffer is mapped for the device (dma_map_sg_attrs: bus_dmamap_sync,
 * PREREAD | PREWRITE), and it leaves out every segment that the map
 * holds as coherent (_bus_dmamap_sync_linear).
 *
 * Checked:
 * - what the program has written to a page stays in RAM (Kept);
 * - once the buffer is mapped for the device, the cache holds nothing
 *   of it that is still to be written back (Flushed).
 *
 * Assumed, not checked: the program writes only after the buffer is
 * mapped for the device (Write waits for Map).  That is the order of a
 * driver that takes a buffer's table once, when it creates the buffer,
 * and keeps it for the buffer's lifetime.  A driver that maps for the
 * device only after the program has written is outside the model: the
 * sync would then write the zeros over the program's data, and the
 * cache has to be cleaned before the program's mapping is entered.
 *
 * Steps: Zero the page allocation's zero-fill; Map bus_dmamap_load_raw
 * and the sync that follows it; Write a store through the program's
 * mapping; Evict the CPU writing a dirty line back, at any time.
 *
 * Written in TLA+ itself: there is one thread, and the cache.
 *
 * FreshPage.cfg is the code as it is; FreshPage_zeroed.cfg a loader
 * that takes the flag from the caller, with a caller that zeroes its
 * segments (the DRM layer's own guard, kept).
 *)
EXTENDS Naturals

CONSTANTS
    Pages,              \* the pages of one buffer
    TrustCallerFlag,    \* _bus_dmamap_load_raw: coherent is read from
                        \* ds->_ds_flags of the caller's segment (TRUE)
                        \* or is false, the tag's ranges deciding (FALSE)
    SegmentsZeroed,     \* dma_map_sg_attrs: segs from kmem_zalloc (TRUE)
                        \* or left as the memory was (FALSE)
    SyncAtMap           \* dma_map_sg_attrs:
                        \* (attrs & DMA_ATTR_SKIP_CPU_SYNC) == 0

VARIABLES
    pc,         \* "new", "zeroed", "mapped"
    ram,        \* per page, what RAM holds: "stale", "zero", "data"
    line,       \* per page, a dirty cached copy: "none", "old", "zero"
    coh,        \* per page, the map's segment has _BUS_DMAMAP_COHERENT
    wrote       \* ghost: the program has written the page

vars == <<pc, ram, line, coh, wrote>>

(* What a dirty line puts into RAM when it is written back. *)
Back(l) == IF l = "zero" THEN "zero" ELSE "stale"

(*
 * The flag a segment can be loaded with.  The device's tag has no
 * coherent range, so _bus_dmamap_load_paddr adds nothing; a loader
 * that reads the caller's segment gets what the segment's memory
 * held, which is anything unless the caller zeroed it.
 *)
Flags == IF TrustCallerFlag /\ ~SegmentsZeroed THEN BOOLEAN ELSE {FALSE}

Init ==
    /\ pc = "new"
    /\ ram = [p \in Pages |-> "stale"]
    /\ line \in [Pages -> {"none", "old"}]  \* left by the last owner
    /\ coh = [p \in Pages |-> FALSE]
    /\ wrote = [p \in Pages |-> FALSE]

Zero ==
    /\ pc = "new"
    /\ line' = [p \in Pages |-> "zero"]
    /\ pc' = "zeroed"
    /\ UNCHANGED <<ram, coh, wrote>>

Map ==
    /\ pc = "zeroed"
    /\ \E f \in [Pages -> Flags] :
        /\ coh' = f
        /\ IF SyncAtMap
           THEN /\ ram' = [p \in Pages |->
                           IF ~f[p] /\ line[p] # "none"
                           THEN Back(line[p]) ELSE ram[p]]
                /\ line' = [p \in Pages |->
                            IF ~f[p] THEN "none" ELSE line[p]]
           ELSE UNCHANGED <<ram, line>>
    /\ pc' = "mapped"
    /\ UNCHANGED wrote

Write(p) ==
    /\ pc = "mapped"
    /\ ram' = [ram EXCEPT ![p] = "data"]
    /\ wrote' = [wrote EXCEPT ![p] = TRUE]
    /\ UNCHANGED <<pc, line, coh>>

Evict(p) ==
    /\ line[p] # "none"
    /\ ram' = [ram EXCEPT ![p] = Back(line[p])]
    /\ line' = [line EXCEPT ![p] = "none"]
    /\ UNCHANGED <<pc, coh, wrote>>

Next == Zero \/ Map \/ \E p \in Pages : Write(p) \/ Evict(p)

Spec == Init /\ [][Next]_vars

Kept == \A p \in Pages : wrote[p] => ram[p] = "data"

Flushed == pc = "mapped" => \A p \in Pages : line[p] = "none"
=============================================================================
