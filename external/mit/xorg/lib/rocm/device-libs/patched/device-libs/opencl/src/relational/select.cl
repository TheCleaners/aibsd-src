/*===--------------------------------------------------------------------------
 *                   ROCm Device Libraries
 *
 * This file is distributed under the University of Illinois Open Source
 * License. See LICENSE.TXT for details.
 *===------------------------------------------------------------------------*/

#define _S(X) #X
#define S(X) _S(X)

#define _C(A,B) A##B
#define C(A,B) _C(A,B)

#define ATTR __attribute__((overloadable, const))
#define IATTR __attribute__((const))
#define AATTR(S) __attribute__((overloadable, const, alias(S)))

#pragma OPENCL EXTENSION cl_khr_fp16 : enable

#define char_mask ((char)1 << 7)
#define short_mask ((short)1 << 15)
#define int_mask ((int)1 << 31)
#define long_mask ((long)1 << 63)
#define float_mask int_mask
#define double_mask long_mask
#define half_mask short_mask

#define char_utype uchar
#define short_utype ushort
#define int_utype uint
#define long_utype ulong
#define float_itype int
#define float_utype uint
#define double_itype long
#define double_utype ulong
#define half_itype short
#define half_utype ushort

#define FGENS(T) \
IATTR static T \
sels_##T(T a, T b, T##_itype c) \
{ \
    return c ? b : a; \
} \
ATTR T select(T a, T b, T##_itype c) { return sels_##T(a, b, c); } \
ATTR T select(T a, T b, T##_utype c) { return sels_##T(a, b, C(as_,T##_itype)(c)); }

#define FGENV(N,T) \
IATTR static T##N \
selv_##T##N(T##N a, T##N b, C(T##_itype,N) c) \
{ \
    return as_##T##N(bitselect(C(as_,C(T##_itype,N))(a), C(as_,C(T##_itype,N))(b), (c & (C(T##_itype,N))T##_mask) != (C(T##_itype,N))0)); \
} \
ATTR T##N select(T##N a, T##N b, C(T##_itype,N) c) { return selv_##T##N(a, b, c); } \
ATTR T##N select(T##N a, T##N b, C(T##_utype,N) c) { return selv_##T##N(a, b, C(as_,C(T##_itype,N))(c)); }

#define FGEN(T) \
    FGENV(16,T) \
    FGENV(8,T) \
    FGENV(4,T) \
    FGENV(3,T) \
    FGENV(2,T) \
    FGENS(T)

FGEN(float)
FGEN(double)
FGEN(half)

#define IGENS(T) \
IATTR static T \
sels_##T(T a, T b, T c) \
{ \
    return c ? b : a; \
} \
ATTR T select(T a, T b, T c) { return sels_##T(a, b, c); } \
ATTR T select(T a, T b, T##_utype c) { return sels_##T(a, b, as_##T(c)); } \
ATTR T##_utype select(T##_utype a, T##_utype b, T c) { return C(as_,T##_utype)(sels_##T(as_##T(a), as_##T(b), c)); } \
ATTR T##_utype select(T##_utype a, T##_utype b, T##_utype c) { return C(as_,T##_utype)(sels_##T(as_##T(a), as_##T(b), as_##T(c))); }

#define IGENV(N,T) \
IATTR static T##N \
selv_##T##N(T##N a, T##N b, T##N c) \
{ \
    return bitselect(a, b, (c & (T##N)T##_mask) != (T##N)0); \
} \
ATTR T##N select(T##N a, T##N b, T##N c) { return selv_##T##N(a, b, c); } \
ATTR T##N select(T##N a, T##N b, C(T##_utype,N) c) { return selv_##T##N(a, b, as_##T##N(c)); } \
ATTR C(T##_utype,N) select(C(T##_utype,N) a, C(T##_utype,N) b, T##N c) { return C(as_,C(T##_utype,N))(selv_##T##N(as_##T##N(a), as_##T##N(b), c)); } \
ATTR C(T##_utype,N) select(C(T##_utype,N) a, C(T##_utype,N) b, C(T##_utype,N) c) { return C(as_,C(T##_utype,N))(selv_##T##N(as_##T##N(a), as_##T##N(b), as_##T##N(c))); }

#define IGEN(T) \
    IGENV(16,T) \
    IGENV(8,T) \
    IGENV(4,T) \
    IGENV(3,T) \
    IGENV(2,T) \
    IGENS(T)

IGEN(char)
IGEN(short)
IGEN(int)
IGEN(long)

