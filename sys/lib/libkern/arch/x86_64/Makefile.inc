#	$NetBSD: Makefile.inc,v 1.7 2020/01/27 22:06:13 ad Exp $

SRCS+=	byte_swap_2.S byte_swap_4.S byte_swap_8.S
SRCS+=	ffs.S
SRCS+=	memchr.S memmove.S memset.S
NO_SRCS+=	memcpy.c
SRCS+=	strcat.S strchr.S strcmp.S
SRCS+=	strcpy.S strlen.S
SRCS+=	strrchr.S
SRCS+=	scanc.S skpc.S
SRCS+=	random.S
