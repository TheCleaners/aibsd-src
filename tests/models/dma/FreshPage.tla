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
 * pgprot_writecombine).  The device reads RAM.  Two steps empty the
 * cache of the page: the pmap cleans and invalidates a page of RAM when
 * it enters an uncached mapping of it (aarch64 _pmap_enter and
 * _pmap_sync_uncached; arm32 with ARMv6/v7 MMUs pmap_enter,
 * pmap_kenter_pa and pmap_sync_uncached_ram; riscv and aarch64's
 * PMAP_MI configuration through the shared uvm/pmap pmap_enter and
 * pmap_md_sync_uncached_ram), and the sync when
 * the buffer is mapped for the device (dma_map_sg_attrs:
 * bus_dmamap_sync, PREREAD | PREWRITE) does, leaving out every segment
 * that the map holds as coherent (_bus_dmamap_sync_linear).  The arm32
 * pmaps of older MMUs do not clean (nor map a managed page uncached on
 * request).  On riscv harts without cache-block operations nothing can
 * clean, so the pmap maps no RAM non-cacheable there (set_cpufuncs,
 * pmap_pte_svpbmt, pte_enter_flags_to_pbmt).
 *
 * Checked:
 * - what the program has written to a page stays in RAM (Kept);
 * - once the buffer is mapped for the device, the cache holds nothing
 *   of it that is still to be written back (Flushed).
 *
 * Where the pmap cleans (CleanAtEnter), the program may write at any
 * time once its mapping is entered: before the buffer is mapped for a
 * device, or when it never is (vgem).  Where it does not, the program
 * must write only after the buffer is mapped for the device
 * (WriteAfterMap), the order of a driver that takes a buffer's table
 * once, when it creates the buffer, and keeps it for the buffer's
 * lifetime; otherwise the zeros are written back over its data.
 *
 * Assumed, not checked: while the page is mapped uncached, no
 * cacheable alias of it is written (the direct map, another write-back
 * mapping of the page); such a write makes a dirty line that no step
 * here accounts for.  Enter is one step: the pmap cleans before it
 * stores the entry, and on a remap the old entry's TLB entries are gone
 * before the old page is cleaned.
 *
 * Not modelled: clean lines that the CPU loads speculatively through
 * the direct map while the uncached mapping is in use.  They write
 * nothing back; the pmap cleans the page again when the uncached
 * mapping is removed, so that cached reads after it (the page daemon's)
 * do not find them.  That removal step is checked on hardware by
 * tests/modules/t_uncached, not here.
 *
 * Steps: Zero the page allocation's zero-fill; Enter the program's
 * uncached mapping being entered (by its first fault); Map
 * bus_dmamap_load_raw and the sync that follows it; Write a store
 * through the program's mapping; Evict the CPU writing a dirty line
 * back, at any time.
 *
 * Written in TLA+ itself: there is one thread, and the cache.
 *
 * FreshPage.cfg is the code as it is on aarch64 (both pmaps), ARMv6/v7
 * and riscv harts with cache-block operations;
 * FreshPage_zeroed.cfg a loader that takes the flag from the caller,
 * with a caller that zeroes its segments (the DRM layer's own guard,
 * kept); FreshPage_mapfirst.cfg a pmap that does not clean, with a
 * driver that maps for the device first.
 *)
EXTENDS Naturals

CONSTANTS
    Pages,              \* the pages of one buffer
    TrustCallerFlag,    \* _bus_dmamap_load_raw: coherent is read from
                        \* ds->_ds_flags of the caller's segment (TRUE)
                        \* or is false, the tag's ranges deciding (FALSE)
    SegmentsZeroed,     \* dma_map_sg_attrs: segs from kmem_zalloc (TRUE)
                        \* or left as the memory was (FALSE)
    SyncAtMap,          \* dma_map_sg_attrs:
                        \* (attrs & DMA_ATTR_SKIP_CPU_SYNC) == 0
    CleanAtEnter,       \* the pmap cleans the page when it enters an
                        \* uncached mapping of it (_pmap_enter and the
                        \* others named above)
    WriteAfterMap       \* the program writes only once the buffer is
                        \* mapped for the device

VARIABLES
    pc,         \* "new", "zeroed", "mapped"
    ram,        \* per page, what RAM holds: "stale", "zero", "data"
    line,       \* per page, a dirty cached copy: "none", "old", "zero"
    coh,        \* per page, the map's segment has _BUS_DMAMAP_COHERENT
    entered,    \* per page, the program's mapping is entered
    wrote       \* ghost: the program has written the page

vars == <<pc, ram, line, coh, entered, wrote>>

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
    /\ entered = [p \in Pages |-> FALSE]
    /\ wrote = [p \in Pages |-> FALSE]

Zero ==
    /\ pc = "new"
    /\ line' = [p \in Pages |-> "zero"]
    /\ pc' = "zeroed"
    /\ UNCHANGED <<ram, coh, entered, wrote>>

Enter(p) ==
    /\ pc # "new"
    /\ ~entered[p]
    /\ entered' = [entered EXCEPT ![p] = TRUE]
    /\ IF CleanAtEnter
       THEN /\ ram' = [ram EXCEPT ![p] =
                       IF line[p] # "none" THEN Back(line[p]) ELSE ram[p]]
            /\ line' = [line EXCEPT ![p] = "none"]
       ELSE UNCHANGED <<ram, line>>
    /\ UNCHANGED <<pc, coh, wrote>>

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
    /\ UNCHANGED <<entered, wrote>>

Write(p) ==
    /\ entered[p]
    /\ WriteAfterMap => pc = "mapped"
    /\ ram' = [ram EXCEPT ![p] = "data"]
    /\ wrote' = [wrote EXCEPT ![p] = TRUE]
    /\ UNCHANGED <<pc, line, coh, entered>>

Evict(p) ==
    /\ line[p] # "none"
    /\ ram' = [ram EXCEPT ![p] = Back(line[p])]
    /\ line' = [line EXCEPT ![p] = "none"]
    /\ UNCHANGED <<pc, coh, entered, wrote>>

Next == Zero \/ Map \/ \E p \in Pages : Enter(p) \/ Write(p) \/ Evict(p)

Spec == Init /\ [][Next]_vars

Kept == \A p \in Pages : wrote[p] => ram[p] = "data"

Flushed == pc = "mapped" => \A p \in Pages : line[p] = "none"
=============================================================================
