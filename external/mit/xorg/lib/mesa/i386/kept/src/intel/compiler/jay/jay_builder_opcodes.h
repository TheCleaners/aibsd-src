
/*
 * Copyright 2026 Intel Corporation
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "jay_private.h"

#ifndef NDEBUG
#define type_assert(op, ...) if (!(__VA_ARGS__)) { fprintf(stderr, "%s does not allow type: ", #op); jay_print_type(stderr, t); fprintf(stderr, "\n"); } assert(__VA_ARGS__)
#else
#define type_assert(...)
#endif


static inline jay_inst *
_jay_NOP(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_NOP, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_NOP(b) _jay_NOP(b)


static inline void
_jay_NOP_untyped(jay_builder * b)
{
   jay_NOP(b);
}
#define jay_NOP_untyped(b) _jay_NOP_untyped(b)



static inline jay_inst *
_jay_AND(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(AND, 0
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_AND, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_AND(b, t, dst, src0, src1) _jay_AND(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_AND_u1(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AND(b, JAY_TYPE_U1, dst, src0, src1);
   return dst;
}
#define jay_AND_u1(b, src0, src1) _jay_AND_u1(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_AND_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AND(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_AND_u16(b, src0, src1) _jay_AND_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_AND_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AND(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_AND_u32(b, src0, src1) _jay_AND_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_OR(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(OR, 0
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_OR, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_OR(b, t, dst, src0, src1) _jay_OR(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_OR_u1(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_OR(b, JAY_TYPE_U1, dst, src0, src1);
   return dst;
}
#define jay_OR_u1(b, src0, src1) _jay_OR_u1(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_OR_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_OR(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_OR_u16(b, src0, src1) _jay_OR_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_OR_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_OR(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_OR_u32(b, src0, src1) _jay_OR_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_XOR(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(XOR, 0
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_XOR, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_XOR(b, t, dst, src0, src1) _jay_XOR(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_XOR_u1(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_XOR(b, JAY_TYPE_U1, dst, src0, src1);
   return dst;
}
#define jay_XOR_u1(b, src0, src1) _jay_XOR_u1(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_XOR_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_XOR(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_XOR_u16(b, src0, src1) _jay_XOR_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_XOR_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_XOR(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_XOR_u32(b, src0, src1) _jay_XOR_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_ADD(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(ADD, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_BF16
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ADD, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ADD(b, t, dst, src0, src1) _jay_ADD(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_ADD_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_ADD_u32(b, src0, src1) _jay_ADD_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_ADD_s32(b, src0, src1) _jay_ADD_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ADD(b, JAY_TYPE_U64, dst, src0, src1);
   return dst;
}
#define jay_ADD_u64(b, src0, src1) _jay_ADD_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ADD(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_ADD_s64(b, src0, src1) _jay_ADD_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_f32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD(b, JAY_TYPE_F32, dst, src0, src1);
   return dst;
}
#define jay_ADD_f32(b, src0, src1) _jay_ADD_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_f64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ADD(b, JAY_TYPE_F64, dst, src0, src1);
   return dst;
}
#define jay_ADD_f64(b, src0, src1) _jay_ADD_f64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_f16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD(b, JAY_TYPE_F16, dst, src0, src1);
   return dst;
}
#define jay_ADD_f16(b, src0, src1) _jay_ADD_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_bf16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD(b, JAY_TYPE_BF16, dst, src0, src1);
   return dst;
}
#define jay_ADD_bf16(b, src0, src1) _jay_ADD_bf16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_ADD_u16(b, src0, src1) _jay_ADD_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_ADD_s16(b, src0, src1) _jay_ADD_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_ADD_RTNE(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(ADD_RTNE, 0
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ADD_RTNE, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ADD_RTNE(b, t, dst, src0, src1) _jay_ADD_RTNE(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_ADD_RTNE_f32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ADD_RTNE(b, JAY_TYPE_F32, dst, src0, src1);
   return dst;
}
#define jay_ADD_RTNE_f32(b, src0, src1) _jay_ADD_RTNE_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ADD_RTNE_f64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ADD_RTNE(b, JAY_TYPE_F64, dst, src0, src1);
   return dst;
}
#define jay_ADD_RTNE_f64(b, src0, src1) _jay_ADD_RTNE_f64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_ADD3(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   type_assert(ADD3, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ADD3, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ADD3(b, t, dst, src0, src1, src2) _jay_ADD3(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_ADD3_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_ADD3(b, JAY_TYPE_U32, dst, src0, src1, src2);
   return dst;
}
#define jay_ADD3_u32(b, src0, src1, src2) _jay_ADD3_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_ADD3_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_ADD3(b, JAY_TYPE_S32, dst, src0, src1, src2);
   return dst;
}
#define jay_ADD3_s32(b, src0, src1, src2) _jay_ADD3_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_ADD3_u64(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 2);
   jay_ADD3(b, JAY_TYPE_U64, dst, src0, src1, src2);
   return dst;
}
#define jay_ADD3_u64(b, src0, src1, src2) _jay_ADD3_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_ADD3_s64(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 2);
   jay_ADD3(b, JAY_TYPE_S64, dst, src0, src1, src2);
   return dst;
}
#define jay_ADD3_s64(b, src0, src1, src2) _jay_ADD3_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_ADD3_u16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_ADD3(b, JAY_TYPE_U16, dst, src0, src1, src2);
   return dst;
}
#define jay_ADD3_u16(b, src0, src1, src2) _jay_ADD3_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_ADD3_s16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_ADD3(b, JAY_TYPE_S16, dst, src0, src1, src2);
   return dst;
}
#define jay_ADD3_s16(b, src0, src1, src2) _jay_ADD3_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_ASR(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(ASR, 0
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_S16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ASR, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ASR(b, t, dst, src0, src1) _jay_ASR(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_ASR_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ASR(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_ASR_s32(b, src0, src1) _jay_ASR_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ASR_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ASR(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_ASR_s64(b, src0, src1) _jay_ASR_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ASR_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ASR(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_ASR_s16(b, src0, src1) _jay_ASR_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_AVG(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(AVG, 0
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_AVG, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_AVG(b, t, dst, src0, src1) _jay_AVG(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_AVG_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AVG(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_AVG_s16(b, src0, src1) _jay_AVG_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_AVG_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AVG(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_AVG_s32(b, src0, src1) _jay_AVG_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_AVG_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AVG(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_AVG_u16(b, src0, src1) _jay_AVG_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_AVG_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AVG(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_AVG_u32(b, src0, src1) _jay_AVG_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_BFE(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   type_assert(BFE, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BFE, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BFE(b, t, dst, src0, src1, src2) _jay_BFE(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_BFE_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_BFE(b, JAY_TYPE_U32, dst, src0, src1, src2);
   return dst;
}
#define jay_BFE_u32(b, src0, src1, src2) _jay_BFE_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_BFE_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_BFE(b, JAY_TYPE_S32, dst, src0, src1, src2);
   return dst;
}
#define jay_BFE_s32(b, src0, src1, src2) _jay_BFE_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_BFI1(jay_builder * b, jay_def dst, jay_def src0, jay_def src1)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BFI1, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BFI1(b, dst, src0, src1) _jay_BFI1(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_BFI1_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_BFI1(b, dst, src0, src1);
   return dst;
}
#define jay_BFI1_u32(b, src0, src1) _jay_BFI1_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_BFI2(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1)) && (jay_is_flag(src2) || jay_is_imm(src2))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BFI2, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BFI2(b, dst, src0, src1, src2) _jay_BFI2(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_BFI2_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_BFI2(b, dst, src0, src1, src2);
   return dst;
}
#define jay_BFI2_u32(b, src0, src1, src2) _jay_BFI2_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_BFN(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2, uint8_t ctrl)
{
   type_assert(BFN, 0
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BFN, 3, sizeof(jay_bfn_info));
   jay_set_bfn_ctrl(inst, ctrl);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BFN(b, t, dst, src0, src1, src2, ctrl) _jay_BFN(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2), ctrl)


static inline jay_def
_jay_BFN_u16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2, uint8_t ctrl)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_BFN(b, JAY_TYPE_U16, dst, src0, src1, src2, ctrl);
   return dst;
}
#define jay_BFN_u16(b, src0, src1, src2, ctrl) _jay_BFN_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2), ctrl)
static inline jay_def
_jay_BFN_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2, uint8_t ctrl)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_BFN(b, JAY_TYPE_U32, dst, src0, src1, src2, ctrl);
   return dst;
}
#define jay_BFN_u32(b, src0, src1, src2, ctrl) _jay_BFN_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2), ctrl)



static inline jay_inst *
_jay_BFREV(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BFREV, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BFREV(b, dst, src0) _jay_BFREV(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_BFREV_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_BFREV(b, dst, src0);
   return dst;
}
#define jay_BFREV_u32(b, src0) _jay_BFREV_u32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_CBIT(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_CBIT, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_CBIT(b, dst, src0) _jay_CBIT(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_CBIT_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CBIT(b, dst, src0);
   return dst;
}
#define jay_CBIT_u32(b, src0) _jay_CBIT_u32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_CVT(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   type_assert(CVT, 0
    || t == JAY_TYPE_U8
    || t == JAY_TYPE_S8
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_BF16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_CVT, 1, sizeof(jay_cvt_info));
   jay_set_cvt_src_type(inst, src_type);
   jay_set_cvt_rounding_mode(inst, rounding_mode);
   jay_set_cvt_index(inst, index);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_CVT(b, t, dst, src0, src_type, rounding_mode, index) _jay_CVT(b, t, dst, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)


static inline jay_def
_jay_CVT_u8(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_U8, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_u8(b, src0, src_type, rounding_mode, index) _jay_CVT_u8(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_s8(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_S8, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_s8(b, src0, src_type, rounding_mode, index) _jay_CVT_s8(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_u16(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_U16, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_u16(b, src0, src_type, rounding_mode, index) _jay_CVT_u16(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_s16(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_S16, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_s16(b, src0, src_type, rounding_mode, index) _jay_CVT_s16(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_u32(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_U32, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_u32(b, src0, src_type, rounding_mode, index) _jay_CVT_u32(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_s32(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_S32, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_s32(b, src0, src_type, rounding_mode, index) _jay_CVT_s32(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_u64(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_CVT(b, JAY_TYPE_U64, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_u64(b, src0, src_type, rounding_mode, index) _jay_CVT_u64(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_s64(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_CVT(b, JAY_TYPE_S64, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_s64(b, src0, src_type, rounding_mode, index) _jay_CVT_s64(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_f32(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_F32, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_f32(b, src0, src_type, rounding_mode, index) _jay_CVT_f32(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_f64(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_CVT(b, JAY_TYPE_F64, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_f64(b, src0, src_type, rounding_mode, index) _jay_CVT_f64(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_f16(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_F16, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_f16(b, src0, src_type, rounding_mode, index) _jay_CVT_f16(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)
static inline jay_def
_jay_CVT_bf16(jay_builder * b, jay_def src0, enum jay_type src_type, enum jay_rounding_mode rounding_mode, uint8_t index)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_CVT(b, JAY_TYPE_BF16, dst, src0, src_type, rounding_mode, index);
   return dst;
}
#define jay_CVT_bf16(b, src0, src_type, rounding_mode, index) _jay_CVT_bf16(b, JAY_BUILD_SRC(src0), src_type, rounding_mode, index)



static inline jay_inst *
_jay_FBH(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0)
{
   type_assert(FBH, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_FBH, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_FBH(b, t, dst, src0) _jay_FBH(b, t, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_FBH_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_FBH(b, JAY_TYPE_U32, dst, src0);
   return dst;
}
#define jay_FBH_u32(b, src0) _jay_FBH_u32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_FBH_s32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_FBH(b, JAY_TYPE_S32, dst, src0);
   return dst;
}
#define jay_FBH_s32(b, src0) _jay_FBH_s32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_FBL(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_FBL, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_FBL(b, dst, src0) _jay_FBL(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_FBL_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_FBL(b, dst, src0);
   return dst;
}
#define jay_FBL_u32(b, src0) _jay_FBL_u32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_LZD(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_LZD, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_LZD(b, dst, src0) _jay_LZD(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_LZD_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_LZD(b, dst, src0);
   return dst;
}
#define jay_LZD_u32(b, src0) _jay_LZD_u32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_FRC(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0)
{
   type_assert(FRC, 0
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_FRC, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_FRC(b, t, dst, src0) _jay_FRC(b, t, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_FRC_f32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_FRC(b, JAY_TYPE_F32, dst, src0);
   return dst;
}
#define jay_FRC_f32(b, src0) _jay_FRC_f32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_FRC_f64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_FRC(b, JAY_TYPE_F64, dst, src0);
   return dst;
}
#define jay_FRC_f64(b, src0) _jay_FRC_f64(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_MAD(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   type_assert(MAD, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_BF16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MAD, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MAD(b, t, dst, src0, src1, src2) _jay_MAD(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_MAD_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAD(b, JAY_TYPE_U32, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_u32(b, src0, src1, src2) _jay_MAD_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MAD_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAD(b, JAY_TYPE_S32, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_s32(b, src0, src1, src2) _jay_MAD_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MAD_u16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAD(b, JAY_TYPE_U16, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_u16(b, src0, src1, src2) _jay_MAD_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MAD_s16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAD(b, JAY_TYPE_S16, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_s16(b, src0, src1, src2) _jay_MAD_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MAD_f32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAD(b, JAY_TYPE_F32, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_f32(b, src0, src1, src2) _jay_MAD_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MAD_f64(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 2);
   jay_MAD(b, JAY_TYPE_F64, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_f64(b, src0, src1, src2) _jay_MAD_f64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MAD_f16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAD(b, JAY_TYPE_F16, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_f16(b, src0, src1, src2) _jay_MAD_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MAD_bf16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAD(b, JAY_TYPE_BF16, dst, src0, src1, src2);
   return dst;
}
#define jay_MAD_bf16(b, src0, src1, src2) _jay_MAD_bf16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_MAC(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   enum jay_type t = JAY_TYPE_F32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MAC, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MAC(b, dst, src0, src1, src2) _jay_MAC(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_MAC_f32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MAC(b, dst, src0, src1, src2);
   return dst;
}
#define jay_MAC_f32(b, src0, src1, src2) _jay_MAC_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_MAX(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(MAX, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_BF16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MAX, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MAX(b, t, dst, src0, src1) _jay_MAX(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_MAX_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MAX(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_MAX_u32(b, src0, src1) _jay_MAX_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MAX(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_MAX_s32(b, src0, src1) _jay_MAX_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_MAX(b, JAY_TYPE_U64, dst, src0, src1);
   return dst;
}
#define jay_MAX_u64(b, src0, src1) _jay_MAX_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_MAX(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_MAX_s64(b, src0, src1) _jay_MAX_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MAX(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_MAX_u16(b, src0, src1) _jay_MAX_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MAX(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_MAX_s16(b, src0, src1) _jay_MAX_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_f32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MAX(b, JAY_TYPE_F32, dst, src0, src1);
   return dst;
}
#define jay_MAX_f32(b, src0, src1) _jay_MAX_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_f64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_MAX(b, JAY_TYPE_F64, dst, src0, src1);
   return dst;
}
#define jay_MAX_f64(b, src0, src1) _jay_MAX_f64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_f16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MAX(b, JAY_TYPE_F16, dst, src0, src1);
   return dst;
}
#define jay_MAX_f16(b, src0, src1) _jay_MAX_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MAX_bf16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MAX(b, JAY_TYPE_BF16, dst, src0, src1);
   return dst;
}
#define jay_MAX_bf16(b, src0, src1) _jay_MAX_bf16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_MIN(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(MIN, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_BF16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MIN, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MIN(b, t, dst, src0, src1) _jay_MIN(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_MIN_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MIN(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_MIN_u32(b, src0, src1) _jay_MIN_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MIN(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_MIN_s32(b, src0, src1) _jay_MIN_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_MIN(b, JAY_TYPE_U64, dst, src0, src1);
   return dst;
}
#define jay_MIN_u64(b, src0, src1) _jay_MIN_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_MIN(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_MIN_s64(b, src0, src1) _jay_MIN_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MIN(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_MIN_u16(b, src0, src1) _jay_MIN_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MIN(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_MIN_s16(b, src0, src1) _jay_MIN_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_f32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MIN(b, JAY_TYPE_F32, dst, src0, src1);
   return dst;
}
#define jay_MIN_f32(b, src0, src1) _jay_MIN_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_f64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_MIN(b, JAY_TYPE_F64, dst, src0, src1);
   return dst;
}
#define jay_MIN_f64(b, src0, src1) _jay_MIN_f64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_f16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MIN(b, JAY_TYPE_F16, dst, src0, src1);
   return dst;
}
#define jay_MIN_f16(b, src0, src1) _jay_MIN_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MIN_bf16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MIN(b, JAY_TYPE_BF16, dst, src0, src1);
   return dst;
}
#define jay_MIN_bf16(b, src0, src1) _jay_MIN_bf16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_MOV(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MOV, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MOV(b, dst, src0) _jay_MOV(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_MOV_u1(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MOV(b, dst, src0);
   return dst;
}
#define jay_MOV_u1(b, src0) _jay_MOV_u1(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MOV_u16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MOV(b, dst, src0);
   return dst;
}
#define jay_MOV_u16(b, src0) _jay_MOV_u16(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MOV_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MOV(b, dst, src0);
   return dst;
}
#define jay_MOV_u32(b, src0) _jay_MOV_u32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MOV_u64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_MOV(b, dst, src0);
   return dst;
}
#define jay_MOV_u64(b, src0) _jay_MOV_u64(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_MODIFIER(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0)
{
   type_assert(MODIFIER, 0
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_S8
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MODIFIER, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MODIFIER(b, t, dst, src0) _jay_MODIFIER(b, t, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_MODIFIER_f32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MODIFIER(b, JAY_TYPE_F32, dst, src0);
   return dst;
}
#define jay_MODIFIER_f32(b, src0) _jay_MODIFIER_f32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_f64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_MODIFIER(b, JAY_TYPE_F64, dst, src0);
   return dst;
}
#define jay_MODIFIER_f64(b, src0) _jay_MODIFIER_f64(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_f16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MODIFIER(b, JAY_TYPE_F16, dst, src0);
   return dst;
}
#define jay_MODIFIER_f16(b, src0) _jay_MODIFIER_f16(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_s16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MODIFIER(b, JAY_TYPE_S16, dst, src0);
   return dst;
}
#define jay_MODIFIER_s16(b, src0) _jay_MODIFIER_s16(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_s32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MODIFIER(b, JAY_TYPE_S32, dst, src0);
   return dst;
}
#define jay_MODIFIER_s32(b, src0) _jay_MODIFIER_s32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_s64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_MODIFIER(b, JAY_TYPE_S64, dst, src0);
   return dst;
}
#define jay_MODIFIER_s64(b, src0) _jay_MODIFIER_s64(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_u16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MODIFIER(b, JAY_TYPE_U16, dst, src0);
   return dst;
}
#define jay_MODIFIER_u16(b, src0) _jay_MODIFIER_u16(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MODIFIER(b, JAY_TYPE_U32, dst, src0);
   return dst;
}
#define jay_MODIFIER_u32(b, src0) _jay_MODIFIER_u32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_u64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_MODIFIER(b, JAY_TYPE_U64, dst, src0);
   return dst;
}
#define jay_MODIFIER_u64(b, src0) _jay_MODIFIER_u64(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_MODIFIER_s8(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MODIFIER(b, JAY_TYPE_S8, dst, src0);
   return dst;
}
#define jay_MODIFIER_s8(b, src0) _jay_MODIFIER_s8(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_MUL(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(MUL, 0
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_BF16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MUL, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MUL(b, t, dst, src0, src1) _jay_MUL(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_MUL_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_MUL_u16(b, src0, src1) _jay_MUL_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_MUL_s16(b, src0, src1) _jay_MUL_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_f32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL(b, JAY_TYPE_F32, dst, src0, src1);
   return dst;
}
#define jay_MUL_f32(b, src0, src1) _jay_MUL_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_f64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_MUL(b, JAY_TYPE_F64, dst, src0, src1);
   return dst;
}
#define jay_MUL_f64(b, src0, src1) _jay_MUL_f64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_f16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL(b, JAY_TYPE_F16, dst, src0, src1);
   return dst;
}
#define jay_MUL_f16(b, src0, src1) _jay_MUL_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_bf16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL(b, JAY_TYPE_BF16, dst, src0, src1);
   return dst;
}
#define jay_MUL_bf16(b, src0, src1) _jay_MUL_bf16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_MUL_HIGH(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(MUL_HIGH, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MUL_HIGH, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MUL_HIGH(b, t, dst, src0, src1) _jay_MUL_HIGH(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_MUL_HIGH_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_HIGH(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_MUL_HIGH_u32(b, src0, src1) _jay_MUL_HIGH_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_HIGH_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_HIGH(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_MUL_HIGH_s32(b, src0, src1) _jay_MUL_HIGH_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_MUL_32X16(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(MUL_32X16, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MUL_32X16, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MUL_32X16(b, t, dst, src0, src1) _jay_MUL_32X16(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_MUL_32X16_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_32X16(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_MUL_32X16_u32(b, src0, src1) _jay_MUL_32X16_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_32X16_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_32X16(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_MUL_32X16_s32(b, src0, src1) _jay_MUL_32X16_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_MUL_32_PART(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(MUL_32_PART, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MUL_32_PART, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MUL_32_PART(b, t, dst, src0, src1) _jay_MUL_32_PART(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_MUL_32_PART_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_32_PART(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_MUL_32_PART_u32(b, src0, src1) _jay_MUL_32_PART_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MUL_32_PART_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_32_PART(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_MUL_32_PART_s32(b, src0, src1) _jay_MUL_32_PART_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_MUL_32(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, bool high)
{
   type_assert(MUL_32, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MUL_32, 2, sizeof(jay_mul_32_info));
   jay_set_mul_32_high(inst, high);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MUL_32(b, t, dst, src0, src1, high) _jay_MUL_32(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), high)


static inline jay_def
_jay_MUL_32_u32(jay_builder * b, jay_def src0, jay_def src1, bool high)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_32(b, JAY_TYPE_U32, dst, src0, src1, high);
   return dst;
}
#define jay_MUL_32_u32(b, src0, src1, high) _jay_MUL_32_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), high)
static inline jay_def
_jay_MUL_32_s32(jay_builder * b, jay_def src0, jay_def src1, bool high)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MUL_32(b, JAY_TYPE_S32, dst, src0, src1, high);
   return dst;
}
#define jay_MUL_32_s32(b, src0, src1, high) _jay_MUL_32_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), high)



static inline jay_inst *
_jay_MACL(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   type_assert(MACL, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MACL, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MACL(b, t, dst, src0, src1, src2) _jay_MACL(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_MACL_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MACL(b, JAY_TYPE_U32, dst, src0, src1, src2);
   return dst;
}
#define jay_MACL_u32(b, src0, src1, src2) _jay_MACL_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MACL_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MACL(b, JAY_TYPE_S32, dst, src0, src1, src2);
   return dst;
}
#define jay_MACL_s32(b, src0, src1, src2) _jay_MACL_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_MACH(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   type_assert(MACH, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MACH, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MACH(b, t, dst, src0, src1, src2) _jay_MACH(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_MACH_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MACH(b, JAY_TYPE_U32, dst, src0, src1, src2);
   return dst;
}
#define jay_MACH_u32(b, src0, src1, src2) _jay_MACH_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_MACH_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_MACH(b, JAY_TYPE_S32, dst, src0, src1, src2);
   return dst;
}
#define jay_MACH_s32(b, src0, src1, src2) _jay_MACH_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_SEL(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   type_assert(SEL, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_F16
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SEL, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SEL(b, t, dst, src0, src1, src2) _jay_SEL(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_SEL_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_SEL(b, JAY_TYPE_U32, dst, src0, src1, src2);
   return dst;
}
#define jay_SEL_u32(b, src0, src1, src2) _jay_SEL_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_SEL_f32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_SEL(b, JAY_TYPE_F32, dst, src0, src1, src2);
   return dst;
}
#define jay_SEL_f32(b, src0, src1, src2) _jay_SEL_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_SEL_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_SEL(b, JAY_TYPE_S32, dst, src0, src1, src2);
   return dst;
}
#define jay_SEL_s32(b, src0, src1, src2) _jay_SEL_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_SEL_u1(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_SEL(b, JAY_TYPE_U1, dst, src0, src1, src2);
   return dst;
}
#define jay_SEL_u1(b, src0, src1, src2) _jay_SEL_u1(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_SEL_s16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_SEL(b, JAY_TYPE_S16, dst, src0, src1, src2);
   return dst;
}
#define jay_SEL_s16(b, src0, src1, src2) _jay_SEL_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_SEL_u16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_SEL(b, JAY_TYPE_U16, dst, src0, src1, src2);
   return dst;
}
#define jay_SEL_u16(b, src0, src1, src2) _jay_SEL_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_SEL_f16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_SEL(b, JAY_TYPE_F16, dst, src0, src1, src2);
   return dst;
}
#define jay_SEL_f16(b, src0, src1, src2) _jay_SEL_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_CSEL(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   type_assert(CSEL, 0
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_F32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_CSEL, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_CSEL(b, t, dst, src0, src1, src2) _jay_CSEL(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_CSEL_u16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_CSEL(b, JAY_TYPE_U16, dst, src0, src1, src2);
   return dst;
}
#define jay_CSEL_u16(b, src0, src1, src2) _jay_CSEL_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_CSEL_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_CSEL(b, JAY_TYPE_U32, dst, src0, src1, src2);
   return dst;
}
#define jay_CSEL_u32(b, src0, src1, src2) _jay_CSEL_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_CSEL_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_CSEL(b, JAY_TYPE_S32, dst, src0, src1, src2);
   return dst;
}
#define jay_CSEL_s32(b, src0, src1, src2) _jay_CSEL_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_CSEL_f16(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_CSEL(b, JAY_TYPE_F16, dst, src0, src1, src2);
   return dst;
}
#define jay_CSEL_f16(b, src0, src1, src2) _jay_CSEL_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))
static inline jay_def
_jay_CSEL_f32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_CSEL(b, JAY_TYPE_F32, dst, src0, src1, src2);
   return dst;
}
#define jay_CSEL_f32(b, src0, src1, src2) _jay_CSEL_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_DP4A_UU(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1)) && (jay_is_flag(src2) || jay_is_imm(src2))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_DP4A_UU, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_DP4A_UU(b, dst, src0, src1, src2) _jay_DP4A_UU(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_DP4A_UU_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_DP4A_UU(b, dst, src0, src1, src2);
   return dst;
}
#define jay_DP4A_UU_u32(b, src0, src1, src2) _jay_DP4A_UU_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_DP4A_SS(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   enum jay_type t = JAY_TYPE_S32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_DP4A_SS, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_DP4A_SS(b, dst, src0, src1, src2) _jay_DP4A_SS(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_DP4A_SS_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_DP4A_SS(b, dst, src0, src1, src2);
   return dst;
}
#define jay_DP4A_SS_s32(b, src0, src1, src2) _jay_DP4A_SS_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_DP4A_SU(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, jay_def src2)
{
   enum jay_type t = JAY_TYPE_S32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_DP4A_SU, 3, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_DP4A_SU(b, dst, src0, src1, src2) _jay_DP4A_SU(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))


static inline jay_def
_jay_DP4A_SU_s32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1) && jay_is_uniform(src2)) ? UGPR : GPR, 1);
   jay_DP4A_SU(b, dst, src0, src1, src2);
   return dst;
}
#define jay_DP4A_SU_s32(b, src0, src1, src2) _jay_DP4A_SU_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2))



static inline jay_inst *
_jay_RNDD(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0)
{
   type_assert(RNDD, 0
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_RNDD, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_RNDD(b, t, dst, src0) _jay_RNDD(b, t, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_RNDD_f16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_RNDD(b, JAY_TYPE_F16, dst, src0);
   return dst;
}
#define jay_RNDD_f16(b, src0) _jay_RNDD_f16(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_RNDD_f32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_RNDD(b, JAY_TYPE_F32, dst, src0);
   return dst;
}
#define jay_RNDD_f32(b, src0) _jay_RNDD_f32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_RNDD_f64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_RNDD(b, JAY_TYPE_F64, dst, src0);
   return dst;
}
#define jay_RNDD_f64(b, src0) _jay_RNDD_f64(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_RNDZ(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0)
{
   type_assert(RNDZ, 0
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_RNDZ, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_RNDZ(b, t, dst, src0) _jay_RNDZ(b, t, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_RNDZ_f16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_RNDZ(b, JAY_TYPE_F16, dst, src0);
   return dst;
}
#define jay_RNDZ_f16(b, src0) _jay_RNDZ_f16(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_RNDZ_f32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_RNDZ(b, JAY_TYPE_F32, dst, src0);
   return dst;
}
#define jay_RNDZ_f32(b, src0) _jay_RNDZ_f32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_RNDZ_f64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_RNDZ(b, JAY_TYPE_F64, dst, src0);
   return dst;
}
#define jay_RNDZ_f64(b, src0) _jay_RNDZ_f64(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_RNDE(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0)
{
   type_assert(RNDE, 0
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_RNDE, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_RNDE(b, t, dst, src0) _jay_RNDE(b, t, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_RNDE_f16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_RNDE(b, JAY_TYPE_F16, dst, src0);
   return dst;
}
#define jay_RNDE_f16(b, src0) _jay_RNDE_f16(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_RNDE_f32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_RNDE(b, JAY_TYPE_F32, dst, src0);
   return dst;
}
#define jay_RNDE_f32(b, src0) _jay_RNDE_f32(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_RNDE_f64(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_RNDE(b, JAY_TYPE_F64, dst, src0);
   return dst;
}
#define jay_RNDE_f64(b, src0) _jay_RNDE_f64(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_MATH(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, enum jay_math op)
{
   type_assert(MATH, 0
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_F32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MATH, 1, sizeof(jay_math_info));
   jay_set_math_op(inst, op);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MATH(b, t, dst, src0, op) _jay_MATH(b, t, dst, JAY_BUILD_SRC(src0), op)


static inline jay_def
_jay_MATH_f16(jay_builder * b, jay_def src0, enum jay_math op)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MATH(b, JAY_TYPE_F16, dst, src0, op);
   return dst;
}
#define jay_MATH_f16(b, src0, op) _jay_MATH_f16(b, JAY_BUILD_SRC(src0), op)
static inline jay_def
_jay_MATH_f32(jay_builder * b, jay_def src0, enum jay_math op)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_MATH(b, JAY_TYPE_F32, dst, src0, op);
   return dst;
}
#define jay_MATH_f32(b, src0, op) _jay_MATH_f32(b, JAY_BUILD_SRC(src0), op)



static inline jay_inst *
_jay_ROL(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(ROL, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_S64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ROL, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ROL(b, t, dst, src0, src1) _jay_ROL(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_ROL_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROL(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_ROL_u32(b, src0, src1) _jay_ROL_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROL_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ROL(b, JAY_TYPE_U64, dst, src0, src1);
   return dst;
}
#define jay_ROL_u64(b, src0, src1) _jay_ROL_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROL_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROL(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_ROL_u16(b, src0, src1) _jay_ROL_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROL_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROL(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_ROL_s16(b, src0, src1) _jay_ROL_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROL_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROL(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_ROL_s32(b, src0, src1) _jay_ROL_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROL_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ROL(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_ROL_s64(b, src0, src1) _jay_ROL_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_ROR(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(ROR, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_S64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ROR, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ROR(b, t, dst, src0, src1) _jay_ROR(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_ROR_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROR(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_ROR_u32(b, src0, src1) _jay_ROR_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROR_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ROR(b, JAY_TYPE_U64, dst, src0, src1);
   return dst;
}
#define jay_ROR_u64(b, src0, src1) _jay_ROR_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROR_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROR(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_ROR_u16(b, src0, src1) _jay_ROR_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROR_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROR(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_ROR_s16(b, src0, src1) _jay_ROR_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROR_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_ROR(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_ROR_s32(b, src0, src1) _jay_ROR_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_ROR_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_ROR(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_ROR_s64(b, src0, src1) _jay_ROR_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_SHL(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(SHL, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_S64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SHL, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SHL(b, t, dst, src0, src1) _jay_SHL(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_SHL_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHL(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_SHL_u32(b, src0, src1) _jay_SHL_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHL_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_SHL(b, JAY_TYPE_U64, dst, src0, src1);
   return dst;
}
#define jay_SHL_u64(b, src0, src1) _jay_SHL_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHL_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHL(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_SHL_u16(b, src0, src1) _jay_SHL_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHL_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHL(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_SHL_s16(b, src0, src1) _jay_SHL_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHL_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHL(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_SHL_s32(b, src0, src1) _jay_SHL_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHL_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_SHL(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_SHL_s64(b, src0, src1) _jay_SHL_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_SHR(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(SHR, 0
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_S64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SHR, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SHR(b, t, dst, src0, src1) _jay_SHR(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_SHR_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHR(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_SHR_u32(b, src0, src1) _jay_SHR_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHR_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_SHR(b, JAY_TYPE_U64, dst, src0, src1);
   return dst;
}
#define jay_SHR_u64(b, src0, src1) _jay_SHR_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHR_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHR(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_SHR_u16(b, src0, src1) _jay_SHR_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHR_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHR(b, JAY_TYPE_S16, dst, src0, src1);
   return dst;
}
#define jay_SHR_s16(b, src0, src1) _jay_SHR_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHR_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHR(b, JAY_TYPE_S32, dst, src0, src1);
   return dst;
}
#define jay_SHR_s32(b, src0, src1) _jay_SHR_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHR_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 2);
   jay_SHR(b, JAY_TYPE_S64, dst, src0, src1);
   return dst;
}
#define jay_SHR_s64(b, src0, src1) _jay_SHR_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_QUAD_SWIZZLE(jay_builder * b, jay_def dst, jay_def src0, enum jay_quad_swizzle swizzle)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_QUAD_SWIZZLE, 1, sizeof(jay_quad_swizzle_info));
   jay_set_quad_swizzle_swizzle(inst, swizzle);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_QUAD_SWIZZLE(b, dst, src0, swizzle) _jay_QUAD_SWIZZLE(b, dst, JAY_BUILD_SRC(src0), swizzle)


static inline jay_def
_jay_QUAD_SWIZZLE_u1(jay_builder * b, jay_def src0, enum jay_quad_swizzle swizzle)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_QUAD_SWIZZLE(b, dst, src0, swizzle);
   return dst;
}
#define jay_QUAD_SWIZZLE_u1(b, src0, swizzle) _jay_QUAD_SWIZZLE_u1(b, JAY_BUILD_SRC(src0), swizzle)
static inline jay_def
_jay_QUAD_SWIZZLE_u32(jay_builder * b, jay_def src0, enum jay_quad_swizzle swizzle)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_QUAD_SWIZZLE(b, dst, src0, swizzle);
   return dst;
}
#define jay_QUAD_SWIZZLE_u32(b, src0, swizzle) _jay_QUAD_SWIZZLE_u32(b, JAY_BUILD_SRC(src0), swizzle)



static inline jay_inst *
_jay_SYNC(jay_builder * b, jay_def src0, enum tgl_sync_function op)
{
   enum jay_type t = JAY_TYPE_U32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SYNC, 1, sizeof(jay_sync_info));
   jay_set_sync_op(inst, op);

   inst->type = t;
   inst->uniform = true;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SYNC(b, src0, op) _jay_SYNC(b, JAY_BUILD_SRC(src0), op)


static inline void
_jay_SYNC_u32(jay_builder * b, jay_def src0, enum tgl_sync_function op)
{
   jay_SYNC(b, src0, op);
}
#define jay_SYNC_u32(b, src0, op) _jay_SYNC_u32(b, JAY_BUILD_SRC(src0), op)



static inline jay_inst *
_jay_SCHEDULE_BARRIER(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SCHEDULE_BARRIER, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SCHEDULE_BARRIER(b) _jay_SCHEDULE_BARRIER(b)


static inline void
_jay_SCHEDULE_BARRIER_untyped(jay_builder * b)
{
   jay_SCHEDULE_BARRIER(b);
}
#define jay_SCHEDULE_BARRIER_untyped(b) _jay_SCHEDULE_BARRIER_untyped(b)



static inline jay_inst *
_jay_CHECK_TDR(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_CHECK_TDR, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_CHECK_TDR(b) _jay_CHECK_TDR(b)


static inline void
_jay_CHECK_TDR_untyped(jay_builder * b)
{
   jay_CHECK_TDR(b);
}
#define jay_CHECK_TDR_untyped(b) _jay_CHECK_TDR_untyped(b)



static inline jay_inst *
_jay_BRD(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BRD, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BRD(b) _jay_BRD(b)


static inline void
_jay_BRD_untyped(jay_builder * b)
{
   jay_BRD(b);
}
#define jay_BRD_untyped(b) _jay_BRD_untyped(b)



static inline jay_inst *
_jay_ILLEGAL(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ILLEGAL, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ILLEGAL(b) _jay_ILLEGAL(b)


static inline void
_jay_ILLEGAL_untyped(jay_builder * b)
{
   jay_ILLEGAL(b);
}
#define jay_ILLEGAL_untyped(b) _jay_ILLEGAL_untyped(b)



static inline jay_inst *
_jay_GOTO(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_GOTO, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_GOTO(b) _jay_GOTO(b)


static inline void
_jay_GOTO_untyped(jay_builder * b)
{
   jay_GOTO(b);
}
#define jay_GOTO_untyped(b) _jay_GOTO_untyped(b)



static inline jay_inst *
_jay_JOIN(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_JOIN, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_JOIN(b) _jay_JOIN(b)


static inline void
_jay_JOIN_untyped(jay_builder * b)
{
   jay_JOIN(b);
}
#define jay_JOIN_untyped(b) _jay_JOIN_untyped(b)



static inline jay_inst *
_jay_IF(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_IF, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_IF(b) _jay_IF(b)


static inline void
_jay_IF_untyped(jay_builder * b)
{
   jay_IF(b);
}
#define jay_IF_untyped(b) _jay_IF_untyped(b)



static inline jay_inst *
_jay_ELSE(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ELSE, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ELSE(b) _jay_ELSE(b)


static inline void
_jay_ELSE_untyped(jay_builder * b)
{
   jay_ELSE(b);
}
#define jay_ELSE_untyped(b) _jay_ELSE_untyped(b)



static inline jay_inst *
_jay_ENDIF(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ENDIF, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ENDIF(b) _jay_ENDIF(b)


static inline void
_jay_ENDIF_untyped(jay_builder * b)
{
   jay_ENDIF(b);
}
#define jay_ENDIF_untyped(b) _jay_ENDIF_untyped(b)



static inline jay_inst *
_jay_WHILE(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_WHILE, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_WHILE(b) _jay_WHILE(b)


static inline void
_jay_WHILE_untyped(jay_builder * b)
{
   jay_WHILE(b);
}
#define jay_WHILE_untyped(b) _jay_WHILE_untyped(b)



static inline jay_inst *
_jay_BREAK(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BREAK, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BREAK(b) _jay_BREAK(b)


static inline void
_jay_BREAK_untyped(jay_builder * b)
{
   jay_BREAK(b);
}
#define jay_BREAK_untyped(b) _jay_BREAK_untyped(b)



static inline jay_inst *
_jay_CONT(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_CONT, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_CONT(b) _jay_CONT(b)


static inline void
_jay_CONT_untyped(jay_builder * b)
{
   jay_CONT(b);
}
#define jay_CONT_untyped(b) _jay_CONT_untyped(b)



static inline jay_inst *
_jay_CALL(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_CALL, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_CALL(b) _jay_CALL(b)


static inline void
_jay_CALL_untyped(jay_builder * b)
{
   jay_CALL(b);
}
#define jay_CALL_untyped(b) _jay_CALL_untyped(b)



static inline jay_inst *
_jay_CALLA(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_CALLA, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_CALLA(b) _jay_CALLA(b)


static inline void
_jay_CALLA_untyped(jay_builder * b)
{
   jay_CALLA(b);
}
#define jay_CALLA_untyped(b) _jay_CALLA_untyped(b)



static inline jay_inst *
_jay_JMPI(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_JMPI, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_JMPI(b) _jay_JMPI(b)


static inline void
_jay_JMPI_untyped(jay_builder * b)
{
   jay_JMPI(b);
}
#define jay_JMPI_untyped(b) _jay_JMPI_untyped(b)



static inline jay_inst *
_jay_RET(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_RET, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_RET(b) _jay_RET(b)


static inline void
_jay_RET_untyped(jay_builder * b)
{
   jay_RET(b);
}
#define jay_RET_untyped(b) _jay_RET_untyped(b)



static inline jay_inst *
_jay_LOOP_ONCE(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_LOOP_ONCE, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_LOOP_ONCE(b) _jay_LOOP_ONCE(b)


static inline void
_jay_LOOP_ONCE_untyped(jay_builder * b)
{
   jay_LOOP_ONCE(b);
}
#define jay_LOOP_ONCE_untyped(b) _jay_LOOP_ONCE_untyped(b)



static inline jay_inst *
_jay_HALT_TARGET(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_HALT_TARGET, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_HALT_TARGET(b) _jay_HALT_TARGET(b)


static inline void
_jay_HALT_TARGET_untyped(jay_builder * b)
{
   jay_HALT_TARGET(b);
}
#define jay_HALT_TARGET_untyped(b) _jay_HALT_TARGET_untyped(b)



static inline jay_inst *
_jay_LOOP_ONCE_HALT(jay_builder * b)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_LOOP_ONCE_HALT, 0, 0);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_LOOP_ONCE_HALT(b) _jay_LOOP_ONCE_HALT(b)


static inline void
_jay_LOOP_ONCE_HALT_untyped(jay_builder * b)
{
   jay_LOOP_ONCE_HALT(b);
}
#define jay_LOOP_ONCE_HALT_untyped(b) _jay_LOOP_ONCE_HALT_untyped(b)



static inline jay_inst *
_jay_HALT(jay_builder * b, bool predicate_all)
{
   enum jay_type t = JAY_TYPE_UNTYPED;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_HALT, 0, sizeof(jay_halt_info));
   jay_set_halt_predicate_all(inst, predicate_all);

   inst->type = t;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_HALT(b, predicate_all) _jay_HALT(b, predicate_all)


static inline void
_jay_HALT_untyped(jay_builder * b, bool predicate_all)
{
   jay_HALT(b, predicate_all);
}
#define jay_HALT_untyped(b, predicate_all) _jay_HALT_untyped(b, predicate_all)



static inline jay_inst *
_jay_PACK_MLEN(jay_builder * b, jay_def dst, jay_def src0, jay_def src1)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_PACK_MLEN, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_PACK_MLEN(b, dst, src0, src1) _jay_PACK_MLEN(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_PACK_MLEN_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_PACK_MLEN(b, dst, src0, src1);
   return dst;
}
#define jay_PACK_MLEN_u32(b, src0, src1) _jay_PACK_MLEN_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_RELOC(jay_builder * b, jay_def dst, unsigned param, unsigned base)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_RELOC, 0, sizeof(jay_reloc_info));
   jay_set_reloc_param(inst, param);
   jay_set_reloc_base(inst, base);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_RELOC(b, dst, param, base) _jay_RELOC(b, dst, param, base)


static inline jay_def
_jay_RELOC_u32(jay_builder * b, unsigned param, unsigned base)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_RELOC(b, dst, param, base);
   return dst;
}
#define jay_RELOC_u32(b, param, base) _jay_RELOC_u32(b, param, base)
static inline jay_def
_jay_RELOC_u64(jay_builder * b, unsigned param, unsigned base)
{
   jay_def dst = jay_alloc_def(b, GPR, 2);
   jay_RELOC(b, dst, param, base);
   return dst;
}
#define jay_RELOC_u64(b, param, base) _jay_RELOC_u64(b, param, base)



static inline jay_inst *
_jay_PRELOAD(jay_builder * b, jay_def dst, unsigned reg)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_PRELOAD, 0, sizeof(jay_preload_info));
   jay_set_preload_reg(inst, reg);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_PRELOAD(b, dst, reg) _jay_PRELOAD(b, dst, reg)


static inline jay_def
_jay_PRELOAD_u32(jay_builder * b, unsigned reg)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_PRELOAD(b, dst, reg);
   return dst;
}
#define jay_PRELOAD_u32(b, reg) _jay_PRELOAD_u32(b, reg)



static inline jay_inst *
_jay_DESWIZZLE_ODD(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, bool src2_hi)
{
   enum jay_type t = JAY_TYPE_F32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_DESWIZZLE_ODD, 2, sizeof(jay_deswizzle_odd_info));
   jay_set_deswizzle_odd_src2_hi(inst, src2_hi);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_DESWIZZLE_ODD(b, dst, src0, src1, src2_hi) _jay_DESWIZZLE_ODD(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), src2_hi)


static inline jay_def
_jay_DESWIZZLE_ODD_f32(jay_builder * b, jay_def src0, jay_def src1, bool src2_hi)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_DESWIZZLE_ODD(b, dst, src0, src1, src2_hi);
   return dst;
}
#define jay_DESWIZZLE_ODD_f32(b, src0, src1, src2_hi) _jay_DESWIZZLE_ODD_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), src2_hi)



static inline jay_inst *
_jay_DESWIZZLE_EVEN(jay_builder * b, jay_def dst, jay_def src0, bool src_hi)
{
   enum jay_type t = JAY_TYPE_F32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_DESWIZZLE_EVEN, 1, sizeof(jay_deswizzle_even_info));
   jay_set_deswizzle_even_src_hi(inst, src_hi);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_DESWIZZLE_EVEN(b, dst, src0, src_hi) _jay_DESWIZZLE_EVEN(b, dst, JAY_BUILD_SRC(src0), src_hi)


static inline jay_def
_jay_DESWIZZLE_EVEN_f32(jay_builder * b, jay_def src0, bool src_hi)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_DESWIZZLE_EVEN(b, dst, src0, src_hi);
   return dst;
}
#define jay_DESWIZZLE_EVEN_f32(b, src0, src_hi) _jay_DESWIZZLE_EVEN_f32(b, JAY_BUILD_SRC(src0), src_hi)



static inline jay_inst *
_jay_LANE_ID_8(jay_builder * b, jay_def dst, unsigned base)
{
   enum jay_type t = JAY_TYPE_U16;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_LANE_ID_8, 0, sizeof(jay_lane_id_8_info));
   jay_set_lane_id_8_base(inst, base);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_LANE_ID_8(b, dst, base) _jay_LANE_ID_8(b, dst, base)


static inline jay_def
_jay_LANE_ID_8_u16(jay_builder * b, unsigned base)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_LANE_ID_8(b, dst, base);
   return dst;
}
#define jay_LANE_ID_8_u16(b, base) _jay_LANE_ID_8_u16(b, base)



static inline jay_inst *
_jay_ZIP(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, jay_def src2, jay_def src3)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1)) && (jay_is_flag(src2) || jay_is_imm(src2)) && (jay_is_flag(src3) || jay_is_imm(src3))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_ZIP, 4, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;
   inst->src[3] = src3;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_ZIP(b, dst, src0, src1, src2, src3) _jay_ZIP(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2), JAY_BUILD_SRC(src3))


static inline jay_def
_jay_ZIP_u32(jay_builder * b, jay_def src0, jay_def src1, jay_def src2, jay_def src3)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_ZIP(b, dst, src0, src1, src2, src3);
   return dst;
}
#define jay_ZIP_u32(b, src0, src1, src2, src3) _jay_ZIP_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2), JAY_BUILD_SRC(src3))



static inline jay_inst *
_jay_EXTRACT_BYTE_PER_8LANES(jay_builder * b, jay_def dst, jay_def src0, jay_def src1)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_EXTRACT_BYTE_PER_8LANES, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_EXTRACT_BYTE_PER_8LANES(b, dst, src0, src1) _jay_EXTRACT_BYTE_PER_8LANES(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_EXTRACT_BYTE_PER_8LANES_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_EXTRACT_BYTE_PER_8LANES(b, dst, src0, src1);
   return dst;
}
#define jay_EXTRACT_BYTE_PER_8LANES_u32(b, src0, src1) _jay_EXTRACT_BYTE_PER_8LANES_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_SHR_ODD_SUBSPANS_BY_4(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = JAY_TYPE_U16;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SHR_ODD_SUBSPANS_BY_4, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SHR_ODD_SUBSPANS_BY_4(b, dst, src0) _jay_SHR_ODD_SUBSPANS_BY_4(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_SHR_ODD_SUBSPANS_BY_4_u16(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_SHR_ODD_SUBSPANS_BY_4(b, dst, src0);
   return dst;
}
#define jay_SHR_ODD_SUBSPANS_BY_4_u16(b, src0) _jay_SHR_ODD_SUBSPANS_BY_4_u16(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_AND_U32_U16(jay_builder * b, jay_def dst, jay_def src0, jay_def src1)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_AND_U32_U16, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_AND_U32_U16(b, dst, src0, src1) _jay_AND_U32_U16(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_AND_U32_U16_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AND_U32_U16(b, dst, src0, src1);
   return dst;
}
#define jay_AND_U32_U16_u32(b, src0, src1) _jay_AND_U32_U16_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_AND_SN_S32(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, unsigned n)
{
   enum jay_type t = JAY_TYPE_S32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_AND_SN_S32, 2, sizeof(jay_and_sN_s32_info));
   jay_set_and_sN_s32_n(inst, n);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_AND_SN_S32(b, dst, src0, src1, n) _jay_AND_SN_S32(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), n)


static inline jay_def
_jay_AND_SN_S32_s32(jay_builder * b, jay_def src0, jay_def src1, unsigned n)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_AND_SN_S32(b, dst, src0, src1, n);
   return dst;
}
#define jay_AND_SN_S32_s32(b, src0, src1, n) _jay_AND_SN_S32_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), n)



static inline jay_inst *
_jay_EXPAND_QUAD(jay_builder * b, jay_def dst, jay_def src0, jay_def src1)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_EXPAND_QUAD, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_EXPAND_QUAD(b, dst, src0, src1) _jay_EXPAND_QUAD(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_EXPAND_QUAD_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_EXPAND_QUAD(b, dst, src0, src1);
   return dst;
}
#define jay_EXPAND_QUAD_u32(b, src0, src1) _jay_EXPAND_QUAD_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_OFFSET_PACKED_PIXEL_COORDS(jay_builder * b, jay_def dst, jay_def src0, jay_def src1)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_OFFSET_PACKED_PIXEL_COORDS, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_OFFSET_PACKED_PIXEL_COORDS(b, dst, src0, src1) _jay_OFFSET_PACKED_PIXEL_COORDS(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_OFFSET_PACKED_PIXEL_COORDS_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_OFFSET_PACKED_PIXEL_COORDS(b, dst, src0, src1);
   return dst;
}
#define jay_OFFSET_PACKED_PIXEL_COORDS_u32(b, src0, src1) _jay_OFFSET_PACKED_PIXEL_COORDS_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_COARSE_PIXEL_CORNERS(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_COARSE_PIXEL_CORNERS, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_COARSE_PIXEL_CORNERS(b, dst, src0) _jay_COARSE_PIXEL_CORNERS(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_COARSE_PIXEL_CORNERS_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_COARSE_PIXEL_CORNERS(b, dst, src0);
   return dst;
}
#define jay_COARSE_PIXEL_CORNERS_u32(b, src0) _jay_COARSE_PIXEL_CORNERS_u32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_EXTRACT_SUBSPAN_INFO(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, uint16_t mask)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0)) && (jay_is_flag(src1) || jay_is_imm(src1))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_EXTRACT_SUBSPAN_INFO, 2, sizeof(jay_extract_subspan_info_info));
   jay_set_extract_subspan_info_mask(inst, mask);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_EXTRACT_SUBSPAN_INFO(b, dst, src0, src1, mask) _jay_EXTRACT_SUBSPAN_INFO(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), mask)


static inline jay_def
_jay_EXTRACT_SUBSPAN_INFO_u32(jay_builder * b, jay_def src0, jay_def src1, uint16_t mask)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_EXTRACT_SUBSPAN_INFO(b, dst, src0, src1, mask);
   return dst;
}
#define jay_EXTRACT_SUBSPAN_INFO_u32(b, src0, src1, mask) _jay_EXTRACT_SUBSPAN_INFO_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), mask)



static inline jay_inst *
_jay_PHI_SRC(jay_builder * b, enum jay_type t, jay_def src0, uint32_t index)
{
   type_assert(PHI_SRC, 0
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_PHI_SRC, 1, sizeof(jay_phi_src_info));
   jay_set_phi_src_index(inst, index);

   inst->type = t;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_PHI_SRC(b, t, src0, index) _jay_PHI_SRC(b, t, JAY_BUILD_SRC(src0), index)


static inline void
_jay_PHI_SRC_u1(jay_builder * b, jay_def src0, uint32_t index)
{
   jay_PHI_SRC(b, JAY_TYPE_U1, src0, index);
}
#define jay_PHI_SRC_u1(b, src0, index) _jay_PHI_SRC_u1(b, JAY_BUILD_SRC(src0), index)
static inline void
_jay_PHI_SRC_u16(jay_builder * b, jay_def src0, uint32_t index)
{
   jay_PHI_SRC(b, JAY_TYPE_U16, src0, index);
}
#define jay_PHI_SRC_u16(b, src0, index) _jay_PHI_SRC_u16(b, JAY_BUILD_SRC(src0), index)
static inline void
_jay_PHI_SRC_u32(jay_builder * b, jay_def src0, uint32_t index)
{
   jay_PHI_SRC(b, JAY_TYPE_U32, src0, index);
}
#define jay_PHI_SRC_u32(b, src0, index) _jay_PHI_SRC_u32(b, JAY_BUILD_SRC(src0), index)



static inline jay_inst *
_jay_PHI_DST(jay_builder * b, enum jay_type t, jay_def dst)
{
   type_assert(PHI_DST, 0
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_PHI_DST, 0, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_PHI_DST(b, t, dst) _jay_PHI_DST(b, t, dst)


static inline jay_def
_jay_PHI_DST_u1(jay_builder * b)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_PHI_DST(b, JAY_TYPE_U1, dst);
   return dst;
}
#define jay_PHI_DST_u1(b) _jay_PHI_DST_u1(b)
static inline jay_def
_jay_PHI_DST_u16(jay_builder * b)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_PHI_DST(b, JAY_TYPE_U16, dst);
   return dst;
}
#define jay_PHI_DST_u16(b) _jay_PHI_DST_u16(b)
static inline jay_def
_jay_PHI_DST_u32(jay_builder * b)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_PHI_DST(b, JAY_TYPE_U32, dst);
   return dst;
}
#define jay_PHI_DST_u32(b) _jay_PHI_DST_u32(b)



static inline jay_inst *
_jay_UNIT_TEST(jay_builder * b, jay_def src0)
{
   enum jay_type t = JAY_TYPE_U32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_UNIT_TEST, 1, 0);

   inst->type = t;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_UNIT_TEST(b, src0) _jay_UNIT_TEST(b, JAY_BUILD_SRC(src0))


static inline void
_jay_UNIT_TEST_u32(jay_builder * b, jay_def src0)
{
   jay_UNIT_TEST(b, src0);
}
#define jay_UNIT_TEST_u32(b, src0) _jay_UNIT_TEST_u32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_UNDEF(jay_builder * b, jay_def dst)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_UNDEF, 0, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_UNDEF(b, dst) _jay_UNDEF(b, dst)


static inline jay_def
_jay_UNDEF_u1(jay_builder * b)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_UNDEF(b, dst);
   return dst;
}
#define jay_UNDEF_u1(b) _jay_UNDEF_u1(b)
static inline jay_def
_jay_UNDEF_u32(jay_builder * b)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_UNDEF(b, dst);
   return dst;
}
#define jay_UNDEF_u32(b) _jay_UNDEF_u32(b)



static inline jay_inst *
_jay_NOT(jay_builder * b, jay_def dst, jay_def src0)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_NOT, 1, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_NOT(b, dst, src0) _jay_NOT(b, dst, JAY_BUILD_SRC(src0))


static inline jay_def
_jay_NOT_u1(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_NOT(b, dst, src0);
   return dst;
}
#define jay_NOT_u1(b, src0) _jay_NOT_u1(b, JAY_BUILD_SRC(src0))
static inline jay_def
_jay_NOT_u32(jay_builder * b, jay_def src0)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_NOT(b, dst, src0);
   return dst;
}
#define jay_NOT_u32(b, src0) _jay_NOT_u32(b, JAY_BUILD_SRC(src0))



static inline jay_inst *
_jay_MOV_IMM64(jay_builder * b, jay_def dst, uint64_t imm)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MOV_IMM64, 0, sizeof(jay_mov_imm64_info));
   jay_set_mov_imm64_imm(inst, imm);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MOV_IMM64(b, dst, imm) _jay_MOV_IMM64(b, dst, imm)


static inline jay_def
_jay_MOV_IMM64_u64(jay_builder * b, uint64_t imm)
{
   jay_def dst = jay_alloc_def(b, GPR, 2);
   jay_MOV_IMM64(b, dst, imm);
   return dst;
}
#define jay_MOV_IMM64_u64(b, imm) _jay_MOV_IMM64_u64(b, imm)



static inline jay_inst *
_jay_SHUFFLE(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(SHUFFLE, 0
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_U8
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SHUFFLE, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SHUFFLE(b, t, dst, src0, src1) _jay_SHUFFLE(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_SHUFFLE_u1(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHUFFLE(b, JAY_TYPE_U1, dst, src0, src1);
   return dst;
}
#define jay_SHUFFLE_u1(b, src0, src1) _jay_SHUFFLE_u1(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHUFFLE_u8(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHUFFLE(b, JAY_TYPE_U8, dst, src0, src1);
   return dst;
}
#define jay_SHUFFLE_u8(b, src0, src1) _jay_SHUFFLE_u8(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHUFFLE_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHUFFLE(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_SHUFFLE_u16(b, src0, src1) _jay_SHUFFLE_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_SHUFFLE_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_SHUFFLE(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_SHUFFLE_u32(b, src0, src1) _jay_SHUFFLE_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_MOV_INDIRECT(jay_builder * b, enum jay_type t, jay_def dst, jay_def src0, jay_def src1)
{
   type_assert(MOV_INDIRECT, 0
    || t == JAY_TYPE_U8
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_MOV_INDIRECT, 2, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_MOV_INDIRECT(b, t, dst, src0, src1) _jay_MOV_INDIRECT(b, t, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline jay_def
_jay_MOV_INDIRECT_u8(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MOV_INDIRECT(b, JAY_TYPE_U8, dst, src0, src1);
   return dst;
}
#define jay_MOV_INDIRECT_u8(b, src0, src1) _jay_MOV_INDIRECT_u8(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MOV_INDIRECT_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MOV_INDIRECT(b, JAY_TYPE_U16, dst, src0, src1);
   return dst;
}
#define jay_MOV_INDIRECT_u16(b, src0, src1) _jay_MOV_INDIRECT_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline jay_def
_jay_MOV_INDIRECT_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0) && jay_is_uniform(src1)) ? UGPR : GPR, 1);
   jay_MOV_INDIRECT(b, JAY_TYPE_U32, dst, src0, src1);
   return dst;
}
#define jay_MOV_INDIRECT_u32(b, src0, src1) _jay_MOV_INDIRECT_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_BROADCAST_IMM(jay_builder * b, jay_def dst, jay_def src0, unsigned lane)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_BROADCAST_IMM, 1, sizeof(jay_broadcast_imm_info));
   jay_set_broadcast_imm_lane(inst, lane);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_BROADCAST_IMM(b, dst, src0, lane) _jay_BROADCAST_IMM(b, dst, JAY_BUILD_SRC(src0), lane)


static inline jay_def
_jay_BROADCAST_IMM_u1(jay_builder * b, jay_def src0, unsigned lane)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_BROADCAST_IMM(b, dst, src0, lane);
   return dst;
}
#define jay_BROADCAST_IMM_u1(b, src0, lane) _jay_BROADCAST_IMM_u1(b, JAY_BUILD_SRC(src0), lane)
static inline jay_def
_jay_BROADCAST_IMM_u32(jay_builder * b, jay_def src0, unsigned lane)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_BROADCAST_IMM(b, dst, src0, lane);
   return dst;
}
#define jay_BROADCAST_IMM_u32(b, src0, lane) _jay_BROADCAST_IMM_u32(b, JAY_BUILD_SRC(src0), lane)



static inline jay_inst *
_jay_DPAS(jay_builder * b, jay_def dst, jay_def src0, jay_def src1, jay_def src2, uint8_t sdepth, uint8_t rcount, enum jay_type acc_type, enum jay_type src_type)
{
   enum jay_type t = JAY_TYPE_U32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_DPAS, 3, sizeof(jay_dpas_info));
   jay_set_dpas_sdepth(inst, sdepth);
   jay_set_dpas_rcount(inst, rcount);
   jay_set_dpas_acc_type(inst, acc_type);
   jay_set_dpas_src_type(inst, src_type);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;
   inst->src[1] = src1;
   inst->src[2] = src2;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_DPAS(b, dst, src0, src1, src2, sdepth, rcount, acc_type, src_type) _jay_DPAS(b, dst, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1), JAY_BUILD_SRC(src2), sdepth, rcount, acc_type, src_type)



static inline jay_inst *
_jay_SLICE_REPACK(jay_builder * b, jay_def dst, jay_def src0, uint8_t factor_log2, bool unpack, uint8_t index)
{
   enum jay_type t = JAY_TYPE_U32;

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SLICE_REPACK, 1, sizeof(jay_slice_repack_info));
   jay_set_slice_repack_factor_log2(inst, factor_log2);
   jay_set_slice_repack_unpack(inst, unpack);
   jay_set_slice_repack_index(inst, index);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SLICE_REPACK(b, dst, src0, factor_log2, unpack, index) _jay_SLICE_REPACK(b, dst, JAY_BUILD_SRC(src0), factor_log2, unpack, index)



static inline jay_inst *
_jay_SEL_ACTIVE(jay_builder * b, jay_def dst, jay_def src0, uint64_t value)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst)) && (jay_is_flag(src0) || jay_is_imm(src0))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_SEL_ACTIVE, 1, sizeof(jay_sel_active_info));
   jay_set_sel_active_value(inst, value);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;
   inst->src[0] = src0;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_SEL_ACTIVE(b, dst, src0, value) _jay_SEL_ACTIVE(b, dst, JAY_BUILD_SRC(src0), value)


static inline jay_def
_jay_SEL_ACTIVE_u32(jay_builder * b, jay_def src0, uint64_t value)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 1);
   jay_SEL_ACTIVE(b, dst, src0, value);
   return dst;
}
#define jay_SEL_ACTIVE_u32(b, src0, value) _jay_SEL_ACTIVE_u32(b, JAY_BUILD_SRC(src0), value)
static inline jay_def
_jay_SEL_ACTIVE_u64(jay_builder * b, jay_def src0, uint64_t value)
{
   jay_def dst = jay_alloc_def(b, (jay_is_uniform(src0)) ? UGPR : GPR, 2);
   jay_SEL_ACTIVE(b, dst, src0, value);
   return dst;
}
#define jay_SEL_ACTIVE_u64(b, src0, value) _jay_SEL_ACTIVE_u64(b, JAY_BUILD_SRC(src0), value)



static inline jay_inst *
_jay_DEMOTE(jay_builder * b, enum jay_type t, jay_def src0, jay_def src1)
{
   type_assert(DEMOTE, 0
    || t == JAY_TYPE_U1
    || t == JAY_TYPE_U16
    || t == JAY_TYPE_U32
    || t == JAY_TYPE_U64
    || t == JAY_TYPE_S16
    || t == JAY_TYPE_S32
    || t == JAY_TYPE_S64
    || t == JAY_TYPE_F16
    || t == JAY_TYPE_F32
    || t == JAY_TYPE_F64
   );

   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_DEMOTE, 2, 0);

   inst->type = t;
   inst->src[0] = src0;
   inst->src[1] = src1;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_DEMOTE(b, t, src0, src1) _jay_DEMOTE(b, t, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))


static inline void
_jay_DEMOTE_u1(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_U1, src0, src1);
}
#define jay_DEMOTE_u1(b, src0, src1) _jay_DEMOTE_u1(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_u16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_U16, src0, src1);
}
#define jay_DEMOTE_u16(b, src0, src1) _jay_DEMOTE_u16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_u32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_U32, src0, src1);
}
#define jay_DEMOTE_u32(b, src0, src1) _jay_DEMOTE_u32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_u64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_U64, src0, src1);
}
#define jay_DEMOTE_u64(b, src0, src1) _jay_DEMOTE_u64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_s16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_S16, src0, src1);
}
#define jay_DEMOTE_s16(b, src0, src1) _jay_DEMOTE_s16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_s32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_S32, src0, src1);
}
#define jay_DEMOTE_s32(b, src0, src1) _jay_DEMOTE_s32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_s64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_S64, src0, src1);
}
#define jay_DEMOTE_s64(b, src0, src1) _jay_DEMOTE_s64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_f16(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_F16, src0, src1);
}
#define jay_DEMOTE_f16(b, src0, src1) _jay_DEMOTE_f16(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_f32(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_F32, src0, src1);
}
#define jay_DEMOTE_f32(b, src0, src1) _jay_DEMOTE_f32(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))
static inline void
_jay_DEMOTE_f64(jay_builder * b, jay_def src0, jay_def src1)
{
   jay_DEMOTE(b, JAY_TYPE_F64, src0, src1);
}
#define jay_DEMOTE_f64(b, src0, src1) _jay_DEMOTE_f64(b, JAY_BUILD_SRC(src0), JAY_BUILD_SRC(src1))



static inline jay_inst *
_jay_IS_HELPER(jay_builder * b, jay_def dst)
{
   enum jay_type t = jay_num_values(dst) == 2 ? JAY_TYPE_U64 :
                     (jay_is_flag(dst) || jay_is_imm(dst))
                     ? JAY_TYPE_U1 : JAY_TYPE_U32;
   jay_inst *inst = jay_alloc_inst(b, JAY_OPCODE_IS_HELPER, 0, 0);

   inst->type = t;
   inst->dst = dst;
   inst->uniform = (jay_is_uniform(dst) && !jay_is_null(dst));
   inst->uniform |= dst.file == FLAG;

   jay_builder_insert(b, inst);
   return inst;
}

#define jay_IS_HELPER(b, dst) _jay_IS_HELPER(b, dst)


static inline jay_def
_jay_IS_HELPER_u1(jay_builder * b)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_IS_HELPER(b, dst);
   return dst;
}
#define jay_IS_HELPER_u1(b) _jay_IS_HELPER_u1(b)
static inline jay_def
_jay_IS_HELPER_u32(jay_builder * b)
{
   jay_def dst = jay_alloc_def(b, GPR, 1);
   jay_IS_HELPER(b, dst);
   return dst;
}
#define jay_IS_HELPER_u32(b) _jay_IS_HELPER_u32(b)



#undef type_assert
