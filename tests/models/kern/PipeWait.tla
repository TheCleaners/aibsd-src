------------------------------- MODULE PipeWait -------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * PipeWait: before a reader or a writer of a pipe sleeps it waits for a moment
 * without the lock (pipe_await() in sys/kern/sys_pipe.c).  It isn't on the
 * condition variable then, so what the other end does wakes nobody.
 *
 * A step is what is done with the lock held.  The writer has Total bytes, one
 * for each step, and then closes its end.  The buffer has Size, and the reader
 * wakes the writer when less than Low are left, or when it goes to sleep
 * itself.  With Restart (PipeWait_restart.cfg) another thread closes the
 * descriptor the reader uses at some time, and the writer may stop to write:
 * the reader must return all the same.  It learns of the close only when it
 * was woken or has waited for a moment, not before: pipe_restart() may come
 * after the reader got the descriptor and before it looks.  So fd_close()
 * repeats that until the reader is gone.
 *
 * What holds: Ends: the reader sees all that was written and the end of it, and
 * both finish; with Restart, the reader returns after the close.
 *
 * Each of these variants fails:
 *   Look = FALSE	Ends: it sleeps though there is something to do
 *   Repeat = FALSE	Ends, with Restart: the close is missed
 *)
EXTENDS Integers
CONSTANTS Size, Low, Total,
	Restart,	\* the reader's descriptor is closed by another thread
	Look,		\* look at the buffer again before it sleeps
	Repeat		\* fd_close() wakes it until it is gone
VARIABLES cnt, left, eof, r, w, closed, got,
	saw		\* the reader was woken, or waited, after the close
vars == <<cnt, left, eof, r, w, closed, got, saw>>

\* r, w: "go" runs, "wait" for a moment, "sleep", "done"
Init ==
	/\ cnt = 0 /\ left = Total /\ eof = FALSE /\ got = 0
	/\ r = "go" /\ w = "go" /\ closed = FALSE /\ saw = FALSE

Wake(x) == IF x = "sleep" THEN "go" ELSE x

\* Data comes first, as in pipe_read().
Read ==
	/\ r = "go"
	/\ IF cnt > 0
	   THEN /\ cnt' = cnt - 1 /\ got' = got + 1
		/\ w' = (IF cnt - 1 < Low THEN Wake(w) ELSE w)
		/\ UNCHANGED r
	   ELSE /\ r' = (IF eof \/ saw THEN "done"
			ELSE IF closed THEN "sleep" ELSE "wait")
		/\ w' = Wake(w)
		/\ UNCHANGED <<cnt, got>>
	/\ UNCHANGED <<left, eof, closed, saw>>

\* The moment is over: it takes the lock again.
ReadAgain ==
	/\ r = "wait"
	/\ saw' = closed
	/\ r' = (IF (Look /\ (cnt > 0 \/ eof)) \/ closed
		THEN "go" ELSE "sleep")
	/\ UNCHANGED <<cnt, left, eof, w, closed, got>>

Write ==
	/\ w = "go"
	/\ IF left = 0 \/ r = "done"
	   THEN /\ w' = "done" /\ eof' = TRUE /\ r' = Wake(r)
		/\ UNCHANGED <<cnt, left>>
	   ELSE IF cnt < Size
	   THEN /\ cnt' = cnt + 1 /\ left' = left - 1 /\ r' = Wake(r)
		/\ UNCHANGED <<w, eof>>
	   ELSE /\ w' = "wait" /\ r' = Wake(r)
		/\ UNCHANGED <<cnt, left, eof>>
	/\ saw' = (saw \/ (r = "sleep" /\ closed))
	/\ UNCHANGED <<closed, got>>

WriteAgain ==
	/\ w = "wait"
	/\ w' = (IF Look /\ (cnt < Low \/ r = "done") THEN "go" ELSE "sleep")
	/\ UNCHANGED <<cnt, left, eof, r, closed, got, saw>>

Close ==
	/\ Restart /\ ~closed /\ closed' = TRUE
	/\ r' = Wake(r) /\ saw' = (r = "sleep")
	/\ UNCHANGED <<cnt, left, eof, w, got>>

CloseAgain ==
	/\ Repeat /\ closed /\ r = "sleep"
	/\ r' = "go" /\ saw' = TRUE
	/\ UNCHANGED <<cnt, left, eof, w, closed, got>>

\* The last close of the reading end wakes the writer.
Gone ==
	/\ r = "done" /\ w = "sleep" /\ w' = "go"
	/\ UNCHANGED <<cnt, left, eof, r, closed, got, saw>>

Next == Read \/ ReadAgain \/ Write \/ WriteAgain \/ Close \/ CloseAgain \/ Gone
Spec == Init /\ [][Next]_vars /\ WF_vars(Read) /\ WF_vars(ReadAgain) /\
    (Restart \/ WF_vars(Write)) /\ WF_vars(WriteAgain) /\ WF_vars(Close) /\
    WF_vars(CloseAgain) /\ WF_vars(Gone)

TypeOK ==
	/\ cnt \in 0..Size /\ left \in 0..Total /\ got \in 0..Total
	/\ {r, w} \subseteq {"go", "wait", "sleep", "done"}
	/\ {eof, closed, saw} \subseteq BOOLEAN
	/\ got + cnt + left = Total
Ends == <>(r = "done" /\ (Restart \/ (w = "done" /\ got = Total)))
==============================================================================
