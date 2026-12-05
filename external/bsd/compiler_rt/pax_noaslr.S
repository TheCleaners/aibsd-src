/*	$NetBSD$	*/

/*
 * A PaX note asking for ASLR off, in the runtimes of the sanitizers
 * whose shadow memory and program ranges are at fixed addresses (asan,
 * tsan, msan): linked into a program, it marks the program as
 * `paxctl +a' would.  The kernel combines a program's PaX notes, this
 * one with crt's, and an explicit disable wins.
 */

	.section ".note.netbsd.pax", "a"
	.p2align 2

	.long	4		/* ELF_NOTE_PAX_NAMESZ */
	.long	4		/* ELF_NOTE_PAX_DESCSZ */
	.long	3		/* ELF_NOTE_TYPE_PAX_TAG */
	.ascii	"PaX\0"		/* ELF_NOTE_PAX_NAME */
	.long	0x20		/* ELF_NOTE_PAX_NOASLR */
