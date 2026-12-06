#include "jay_private.h"
#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 72
 * transforms:
 *    ('inot', ('ixor(is_used_once)', ('inot', 'a'), 'b')) => ('ixor', 'a', 'b')
 *    ('inot', ('ixor(is_used_once)', 'a', 'b')) => ('ixor', ('inot', 'a'), 'b')
 *    ('inot', ('iand(is_used_once)', ('inot', 'a@16'), 'b')) => ('ior', 'a', ('inot', 'b'))
 *    ('inot', ('ior(is_used_once)', ('inot', 'a@16'), 'b')) => ('iand', 'a', ('inot', 'b'))
 *    ('inot', ('iand(is_used_once)', 'a@16', 'b')) => ('ior', ('inot', 'a'), ('inot', 'b'))
 *    ('inot', ('ior(is_used_once)', 'a@16', 'b')) => ('iand', ('inot', 'a'), ('inot', 'b'))
 *    ('inot', ('iand(is_used_once)', ('inot', 'a@32'), 'b')) => ('ior', 'a', ('inot', 'b'))
 *    ('inot', ('ior(is_used_once)', ('inot', 'a@32'), 'b')) => ('iand', 'a', ('inot', 'b'))
 *    ('inot', ('iand(is_used_once)', 'a@32', 'b')) => ('ior', ('inot', 'a'), ('inot', 'b'))
 *    ('inot', ('ior(is_used_once)', 'a@32', 'b')) => ('iand', ('inot', 'a'), ('inot', 'b'))
 *    ('inot', ('iand(is_used_once)', ('inot', 'a@64'), 'b')) => ('ior', 'a', ('inot', 'b'))
 *    ('inot', ('ior(is_used_once)', ('inot', 'a@64'), 'b')) => ('iand', 'a', ('inot', 'b'))
 *    ('inot', ('iand(is_used_once)', 'a@64', 'b')) => ('ior', ('inot', 'a'), ('inot', 'b'))
 *    ('inot', ('ior(is_used_once)', 'a@64', 'b')) => ('iand', ('inot', 'a'), ('inot', 'b'))
 *    ('fsign', 'a') => ('bcsel', ('!flt', 0, 'a'), 1.0, ('bcsel', ('!flt', 'a', 0), -1.0, 0.0))
 *    ('fceil', 'a') => ('fneg', ('ffloor', ('fneg', 'a')))
 *    ('u2f32', ('extract_u8', 'a', 0)) => ('u2f32', ('u2u8', 'a'))
 *    ('u2f32', ('extract_u16', 'a', 0)) => ('u2f32', ('u2u16', 'a'))
 *    ('i2f32', ('extract_i8', 'a', 0)) => ('i2f32', ('u2u8', 'a'))
 *    ('i2f32', ('extract_i16', 'a', 0)) => ('i2f32', ('u2u16', 'a'))
 *    ('i2f32', ('extract_u8', 'a@16', 0)) => ('u2f32', ('u2u8', 'a'))
 *    ('i2f32', ('extract_u8', 'a@32', 0)) => ('u2f32', ('u2u8', 'a'))
 *    ('i2f32', ('extract_u16', 'a@32', 0)) => ('u2f32', ('u2u16', 'a'))
 *    ('iadd', ('ishl', 'a@32', 1), ('iand', 'b@32', -8589934591)) => ('bfi', 8589934590, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 2), ('iand', 'b@32', -17179869181)) => ('bfi', 17179869180, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 3), ('iand', 'b@32', -34359738361)) => ('bfi', 34359738360, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 4), ('iand', 'b@32', -68719476721)) => ('bfi', 68719476720, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 5), ('iand', 'b@32', -137438953441)) => ('bfi', 137438953440, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 6), ('iand', 'b@32', -274877906881)) => ('bfi', 274877906880, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 7), ('iand', 'b@32', -549755813761)) => ('bfi', 549755813760, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 8), ('iand', 'b@32', -1099511627521)) => ('bfi', 1099511627520, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 9), ('iand', 'b@32', -2199023255041)) => ('bfi', 2199023255040, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 10), ('iand', 'b@32', -4398046510081)) => ('bfi', 4398046510080, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 11), ('iand', 'b@32', -8796093020161)) => ('bfi', 8796093020160, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 12), ('iand', 'b@32', -17592186040321)) => ('bfi', 17592186040320, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 13), ('iand', 'b@32', -35184372080641)) => ('bfi', 35184372080640, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 14), ('iand', 'b@32', -70368744161281)) => ('bfi', 70368744161280, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 15), ('iand', 'b@32', -140737488322561)) => ('bfi', 140737488322560, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 16), ('iand', 'b@32', -281474976645121)) => ('bfi', 281474976645120, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 17), ('iand', 'b@32', -562949953290241)) => ('bfi', 562949953290240, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 18), ('iand', 'b@32', -1125899906580481)) => ('bfi', 1125899906580480, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 19), ('iand', 'b@32', -2251799813160961)) => ('bfi', 2251799813160960, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 20), ('iand', 'b@32', -4503599626321921)) => ('bfi', 4503599626321920, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 21), ('iand', 'b@32', -9007199252643841)) => ('bfi', 9007199252643840, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 22), ('iand', 'b@32', -18014398505287681)) => ('bfi', 18014398505287680, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 23), ('iand', 'b@32', -36028797010575361)) => ('bfi', 36028797010575360, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 24), ('iand', 'b@32', -72057594021150721)) => ('bfi', 72057594021150720, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 25), ('iand', 'b@32', -144115188042301441)) => ('bfi', 144115188042301440, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 26), ('iand', 'b@32', -288230376084602881)) => ('bfi', 288230376084602880, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 27), ('iand', 'b@32', -576460752169205761)) => ('bfi', 576460752169205760, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 28), ('iand', 'b@32', -1152921504338411521)) => ('bfi', 1152921504338411520, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 29), ('iand', 'b@32', -2305843008676823041)) => ('bfi', 2305843008676823040, 'a', 'b')
 *    ('iadd', ('ishl', 'a@32', 30), ('iand', 'b@32', -4611686017353646081)) => ('bfi', 4611686017353646080, 'a', 'b')
 *    ('iadd', ('imul_32x16(is_only_used_by_iadd)', 'a', 'b'), 'c') => ('imad_32x16_intel', 'a', 'b', 'c')
 *    ('iadd', ('umul_32x16(is_only_used_by_iadd)', 'a', 'b'), 'c') => ('umad_32x16_intel', 'a', 'b', 'c')
 *    ('iadd', ('imul(is_used_once)', 'a@32', '#b'), 'c') => ('umad_32x16_intel', 'a', ('iand', 'b', 65535), ('umad_32x16_intel', ('iand', 'b', 4294901760), 'a', 'c'))
 *    ('imul', 'a@32', '#b') => ('umad_32x16_intel', 'a', ('iand', 'b', 65535), ('umul_32x16', ('iand', 'b', 4294901760), 'a'))
 *    ('imul', 'a@32', 'b') => ('umad_32x16_intel', 'a', 'b', ('umul_32x16', ('iand', 'b', 4294901760), 'a'))
 *    ('pack_half_2x16_split', 'a', 'b') => ('pack_32_2x16_split', ('f2f16', 'a'), ('f2f16', 'b'))
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 2), 'c') => ('imad_32x16_intel', 'b', 4, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 3), 'c') => ('imad_32x16_intel', 'b', 8, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 4), 'c') => ('imad_32x16_intel', 'b', 16, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 5), 'c') => ('imad_32x16_intel', 'b', 32, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 6), 'c') => ('imad_32x16_intel', 'b', 64, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 7), 'c') => ('imad_32x16_intel', 'b', 128, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 8), 'c') => ('imad_32x16_intel', 'b', 256, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 9), 'c') => ('imad_32x16_intel', 'b', 512, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 10), 'c') => ('imad_32x16_intel', 'b', 1024, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 11), 'c') => ('imad_32x16_intel', 'b', 2048, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 12), 'c') => ('imad_32x16_intel', 'b', 4096, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 13), 'c') => ('imad_32x16_intel', 'b', 8192, 'c')
 *    ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 13), 'c') => ('umad_32x16_intel', 'b', 32768, 'c')
 */


static const nir_search_value_union jay_nir_lower_fsign_values[] = {
   /* ('inot', ('ixor(is_used_once)', ('inot', 'a'), 'b')) => ('ixor', 'a', 'b') */
   { .variable = {
      { nir_search_value_variable, -2 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 0 },
      -1,
   } },
   { .variable = {
      { nir_search_value_variable, -2 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ixor,
      0, 1,
      { 1, 2 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 3 },
      -1,
   } },

   /* replace0_0 -> 0 in the cache */
   /* replace0_1 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ixor,
      0, 1,
      { 0, 2 },
      -1,
   } },

   /* ('inot', ('ixor(is_used_once)', 'a', 'b')) => ('ixor', ('inot', 'a'), 'b') */
   /* search1_0_0 -> 0 in the cache */
   /* search1_0_1 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ixor,
      0, 1,
      { 0, 2 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 6 },
      -1,
   } },

   /* replace1_0_0 -> 0 in the cache */
   /* replace1_0 -> 1 in the cache */
   /* replace1_1 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ixor,
      0, 1,
      { 1, 2 },
      -1,
   } },

   /* ('inot', ('iand(is_used_once)', ('inot', 'a@16'), 'b')) => ('ior', 'a', ('inot', 'b')) */
   { .variable = {
      { nir_search_value_variable, 16 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 9 },
      -1,
   } },
   { .variable = {
      { nir_search_value_variable, 16 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 10, 11 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 12 },
      -1,
   } },

   /* replace2_0 -> 9 in the cache */
   /* replace2_1_0 -> 11 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 11 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 9, 14 },
      -1,
   } },

   /* ('inot', ('ior(is_used_once)', ('inot', 'a@16'), 'b')) => ('iand', 'a', ('inot', 'b')) */
   /* search3_0_0_0 -> 9 in the cache */
   /* search3_0_0 -> 10 in the cache */
   /* search3_0_1 -> 11 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 10, 11 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 16 },
      -1,
   } },

   /* replace3_0 -> 9 in the cache */
   /* replace3_1_0 -> 11 in the cache */
   /* replace3_1 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 9, 14 },
      -1,
   } },

   /* ('inot', ('iand(is_used_once)', 'a@16', 'b')) => ('ior', ('inot', 'a'), ('inot', 'b')) */
   /* search4_0_0 -> 9 in the cache */
   /* search4_0_1 -> 11 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 9, 11 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 19 },
      -1,
   } },

   /* replace4_0_0 -> 9 in the cache */
   /* replace4_0 -> 10 in the cache */
   /* replace4_1_0 -> 11 in the cache */
   /* replace4_1 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 10, 14 },
      -1,
   } },

   /* ('inot', ('ior(is_used_once)', 'a@16', 'b')) => ('iand', ('inot', 'a'), ('inot', 'b')) */
   /* search5_0_0 -> 9 in the cache */
   /* search5_0_1 -> 11 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 9, 11 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 22 },
      -1,
   } },

   /* replace5_0_0 -> 9 in the cache */
   /* replace5_0 -> 10 in the cache */
   /* replace5_1_0 -> 11 in the cache */
   /* replace5_1 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 10, 14 },
      -1,
   } },

   /* ('inot', ('iand(is_used_once)', ('inot', 'a@32'), 'b')) => ('ior', 'a', ('inot', 'b')) */
   { .variable = {
      { nir_search_value_variable, 32 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 25 },
      -1,
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 26, 27 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 28 },
      -1,
   } },

   /* replace6_0 -> 25 in the cache */
   /* replace6_1_0 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 27 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 25, 30 },
      -1,
   } },

   /* ('inot', ('ior(is_used_once)', ('inot', 'a@32'), 'b')) => ('iand', 'a', ('inot', 'b')) */
   /* search7_0_0_0 -> 25 in the cache */
   /* search7_0_0 -> 26 in the cache */
   /* search7_0_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 26, 27 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 32 },
      -1,
   } },

   /* replace7_0 -> 25 in the cache */
   /* replace7_1_0 -> 27 in the cache */
   /* replace7_1 -> 30 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 25, 30 },
      -1,
   } },

   /* ('inot', ('iand(is_used_once)', 'a@32', 'b')) => ('ior', ('inot', 'a'), ('inot', 'b')) */
   /* search8_0_0 -> 25 in the cache */
   /* search8_0_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 25, 27 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 35 },
      -1,
   } },

   /* replace8_0_0 -> 25 in the cache */
   /* replace8_0 -> 26 in the cache */
   /* replace8_1_0 -> 27 in the cache */
   /* replace8_1 -> 30 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 26, 30 },
      -1,
   } },

   /* ('inot', ('ior(is_used_once)', 'a@32', 'b')) => ('iand', ('inot', 'a'), ('inot', 'b')) */
   /* search9_0_0 -> 25 in the cache */
   /* search9_0_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 25, 27 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 38 },
      -1,
   } },

   /* replace9_0_0 -> 25 in the cache */
   /* replace9_0 -> 26 in the cache */
   /* replace9_1_0 -> 27 in the cache */
   /* replace9_1 -> 30 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 26, 30 },
      -1,
   } },

   /* ('inot', ('iand(is_used_once)', ('inot', 'a@64'), 'b')) => ('ior', 'a', ('inot', 'b')) */
   { .variable = {
      { nir_search_value_variable, 64 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 41 },
      -1,
   } },
   { .variable = {
      { nir_search_value_variable, 64 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 42, 43 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 44 },
      -1,
   } },

   /* replace10_0 -> 41 in the cache */
   /* replace10_1_0 -> 43 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 43 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 41, 46 },
      -1,
   } },

   /* ('inot', ('ior(is_used_once)', ('inot', 'a@64'), 'b')) => ('iand', 'a', ('inot', 'b')) */
   /* search11_0_0_0 -> 41 in the cache */
   /* search11_0_0 -> 42 in the cache */
   /* search11_0_1 -> 43 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 42, 43 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 48 },
      -1,
   } },

   /* replace11_0 -> 41 in the cache */
   /* replace11_1_0 -> 43 in the cache */
   /* replace11_1 -> 46 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 41, 46 },
      -1,
   } },

   /* ('inot', ('iand(is_used_once)', 'a@64', 'b')) => ('ior', ('inot', 'a'), ('inot', 'b')) */
   /* search12_0_0 -> 41 in the cache */
   /* search12_0_1 -> 43 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 41, 43 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 51 },
      -1,
   } },

   /* replace12_0_0 -> 41 in the cache */
   /* replace12_0 -> 42 in the cache */
   /* replace12_1_0 -> 43 in the cache */
   /* replace12_1 -> 46 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 42, 46 },
      -1,
   } },

   /* ('inot', ('ior(is_used_once)', 'a@64', 'b')) => ('iand', ('inot', 'a'), ('inot', 'b')) */
   /* search13_0_0 -> 41 in the cache */
   /* search13_0_1 -> 43 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 1,
      { 41, 43 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 1,
      { 54 },
      -1,
   } },

   /* replace13_0_0 -> 41 in the cache */
   /* replace13_0 -> 42 in the cache */
   /* replace13_1_0 -> 43 in the cache */
   /* replace13_1 -> 46 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      0, 1,
      { 42, 46 },
      -1,
   } },

   /* ('fsign', 'a') => ('bcsel', ('!flt', 0, 'a'), 1.0, ('bcsel', ('!flt', 'a', 0), -1.0, 0.0)) */
   { .variable = {
      { nir_search_value_variable, -1 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsign,
      -1, 0,
      { 57 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_int, { 0x0ull /* 0 */ },
   } },
   /* replace14_0_1 -> 57 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_exact,
      false,
      -1,
      nir_op_flt,
      -1, 0,
      { 59, 57 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x3ff0000000000000ull /* 1.0 */ },
   } },
   /* replace14_2_0_0 -> 57 in the cache */
   /* replace14_2_0_1 -> 59 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_exact,
      true,
      -1,
      nir_op_flt,
      -1, 0,
      { 57, 59 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0xbff0000000000000ull /* -1.0 */ },
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x0ull /* 0.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 62, 63, 64 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 60, 61, 65 },
      -1,
   } },

   /* ('fceil', 'a') => ('fneg', ('ffloor', ('fneg', 'a'))) */
   /* search15_0 -> 57 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fceil,
      -1, 0,
      { 57 },
      -1,
   } },

   /* replace15_0_0_0 -> 57 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 57 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ffloor,
      -1, 0,
      { 68 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 69 },
      -1,
   } },

   /* ('u2f32', ('extract_u8', 'a', 0)) => ('u2f32', ('u2u8', 'a')) */
   /* search16_0_0 -> 57 in the cache */
   /* search16_0_1 -> 59 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_extract_u8,
      -1, 0,
      { 57, 59 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2f32,
      -1, 0,
      { 71 },
      -1,
   } },

   /* replace16_0_0 -> 57 in the cache */
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2u8,
      -1, 0,
      { 57 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2f32,
      -1, 0,
      { 73 },
      -1,
   } },

   /* ('u2f32', ('extract_u16', 'a', 0)) => ('u2f32', ('u2u16', 'a')) */
   /* search17_0_0 -> 57 in the cache */
   /* search17_0_1 -> 59 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_extract_u16,
      -1, 0,
      { 57, 59 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2f32,
      -1, 0,
      { 75 },
      -1,
   } },

   /* replace17_0_0 -> 57 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2u16,
      -1, 0,
      { 57 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2f32,
      -1, 0,
      { 77 },
      -1,
   } },

   /* ('i2f32', ('extract_i8', 'a', 0)) => ('i2f32', ('u2u8', 'a')) */
   /* search18_0_0 -> 57 in the cache */
   /* search18_0_1 -> 59 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_extract_i8,
      -1, 0,
      { 57, 59 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_i2f32,
      -1, 0,
      { 79 },
      -1,
   } },

   /* replace18_0_0 -> 57 in the cache */
   /* replace18_0 -> 73 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_i2f32,
      -1, 0,
      { 73 },
      -1,
   } },

   /* ('i2f32', ('extract_i16', 'a', 0)) => ('i2f32', ('u2u16', 'a')) */
   /* search19_0_0 -> 57 in the cache */
   /* search19_0_1 -> 59 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_extract_i16,
      -1, 0,
      { 57, 59 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_i2f32,
      -1, 0,
      { 82 },
      -1,
   } },

   /* replace19_0_0 -> 57 in the cache */
   /* replace19_0 -> 77 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_i2f32,
      -1, 0,
      { 77 },
      -1,
   } },

   /* ('i2f32', ('extract_u8', 'a@16', 0)) => ('u2f32', ('u2u8', 'a')) */
   /* search20_0_0 -> 9 in the cache */
   { .constant = {
      { nir_search_value_constant, 16 },
      nir_type_int, { 0x0ull /* 0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_extract_u8,
      -1, 0,
      { 9, 85 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_i2f32,
      -1, 0,
      { 86 },
      -1,
   } },

   /* replace20_0_0 -> 9 in the cache */
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2u8,
      -1, 0,
      { 9 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2f32,
      -1, 0,
      { 88 },
      -1,
   } },

   /* ('i2f32', ('extract_u8', 'a@32', 0)) => ('u2f32', ('u2u8', 'a')) */
   /* search21_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x0ull /* 0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_extract_u8,
      -1, 0,
      { 25, 90 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_i2f32,
      -1, 0,
      { 91 },
      -1,
   } },

   /* replace21_0_0 -> 25 in the cache */
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2u8,
      -1, 0,
      { 25 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2f32,
      -1, 0,
      { 93 },
      -1,
   } },

   /* ('i2f32', ('extract_u16', 'a@32', 0)) => ('u2f32', ('u2u16', 'a')) */
   /* search22_0_0 -> 25 in the cache */
   /* search22_0_1 -> 90 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_extract_u16,
      -1, 0,
      { 25, 90 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_i2f32,
      -1, 0,
      { 95 },
      -1,
   } },

   /* replace22_0_0 -> 25 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2u16,
      -1, 0,
      { 25 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_u2f32,
      -1, 0,
      { 97 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 1), ('iand', 'b@32', -8589934591)) => ('bfi', 8589934590, 'a', 'b') */
   /* search23_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1ull /* 1 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 99 },
      -1,
   } },
   /* search23_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffffffe00000001ull /* -8589934591 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 101 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 100, 102 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffeull /* 8589934590 */ },
   } },
   /* replace23_1 -> 25 in the cache */
   /* replace23_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 104, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 2), ('iand', 'b@32', -17179869181)) => ('bfi', 17179869180, 'a', 'b') */
   /* search24_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x2ull /* 2 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 106 },
      -1,
   } },
   /* search24_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffffffc00000003ull /* -17179869181 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 108 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 107, 109 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffcull /* 17179869180 */ },
   } },
   /* replace24_1 -> 25 in the cache */
   /* replace24_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 111, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 3), ('iand', 'b@32', -34359738361)) => ('bfi', 34359738360, 'a', 'b') */
   /* search25_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3ull /* 3 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 113 },
      -1,
   } },
   /* search25_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffffff800000007ull /* -34359738361 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 115 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 114, 116 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7fffffff8ull /* 34359738360 */ },
   } },
   /* replace25_1 -> 25 in the cache */
   /* replace25_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 118, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 4), ('iand', 'b@32', -68719476721)) => ('bfi', 68719476720, 'a', 'b') */
   /* search26_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x4ull /* 4 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 120 },
      -1,
   } },
   /* search26_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffffff00000000full /* -68719476721 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 122 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 121, 123 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffff0ull /* 68719476720 */ },
   } },
   /* replace26_1 -> 25 in the cache */
   /* replace26_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 125, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 5), ('iand', 'b@32', -137438953441)) => ('bfi', 137438953440, 'a', 'b') */
   /* search27_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x5ull /* 5 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 127 },
      -1,
   } },
   /* search27_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffe00000001full /* -137438953441 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 129 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 128, 130 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffe0ull /* 137438953440 */ },
   } },
   /* replace27_1 -> 25 in the cache */
   /* replace27_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 132, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 6), ('iand', 'b@32', -274877906881)) => ('bfi', 274877906880, 'a', 'b') */
   /* search28_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x6ull /* 6 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 134 },
      -1,
   } },
   /* search28_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffc00000003full /* -274877906881 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 136 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 135, 137 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffc0ull /* 274877906880 */ },
   } },
   /* replace28_1 -> 25 in the cache */
   /* replace28_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 139, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 7), ('iand', 'b@32', -549755813761)) => ('bfi', 549755813760, 'a', 'b') */
   /* search29_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7ull /* 7 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 141 },
      -1,
   } },
   /* search29_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffff800000007full /* -549755813761 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 143 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 142, 144 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7fffffff80ull /* 549755813760 */ },
   } },
   /* replace29_1 -> 25 in the cache */
   /* replace29_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 146, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 8), ('iand', 'b@32', -1099511627521)) => ('bfi', 1099511627520, 'a', 'b') */
   /* search30_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x8ull /* 8 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 148 },
      -1,
   } },
   /* search30_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffff00000000ffull /* -1099511627521 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 150 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 149, 151 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffff00ull /* 1099511627520 */ },
   } },
   /* replace30_1 -> 25 in the cache */
   /* replace30_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 153, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 9), ('iand', 'b@32', -2199023255041)) => ('bfi', 2199023255040, 'a', 'b') */
   /* search31_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x9ull /* 9 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 155 },
      -1,
   } },
   /* search31_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffffe00000001ffull /* -2199023255041 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 157 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 156, 158 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffe00ull /* 2199023255040 */ },
   } },
   /* replace31_1 -> 25 in the cache */
   /* replace31_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 160, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 10), ('iand', 'b@32', -4398046510081)) => ('bfi', 4398046510080, 'a', 'b') */
   /* search32_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xaull /* 10 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 162 },
      -1,
   } },
   /* search32_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffffc00000003ffull /* -4398046510081 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 164 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 163, 165 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffc00ull /* 4398046510080 */ },
   } },
   /* replace32_1 -> 25 in the cache */
   /* replace32_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 167, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 11), ('iand', 'b@32', -8796093020161)) => ('bfi', 8796093020160, 'a', 'b') */
   /* search33_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xbull /* 11 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 169 },
      -1,
   } },
   /* search33_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffff800000007ffull /* -8796093020161 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 171 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 170, 172 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7fffffff800ull /* 8796093020160 */ },
   } },
   /* replace33_1 -> 25 in the cache */
   /* replace33_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 174, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 12), ('iand', 'b@32', -17592186040321)) => ('bfi', 17592186040320, 'a', 'b') */
   /* search34_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xcull /* 12 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 176 },
      -1,
   } },
   /* search34_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffff00000000fffull /* -17592186040321 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 178 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 177, 179 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffff000ull /* 17592186040320 */ },
   } },
   /* replace34_1 -> 25 in the cache */
   /* replace34_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 181, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 13), ('iand', 'b@32', -35184372080641)) => ('bfi', 35184372080640, 'a', 'b') */
   /* search35_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xdull /* 13 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 183 },
      -1,
   } },
   /* search35_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffe00000001fffull /* -35184372080641 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 185 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 184, 186 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffe000ull /* 35184372080640 */ },
   } },
   /* replace35_1 -> 25 in the cache */
   /* replace35_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 188, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 14), ('iand', 'b@32', -70368744161281)) => ('bfi', 70368744161280, 'a', 'b') */
   /* search36_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xeull /* 14 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 190 },
      -1,
   } },
   /* search36_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffc00000003fffull /* -70368744161281 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 192 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 191, 193 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffc000ull /* 70368744161280 */ },
   } },
   /* replace36_1 -> 25 in the cache */
   /* replace36_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 195, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 15), ('iand', 'b@32', -140737488322561)) => ('bfi', 140737488322560, 'a', 'b') */
   /* search37_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfull /* 15 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 197 },
      -1,
   } },
   /* search37_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffff800000007fffull /* -140737488322561 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 199 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 198, 200 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7fffffff8000ull /* 140737488322560 */ },
   } },
   /* replace37_1 -> 25 in the cache */
   /* replace37_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 202, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 16), ('iand', 'b@32', -281474976645121)) => ('bfi', 281474976645120, 'a', 'b') */
   /* search38_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x10ull /* 16 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 204 },
      -1,
   } },
   /* search38_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffff00000000ffffull /* -281474976645121 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 206 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 205, 207 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffff0000ull /* 281474976645120 */ },
   } },
   /* replace38_1 -> 25 in the cache */
   /* replace38_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 209, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 17), ('iand', 'b@32', -562949953290241)) => ('bfi', 562949953290240, 'a', 'b') */
   /* search39_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x11ull /* 17 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 211 },
      -1,
   } },
   /* search39_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffe00000001ffffull /* -562949953290241 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 213 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 212, 214 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffe0000ull /* 562949953290240 */ },
   } },
   /* replace39_1 -> 25 in the cache */
   /* replace39_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 216, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 18), ('iand', 'b@32', -1125899906580481)) => ('bfi', 1125899906580480, 'a', 'b') */
   /* search40_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x12ull /* 18 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 218 },
      -1,
   } },
   /* search40_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfffc00000003ffffull /* -1125899906580481 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 220 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 219, 221 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffc0000ull /* 1125899906580480 */ },
   } },
   /* replace40_1 -> 25 in the cache */
   /* replace40_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 223, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 19), ('iand', 'b@32', -2251799813160961)) => ('bfi', 2251799813160960, 'a', 'b') */
   /* search41_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x13ull /* 19 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 225 },
      -1,
   } },
   /* search41_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfff800000007ffffull /* -2251799813160961 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 227 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 226, 228 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7fffffff80000ull /* 2251799813160960 */ },
   } },
   /* replace41_1 -> 25 in the cache */
   /* replace41_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 230, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 20), ('iand', 'b@32', -4503599626321921)) => ('bfi', 4503599626321920, 'a', 'b') */
   /* search42_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x14ull /* 20 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 232 },
      -1,
   } },
   /* search42_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfff00000000fffffull /* -4503599626321921 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 234 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 233, 235 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffff00000ull /* 4503599626321920 */ },
   } },
   /* replace42_1 -> 25 in the cache */
   /* replace42_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 237, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 21), ('iand', 'b@32', -9007199252643841)) => ('bfi', 9007199252643840, 'a', 'b') */
   /* search43_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x15ull /* 21 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 239 },
      -1,
   } },
   /* search43_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffe00000001fffffull /* -9007199252643841 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 241 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 240, 242 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffe00000ull /* 9007199252643840 */ },
   } },
   /* replace43_1 -> 25 in the cache */
   /* replace43_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 244, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 22), ('iand', 'b@32', -18014398505287681)) => ('bfi', 18014398505287680, 'a', 'b') */
   /* search44_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x16ull /* 22 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 246 },
      -1,
   } },
   /* search44_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffc00000003fffffull /* -18014398505287681 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 248 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 247, 249 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffc00000ull /* 18014398505287680 */ },
   } },
   /* replace44_1 -> 25 in the cache */
   /* replace44_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 251, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 23), ('iand', 'b@32', -36028797010575361)) => ('bfi', 36028797010575360, 'a', 'b') */
   /* search45_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x17ull /* 23 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 253 },
      -1,
   } },
   /* search45_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xff800000007fffffull /* -36028797010575361 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 255 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 254, 256 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7fffffff800000ull /* 36028797010575360 */ },
   } },
   /* replace45_1 -> 25 in the cache */
   /* replace45_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 258, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 24), ('iand', 'b@32', -72057594021150721)) => ('bfi', 72057594021150720, 'a', 'b') */
   /* search46_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x18ull /* 24 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 260 },
      -1,
   } },
   /* search46_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xff00000000ffffffull /* -72057594021150721 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 262 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 261, 263 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffff000000ull /* 72057594021150720 */ },
   } },
   /* replace46_1 -> 25 in the cache */
   /* replace46_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 265, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 25), ('iand', 'b@32', -144115188042301441)) => ('bfi', 144115188042301440, 'a', 'b') */
   /* search47_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x19ull /* 25 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 267 },
      -1,
   } },
   /* search47_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfe00000001ffffffull /* -144115188042301441 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 269 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 268, 270 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffe000000ull /* 144115188042301440 */ },
   } },
   /* replace47_1 -> 25 in the cache */
   /* replace47_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 272, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 26), ('iand', 'b@32', -288230376084602881)) => ('bfi', 288230376084602880, 'a', 'b') */
   /* search48_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1aull /* 26 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 274 },
      -1,
   } },
   /* search48_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xfc00000003ffffffull /* -288230376084602881 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 276 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 275, 277 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffc000000ull /* 288230376084602880 */ },
   } },
   /* replace48_1 -> 25 in the cache */
   /* replace48_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 279, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 27), ('iand', 'b@32', -576460752169205761)) => ('bfi', 576460752169205760, 'a', 'b') */
   /* search49_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1bull /* 27 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 281 },
      -1,
   } },
   /* search49_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xf800000007ffffffull /* -576460752169205761 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 283 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 282, 284 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x7fffffff8000000ull /* 576460752169205760 */ },
   } },
   /* replace49_1 -> 25 in the cache */
   /* replace49_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 286, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 28), ('iand', 'b@32', -1152921504338411521)) => ('bfi', 1152921504338411520, 'a', 'b') */
   /* search50_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1cull /* 28 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 288 },
      -1,
   } },
   /* search50_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xf00000000fffffffull /* -1152921504338411521 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 290 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 289, 291 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffff0000000ull /* 1152921504338411520 */ },
   } },
   /* replace50_1 -> 25 in the cache */
   /* replace50_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 293, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 29), ('iand', 'b@32', -2305843008676823041)) => ('bfi', 2305843008676823040, 'a', 'b') */
   /* search51_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1dull /* 29 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 295 },
      -1,
   } },
   /* search51_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xe00000001fffffffull /* -2305843008676823041 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 297 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 296, 298 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1fffffffe0000000ull /* 2305843008676823040 */ },
   } },
   /* replace51_1 -> 25 in the cache */
   /* replace51_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 300, 25, 27 },
      -1,
   } },

   /* ('iadd', ('ishl', 'a@32', 30), ('iand', 'b@32', -4611686017353646081)) => ('bfi', 4611686017353646080, 'a', 'b') */
   /* search52_0_0 -> 25 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1eull /* 30 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 25, 302 },
      -1,
   } },
   /* search52_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xc00000003fffffffull /* -4611686017353646081 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 304 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 303, 305 },
      -1,
   } },

   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x3fffffffc0000000ull /* 4611686017353646080 */ },
   } },
   /* replace52_1 -> 25 in the cache */
   /* replace52_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfi,
      -1, 0,
      { 307, 25, 27 },
      -1,
   } },

   /* ('iadd', ('imul_32x16(is_only_used_by_iadd)', 'a', 'b'), 'c') => ('imad_32x16_intel', 'a', 'b', 'c') */
   /* search53_0_0 -> 25 in the cache */
   /* search53_0_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_imul_32x16,
      -1, 0,
      { 25, 27 },
      1,
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      2, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 309, 310 },
      -1,
   } },

   /* replace53_0 -> 25 in the cache */
   /* replace53_1 -> 27 in the cache */
   /* replace53_2 -> 310 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 25, 27, 310 },
      -1,
   } },

   /* ('iadd', ('umul_32x16(is_only_used_by_iadd)', 'a', 'b'), 'c') => ('umad_32x16_intel', 'a', 'b', 'c') */
   /* search54_0_0 -> 25 in the cache */
   /* search54_0_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umul_32x16,
      -1, 0,
      { 25, 27 },
      1,
   } },
   /* search54_1 -> 310 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 313, 310 },
      -1,
   } },

   /* replace54_0 -> 25 in the cache */
   /* replace54_1 -> 27 in the cache */
   /* replace54_2 -> 310 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umad_32x16_intel,
      -1, 0,
      { 25, 27, 310 },
      -1,
   } },

   /* ('iadd', ('imul(is_used_once)', 'a@32', '#b'), 'c') => ('umad_32x16_intel', 'a', ('iand', 'b', 65535), ('umad_32x16_intel', ('iand', 'b', 4294901760), 'a', 'c')) */
   /* search55_0_0 -> 25 in the cache */
   { .variable = {
      { nir_search_value_variable, 32 },
      1, /* b */
      true,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_imul,
      1, 1,
      { 25, 316 },
      0,
   } },
   /* search55_1 -> 310 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 317, 310 },
      -1,
   } },

   /* replace55_0 -> 25 in the cache */
   /* replace55_1_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffull /* 65535 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      0, 1,
      { 27, 319 },
      -1,
   } },
   /* replace55_2_0_0 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffff0000ull /* 4294901760 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      1, 1,
      { 27, 321 },
      -1,
   } },
   /* replace55_2_1 -> 25 in the cache */
   /* replace55_2_2 -> 310 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umad_32x16_intel,
      -1, 1,
      { 322, 25, 310 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umad_32x16_intel,
      -1, 2,
      { 25, 320, 323 },
      -1,
   } },

   /* ('imul', 'a@32', '#b') => ('umad_32x16_intel', 'a', ('iand', 'b', 65535), ('umul_32x16', ('iand', 'b', 4294901760), 'a')) */
   /* search56_0 -> 25 in the cache */
   /* search56_1 -> 316 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_imul,
      0, 1,
      { 25, 316 },
      -1,
   } },

   /* replace56_0 -> 25 in the cache */
   /* replace56_1_0 -> 27 in the cache */
   /* replace56_1_1 -> 319 in the cache */
   /* replace56_1 -> 320 in the cache */
   /* replace56_2_0_0 -> 27 in the cache */
   /* replace56_2_0_1 -> 321 in the cache */
   /* replace56_2_0 -> 322 in the cache */
   /* replace56_2_1 -> 25 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umul_32x16,
      -1, 1,
      { 322, 25 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umad_32x16_intel,
      -1, 2,
      { 25, 320, 326 },
      -1,
   } },

   /* ('imul', 'a@32', 'b') => ('umad_32x16_intel', 'a', 'b', ('umul_32x16', ('iand', 'b', 4294901760), 'a')) */
   /* search57_0 -> 25 in the cache */
   /* search57_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_imul,
      0, 1,
      { 25, 27 },
      -1,
   } },

   /* replace57_0 -> 25 in the cache */
   /* replace57_1 -> 27 in the cache */
   /* replace57_2_0_0 -> 27 in the cache */
   /* replace57_2_0_1 -> 321 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_iand,
      0, 1,
      { 27, 321 },
      -1,
   } },
   /* replace57_2_1 -> 25 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umul_32x16,
      -1, 1,
      { 329, 25 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umad_32x16_intel,
      -1, 1,
      { 25, 27, 330 },
      -1,
   } },

   /* ('pack_half_2x16_split', 'a', 'b') => ('pack_32_2x16_split', ('f2f16', 'a'), ('f2f16', 'b')) */
   /* search58_0 -> 25 in the cache */
   /* search58_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_pack_half_2x16_split,
      -1, 0,
      { 25, 27 },
      -1,
   } },

   /* replace58_0_0 -> 25 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 25 },
      -1,
   } },
   /* replace58_1_0 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 27 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_pack_32_2x16_split,
      -1, 0,
      { 333, 334 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 2), 'c') => ('imad_32x16_intel', 'b', 4, 'c') */
   { .variable = {
      { nir_search_value_variable, 32 },
      0, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   /* search59_0_1 -> 106 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 106 },
      1,
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      1, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 337, 338 },
      -1,
   } },

   /* replace59_0 -> 336 in the cache */
   /* replace59_1 -> 120 in the cache */
   /* replace59_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 120, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 3), 'c') => ('imad_32x16_intel', 'b', 8, 'c') */
   /* search60_0_0 -> 336 in the cache */
   /* search60_0_1 -> 113 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 113 },
      1,
   } },
   /* search60_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 341, 338 },
      -1,
   } },

   /* replace60_0 -> 336 in the cache */
   /* replace60_1 -> 148 in the cache */
   /* replace60_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 148, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 4), 'c') => ('imad_32x16_intel', 'b', 16, 'c') */
   /* search61_0_0 -> 336 in the cache */
   /* search61_0_1 -> 120 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 120 },
      1,
   } },
   /* search61_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 344, 338 },
      -1,
   } },

   /* replace61_0 -> 336 in the cache */
   /* replace61_1 -> 204 in the cache */
   /* replace61_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 204, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 5), 'c') => ('imad_32x16_intel', 'b', 32, 'c') */
   /* search62_0_0 -> 336 in the cache */
   /* search62_0_1 -> 127 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 127 },
      1,
   } },
   /* search62_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 347, 338 },
      -1,
   } },

   /* replace62_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x20ull /* 32 */ },
   } },
   /* replace62_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 349, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 6), 'c') => ('imad_32x16_intel', 'b', 64, 'c') */
   /* search63_0_0 -> 336 in the cache */
   /* search63_0_1 -> 134 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 134 },
      1,
   } },
   /* search63_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 351, 338 },
      -1,
   } },

   /* replace63_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x40ull /* 64 */ },
   } },
   /* replace63_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 353, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 7), 'c') => ('imad_32x16_intel', 'b', 128, 'c') */
   /* search64_0_0 -> 336 in the cache */
   /* search64_0_1 -> 141 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 141 },
      1,
   } },
   /* search64_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 355, 338 },
      -1,
   } },

   /* replace64_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x80ull /* 128 */ },
   } },
   /* replace64_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 357, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 8), 'c') => ('imad_32x16_intel', 'b', 256, 'c') */
   /* search65_0_0 -> 336 in the cache */
   /* search65_0_1 -> 148 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 148 },
      1,
   } },
   /* search65_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 359, 338 },
      -1,
   } },

   /* replace65_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x100ull /* 256 */ },
   } },
   /* replace65_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 361, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 9), 'c') => ('imad_32x16_intel', 'b', 512, 'c') */
   /* search66_0_0 -> 336 in the cache */
   /* search66_0_1 -> 155 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 155 },
      1,
   } },
   /* search66_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 363, 338 },
      -1,
   } },

   /* replace66_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x200ull /* 512 */ },
   } },
   /* replace66_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 365, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 10), 'c') => ('imad_32x16_intel', 'b', 1024, 'c') */
   /* search67_0_0 -> 336 in the cache */
   /* search67_0_1 -> 162 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 162 },
      1,
   } },
   /* search67_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 367, 338 },
      -1,
   } },

   /* replace67_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x400ull /* 1024 */ },
   } },
   /* replace67_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 369, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 11), 'c') => ('imad_32x16_intel', 'b', 2048, 'c') */
   /* search68_0_0 -> 336 in the cache */
   /* search68_0_1 -> 169 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 169 },
      1,
   } },
   /* search68_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 371, 338 },
      -1,
   } },

   /* replace68_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x800ull /* 2048 */ },
   } },
   /* replace68_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 373, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 12), 'c') => ('imad_32x16_intel', 'b', 4096, 'c') */
   /* search69_0_0 -> 336 in the cache */
   /* search69_0_1 -> 176 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 176 },
      1,
   } },
   /* search69_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 375, 338 },
      -1,
   } },

   /* replace69_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1000ull /* 4096 */ },
   } },
   /* replace69_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 377, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 13), 'c') => ('imad_32x16_intel', 'b', 8192, 'c') */
   /* search70_0_0 -> 336 in the cache */
   /* search70_0_1 -> 183 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ishl,
      -1, 0,
      { 336, 183 },
      1,
   } },
   /* search70_1 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 379, 338 },
      -1,
   } },

   /* replace70_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x2000ull /* 8192 */ },
   } },
   /* replace70_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_imad_32x16_intel,
      -1, 0,
      { 336, 381, 338 },
      -1,
   } },

   /* ('iadd', ('ishl(is_only_used_by_iadd)', 'b@32', 13), 'c') => ('umad_32x16_intel', 'b', 32768, 'c') */
   /* search71_0_0 -> 336 in the cache */
   /* search71_0_1 -> 183 in the cache */
   /* search71_0 -> 379 in the cache */
   /* search71_1 -> 338 in the cache */
   /* search71 -> 380 in the cache */

   /* replace71_0 -> 336 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x8000ull /* 32768 */ },
   } },
   /* replace71_2 -> 338 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_umad_32x16_intel,
      -1, 0,
      { 336, 383, 338 },
      -1,
   } },

};

UNUSED static const nir_search_expression_cond jay_nir_lower_fsign_expression_cond[] = {
   is_used_once,
   is_only_used_by_iadd,
};


static const struct transform jay_nir_lower_fsign_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 58, 66, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 67, 70, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 328, 331, 1 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 325, 327, 0 },
   { 328, 331, 1 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 332, 335, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 7, 8, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 20, 21, 0 },
   { 36, 37, 0 },
   { 52, 53, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 23, 24, 0 },
   { 39, 40, 0 },
   { 55, 56, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 339, 340, 0 },
   { 342, 343, 0 },
   { 345, 346, 0 },
   { 348, 350, 0 },
   { 352, 354, 0 },
   { 356, 358, 0 },
   { 360, 362, 0 },
   { 364, 366, 0 },
   { 368, 370, 0 },
   { 372, 374, 0 },
   { 376, 378, 0 },
   { 380, 382, 0 },
   { 380, 384, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 311, 312, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 314, 315, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 318, 324, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 103, 105, 0 },
   { 110, 112, 0 },
   { 117, 119, 0 },
   { 124, 126, 0 },
   { 131, 133, 0 },
   { 138, 140, 0 },
   { 145, 147, 0 },
   { 152, 154, 0 },
   { 159, 161, 0 },
   { 166, 168, 0 },
   { 173, 175, 0 },
   { 180, 182, 0 },
   { 187, 189, 0 },
   { 194, 196, 0 },
   { 201, 203, 0 },
   { 208, 210, 0 },
   { 215, 217, 0 },
   { 222, 224, 0 },
   { 229, 231, 0 },
   { 236, 238, 0 },
   { 243, 245, 0 },
   { 250, 252, 0 },
   { 257, 259, 0 },
   { 264, 266, 0 },
   { 271, 273, 0 },
   { 278, 280, 0 },
   { 285, 287, 0 },
   { 292, 294, 0 },
   { 299, 301, 0 },
   { 306, 308, 0 },
   { 339, 340, 0 },
   { 342, 343, 0 },
   { 345, 346, 0 },
   { 348, 350, 0 },
   { 352, 354, 0 },
   { 356, 358, 0 },
   { 360, 362, 0 },
   { 364, 366, 0 },
   { 368, 370, 0 },
   { 372, 374, 0 },
   { 376, 378, 0 },
   { 380, 382, 0 },
   { 380, 384, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 311, 312, 0 },
   { 339, 340, 0 },
   { 342, 343, 0 },
   { 345, 346, 0 },
   { 348, 350, 0 },
   { 352, 354, 0 },
   { 356, 358, 0 },
   { 360, 362, 0 },
   { 364, 366, 0 },
   { 368, 370, 0 },
   { 372, 374, 0 },
   { 376, 378, 0 },
   { 380, 382, 0 },
   { 380, 384, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 314, 315, 0 },
   { 339, 340, 0 },
   { 342, 343, 0 },
   { 345, 346, 0 },
   { 348, 350, 0 },
   { 352, 354, 0 },
   { 356, 358, 0 },
   { 360, 362, 0 },
   { 364, 366, 0 },
   { 368, 370, 0 },
   { 372, 374, 0 },
   { 376, 378, 0 },
   { 380, 382, 0 },
   { 380, 384, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 318, 324, 0 },
   { 339, 340, 0 },
   { 342, 343, 0 },
   { 345, 346, 0 },
   { 348, 350, 0 },
   { 352, 354, 0 },
   { 356, 358, 0 },
   { 360, 362, 0 },
   { 364, 366, 0 },
   { 368, 370, 0 },
   { 372, 374, 0 },
   { 376, 378, 0 },
   { 380, 382, 0 },
   { 380, 384, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 311, 312, 0 },
   { 314, 315, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 311, 312, 0 },
   { 318, 324, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 314, 315, 0 },
   { 318, 324, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 72, 74, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 76, 78, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 87, 89, 0 },
   { 92, 94, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 96, 98, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 80, 81, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 83, 84, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 4, 5, 0 },
   { 7, 8, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 13, 15, 0 },
   { 20, 21, 0 },
   { 29, 31, 0 },
   { 36, 37, 0 },
   { 45, 47, 0 },
   { 52, 53, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 17, 18, 0 },
   { 23, 24, 0 },
   { 33, 34, 0 },
   { 39, 40, 0 },
   { 49, 50, 0 },
   { 55, 56, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table jay_nir_lower_fsign_pass_op_table[nir_num_search_ops] = {
   [nir_op_inot] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         1,
         2,
         2,
         3,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         4,
         5,
         5,
         6,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 7,
      .table = (const uint16_t []) {
      
         2,
         23,
         24,
         25,
         43,
         44,
         45,
      },
   },
   [nir_op_ixor] = {
      .filter = (const uint16_t []) {
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         1,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         1,
         1,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         3,
         19,
         19,
         19,
      },
   },
   [nir_op_iand] = {
      .filter = (const uint16_t []) {
         0,
         1,
         2,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         2,
         2,
         2,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         2,
         2,
         2,
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         4,
         5,
         20,
         5,
         5,
         21,
         20,
         21,
         20,
      },
   },
   [nir_op_ior] = {
      .filter = (const uint16_t []) {
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         1,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         1,
         1,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         6,
         22,
         22,
         22,
      },
   },
   [nir_op_fsign] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         7,
      },
   },
   [nir_op_fceil] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         8,
      },
   },
   [nir_search_op_u2f] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         2,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         0,
         37,
         38,
      },
   },
   [nir_op_extract_u8] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         9,
         0,
         9,
      },
   },
   [nir_op_extract_u16] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         10,
         0,
         10,
      },
   },
   [nir_search_op_i2f] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         2,
         3,
         4,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 5,
      .table = (const uint16_t []) {
      
         0,
         39,
         40,
         41,
         42,
      },
   },
   [nir_op_extract_i8] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         11,
         0,
         11,
      },
   },
   [nir_op_extract_i16] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         12,
         0,
         12,
      },
   },
   [nir_op_iadd] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         2,
         3,
         4,
         0,
         5,
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 6,
      .table = (const uint16_t []) {
      
         0,
         0,
         26,
         27,
         28,
         29,
         0,
         0,
         30,
         27,
         28,
         29,
         26,
         30,
         26,
         31,
         32,
         33,
         27,
         27,
         31,
         27,
         34,
         35,
         28,
         28,
         32,
         34,
         28,
         36,
         29,
         29,
         33,
         35,
         36,
         29,
      },
   },
   [nir_op_ishl] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         13,
         0,
         13,
      },
   },
   [nir_op_imul_32x16] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         14,
      },
   },
   [nir_op_umul_32x16] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         15,
      },
   },
   [nir_op_imul] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         16,
         17,
         17,
         17,
      },
   },
   [nir_op_pack_half_2x16_split] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         18,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t jay_nir_lower_fsign_transform_offsets[] = {
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   1,
   3,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   5,
   7,
   10,
   0,
   0,
   0,
   0,
   12,
   14,
   18,
   22,
   36,
   38,
   40,
   42,
   86,
   101,
   116,
   131,
   134,
   137,
   140,
   142,
   144,
   147,
   149,
   151,
   153,
   156,
   163,
};

static const nir_algebraic_table jay_nir_lower_fsign_table = {
   .transforms = jay_nir_lower_fsign_transforms,
   .transform_offsets = jay_nir_lower_fsign_transform_offsets,
   .pass_op_table = jay_nir_lower_fsign_pass_op_table,
   .values = jay_nir_lower_fsign_values,
   .expression_cond = jay_nir_lower_fsign_expression_cond,
   .variable_cond = NULL,
};

bool
jay_nir_lower_fsign(
   nir_shader *shader
   , unsigned verx10
) {
   bool progress = false;
   bool condition_flags[2];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(385 == ARRAY_SIZE(jay_nir_lower_fsign_values));
   condition_flags[0] = true;
   condition_flags[1] = verx10 < 200;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &jay_nir_lower_fsign_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 29
 * transforms:
 *    ('ieq', ('iand(is_used_once)', 'a', 'b'), 'b') => ('ieq', ('iand', ('inot', 'a'), 'b'), 0)
 *    ('ine', ('iand(is_used_once)', 'a', 'b'), 'b') => ('ine', ('iand', ('inot', 'a'), 'b'), 0)
 *    ('b2b32', ('b2b1', 'a@32')) => a
 *    ('ine', 'a@1', 'b@1') => ('ixor', 'a', 'b')
 *    ('ieq', 'a@1', 'b@1') => ('ixor', ('inot', 'a'), 'b')
 *    ('bcsel', 'a', 'b@1', 'c@1') => ('ior', ('iand', 'a', 'b'), ('iand', ('inot', 'a'), 'c'))
 *    ('b2i64', 'a@1') => ('pack_64_2x32_split', ('bcsel', 'a', 1, 0), 0)
 *    ('fneg', ('b2f16', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1.0)
 *    ('fneg', ('b2f16', 'a@1')) => ('bcsel', 'a', -1.0, 0)
 *    ('b2f16', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1.0)
 *    ('b2f16', 'a@1') => ('bcsel', 'a', 1.0, 0)
 *    ('fneg', ('b2f32', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1.0)
 *    ('fneg', ('b2f32', 'a@1')) => ('bcsel', 'a', -1.0, 0)
 *    ('b2f32', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1.0)
 *    ('b2f32', 'a@1') => ('bcsel', 'a', 1.0, 0)
 *    ('ineg', ('b2i8', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1)
 *    ('ineg', ('b2i8', 'a@1')) => ('bcsel', 'a', -1, 0)
 *    ('b2i8', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1)
 *    ('b2i8', 'a@1') => ('bcsel', 'a', 1, 0)
 *    ('ineg', ('b2i16', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1)
 *    ('ineg', ('b2i16', 'a@1')) => ('bcsel', 'a', -1, 0)
 *    ('b2i16', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1)
 *    ('b2i16', 'a@1') => ('bcsel', 'a', 1, 0)
 *    ('ineg', ('b2i32', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1)
 *    ('ineg', ('b2i32', 'a@1')) => ('bcsel', 'a', -1, 0)
 *    ('b2i32', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1)
 *    ('b2i32', 'a@1') => ('bcsel', 'a', 1, 0)
 *    ('b2b32', ('inot', 'a@1')) => ('bcsel', 'a', 0, -1)
 *    ('b2b32', 'a@1') => ('bcsel', 'a', -1, 0)
 */


static const nir_search_value_union jay_nir_lower_bool_values[] = {
   /* ('ieq', ('iand(is_used_once)', 'a', 'b'), 'b') => ('ieq', ('iand', ('inot', 'a'), 'b'), 0) */
   { .variable = {
      { nir_search_value_variable, -2 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, -2 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      1, 1,
      { 0, 1 },
      0,
   } },
   /* search72_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ieq,
      0, 2,
      { 2, 1 },
      -1,
   } },

   /* replace72_0_0_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 0 },
      -1,
   } },
   /* replace72_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      1, 1,
      { 4, 1 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_int, { 0x0ull /* 0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ieq,
      0, 2,
      { 5, 6 },
      -1,
   } },

   /* ('ine', ('iand(is_used_once)', 'a', 'b'), 'b') => ('ine', ('iand', ('inot', 'a'), 'b'), 0) */
   /* search73_0_0 -> 0 in the cache */
   /* search73_0_1 -> 1 in the cache */
   /* search73_0 -> 2 in the cache */
   /* search73_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ine,
      0, 2,
      { 2, 1 },
      -1,
   } },

   /* replace73_0_0_0 -> 0 in the cache */
   /* replace73_0_0 -> 4 in the cache */
   /* replace73_0_1 -> 1 in the cache */
   /* replace73_0 -> 5 in the cache */
   /* replace73_1 -> 6 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_ine,
      0, 2,
      { 5, 6 },
      -1,
   } },

   /* ('b2b32', ('b2b1', 'a@32')) => a */
   { .variable = {
      { nir_search_value_variable, 32 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2b1,
      -1, 0,
      { 10 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2b32,
      -1, 0,
      { 11 },
      -1,
   } },

   /* replace74 -> 10 in the cache */

   /* ('ine', 'a@1', 'b@1') => ('ixor', 'a', 'b') */
   { .variable = {
      { nir_search_value_variable, 1 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, 1 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ine,
      0, 1,
      { 13, 14 },
      -1,
   } },

   /* replace75_0 -> 13 in the cache */
   /* replace75_1 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ixor,
      0, 1,
      { 13, 14 },
      -1,
   } },

   /* ('ieq', 'a@1', 'b@1') => ('ixor', ('inot', 'a'), 'b') */
   /* search76_0 -> 13 in the cache */
   /* search76_1 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ieq,
      0, 1,
      { 13, 14 },
      -1,
   } },

   /* replace76_0_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_inot,
      -1, 0,
      { 13 },
      -1,
   } },
   /* replace76_1 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ixor,
      0, 1,
      { 18, 14 },
      -1,
   } },

   /* ('bcsel', 'a', 'b@1', 'c@1') => ('ior', ('iand', 'a', 'b'), ('iand', ('inot', 'a'), 'c')) */
   /* search77_0 -> 13 in the cache */
   /* search77_1 -> 14 in the cache */
   { .variable = {
      { nir_search_value_variable, 1 },
      2, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 14, 20 },
      -1,
   } },

   /* replace77_0_0 -> 13 in the cache */
   /* replace77_0_1 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      1, 1,
      { 13, 14 },
      -1,
   } },
   /* replace77_1_0_0 -> 13 in the cache */
   /* replace77_1_0 -> 18 in the cache */
   /* replace77_1_1 -> 20 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iand,
      2, 1,
      { 18, 20 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ior,
      0, 3,
      { 22, 23 },
      -1,
   } },

   /* ('b2i64', 'a@1') => ('pack_64_2x32_split', ('bcsel', 'a', 1, 0), 0) */
   /* search78_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2i64,
      -1, 0,
      { 13 },
      -1,
   } },

   /* replace78_0_0 -> 13 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x1ull /* 1 */ },
   } },
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0x0ull /* 0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 26, 27 },
      -1,
   } },
   /* replace78_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_pack_64_2x32_split,
      -1, 0,
      { 28, 27 },
      -1,
   } },

   /* ('fneg', ('b2f16', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1.0) */
   /* search79_0_0_0 -> 13 in the cache */
   /* search79_0_0 -> 18 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f16,
      -1, 0,
      { 18 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 30 },
      -1,
   } },

   /* replace79_0 -> 13 in the cache */
   { .constant = {
      { nir_search_value_constant, 16 },
      nir_type_int, { 0x0ull /* 0 */ },
   } },
   { .constant = {
      { nir_search_value_constant, 16 },
      nir_type_float, { 0xbff0000000000000ull /* -1.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 32, 33 },
      -1,
   } },

   /* ('fneg', ('b2f16', 'a@1')) => ('bcsel', 'a', -1.0, 0) */
   /* search80_0_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f16,
      -1, 0,
      { 13 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 35 },
      -1,
   } },

   /* replace80_0 -> 13 in the cache */
   /* replace80_1 -> 33 in the cache */
   /* replace80_2 -> 32 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 33, 32 },
      -1,
   } },

   /* ('b2f16', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1.0) */
   /* search81_0_0 -> 13 in the cache */
   /* search81_0 -> 18 in the cache */
   /* search81 -> 30 in the cache */

   /* replace81_0 -> 13 in the cache */
   /* replace81_1 -> 32 in the cache */
   { .constant = {
      { nir_search_value_constant, 16 },
      nir_type_float, { 0x3ff0000000000000ull /* 1.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 32, 38 },
      -1,
   } },

   /* ('b2f16', 'a@1') => ('bcsel', 'a', 1.0, 0) */
   /* search82_0 -> 13 in the cache */
   /* search82 -> 35 in the cache */

   /* replace82_0 -> 13 in the cache */
   /* replace82_1 -> 38 in the cache */
   /* replace82_2 -> 32 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 38, 32 },
      -1,
   } },

   /* ('fneg', ('b2f32', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1.0) */
   /* search83_0_0_0 -> 13 in the cache */
   /* search83_0_0 -> 18 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f32,
      -1, 0,
      { 18 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 41 },
      -1,
   } },

   /* replace83_0 -> 13 in the cache */
   /* replace83_1 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0xbff0000000000000ull /* -1.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 27, 43 },
      -1,
   } },

   /* ('fneg', ('b2f32', 'a@1')) => ('bcsel', 'a', -1.0, 0) */
   /* search84_0_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f32,
      -1, 0,
      { 13 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 45 },
      -1,
   } },

   /* replace84_0 -> 13 in the cache */
   /* replace84_1 -> 43 in the cache */
   /* replace84_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 43, 27 },
      -1,
   } },

   /* ('b2f32', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1.0) */
   /* search85_0_0 -> 13 in the cache */
   /* search85_0 -> 18 in the cache */
   /* search85 -> 41 in the cache */

   /* replace85_0 -> 13 in the cache */
   /* replace85_1 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0x3ff0000000000000ull /* 1.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 27, 48 },
      -1,
   } },

   /* ('b2f32', 'a@1') => ('bcsel', 'a', 1.0, 0) */
   /* search86_0 -> 13 in the cache */
   /* search86 -> 45 in the cache */

   /* replace86_0 -> 13 in the cache */
   /* replace86_1 -> 48 in the cache */
   /* replace86_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 48, 27 },
      -1,
   } },

   /* ('ineg', ('b2i8', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1) */
   /* search87_0_0_0 -> 13 in the cache */
   /* search87_0_0 -> 18 in the cache */
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2i8,
      -1, 0,
      { 18 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 51 },
      -1,
   } },

   /* replace87_0 -> 13 in the cache */
   { .constant = {
      { nir_search_value_constant, 8 },
      nir_type_int, { 0x0ull /* 0 */ },
   } },
   { .constant = {
      { nir_search_value_constant, 8 },
      nir_type_int, { 0xffffffffffffffffull /* -1 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 53, 54 },
      -1,
   } },

   /* ('ineg', ('b2i8', 'a@1')) => ('bcsel', 'a', -1, 0) */
   /* search88_0_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2i8,
      -1, 0,
      { 13 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 56 },
      -1,
   } },

   /* replace88_0 -> 13 in the cache */
   /* replace88_1 -> 54 in the cache */
   /* replace88_2 -> 53 in the cache */
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 54, 53 },
      -1,
   } },

   /* ('b2i8', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1) */
   /* search89_0_0 -> 13 in the cache */
   /* search89_0 -> 18 in the cache */
   /* search89 -> 51 in the cache */

   /* replace89_0 -> 13 in the cache */
   /* replace89_1 -> 53 in the cache */
   { .constant = {
      { nir_search_value_constant, 8 },
      nir_type_int, { 0x1ull /* 1 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 53, 59 },
      -1,
   } },

   /* ('b2i8', 'a@1') => ('bcsel', 'a', 1, 0) */
   /* search90_0 -> 13 in the cache */
   /* search90 -> 56 in the cache */

   /* replace90_0 -> 13 in the cache */
   /* replace90_1 -> 59 in the cache */
   /* replace90_2 -> 53 in the cache */
   { .expression = {
      { nir_search_value_expression, 8 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 59, 53 },
      -1,
   } },

   /* ('ineg', ('b2i16', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1) */
   /* search91_0_0_0 -> 13 in the cache */
   /* search91_0_0 -> 18 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2i16,
      -1, 0,
      { 18 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 62 },
      -1,
   } },

   /* replace91_0 -> 13 in the cache */
   /* replace91_1 -> 32 in the cache */
   { .constant = {
      { nir_search_value_constant, 16 },
      nir_type_int, { 0xffffffffffffffffull /* -1 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 32, 64 },
      -1,
   } },

   /* ('ineg', ('b2i16', 'a@1')) => ('bcsel', 'a', -1, 0) */
   /* search92_0_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2i16,
      -1, 0,
      { 13 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 66 },
      -1,
   } },

   /* replace92_0 -> 13 in the cache */
   /* replace92_1 -> 64 in the cache */
   /* replace92_2 -> 32 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 64, 32 },
      -1,
   } },

   /* ('b2i16', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1) */
   /* search93_0_0 -> 13 in the cache */
   /* search93_0 -> 18 in the cache */
   /* search93 -> 62 in the cache */

   /* replace93_0 -> 13 in the cache */
   /* replace93_1 -> 32 in the cache */
   { .constant = {
      { nir_search_value_constant, 16 },
      nir_type_int, { 0x1ull /* 1 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 32, 69 },
      -1,
   } },

   /* ('b2i16', 'a@1') => ('bcsel', 'a', 1, 0) */
   /* search94_0 -> 13 in the cache */
   /* search94 -> 66 in the cache */

   /* replace94_0 -> 13 in the cache */
   /* replace94_1 -> 69 in the cache */
   /* replace94_2 -> 32 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 69, 32 },
      -1,
   } },

   /* ('ineg', ('b2i32', ('inot', 'a@1'))) => ('bcsel', 'a', 0, -1) */
   /* search95_0_0_0 -> 13 in the cache */
   /* search95_0_0 -> 18 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2i32,
      -1, 0,
      { 18 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 72 },
      -1,
   } },

   /* replace95_0 -> 13 in the cache */
   /* replace95_1 -> 27 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_int, { 0xffffffffffffffffull /* -1 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 27, 74 },
      -1,
   } },

   /* ('ineg', ('b2i32', 'a@1')) => ('bcsel', 'a', -1, 0) */
   /* search96_0_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2i32,
      -1, 0,
      { 13 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 76 },
      -1,
   } },

   /* replace96_0 -> 13 in the cache */
   /* replace96_1 -> 74 in the cache */
   /* replace96_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 74, 27 },
      -1,
   } },

   /* ('b2i32', ('inot', 'a@1')) => ('bcsel', 'a', 0, 1) */
   /* search97_0_0 -> 13 in the cache */
   /* search97_0 -> 18 in the cache */
   /* search97 -> 72 in the cache */

   /* replace97_0 -> 13 in the cache */
   /* replace97_1 -> 27 in the cache */
   /* replace97_2 -> 26 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 13, 27, 26 },
      -1,
   } },

   /* ('b2i32', 'a@1') => ('bcsel', 'a', 1, 0) */
   /* search98_0 -> 13 in the cache */
   /* search98 -> 76 in the cache */

   /* replace98_0 -> 13 in the cache */
   /* replace98_1 -> 26 in the cache */
   /* replace98_2 -> 27 in the cache */
   /* replace98 -> 28 in the cache */

   /* ('b2b32', ('inot', 'a@1')) => ('bcsel', 'a', 0, -1) */
   /* search99_0_0 -> 13 in the cache */
   /* search99_0 -> 18 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2b32,
      -1, 0,
      { 18 },
      -1,
   } },

   /* replace99_0 -> 13 in the cache */
   /* replace99_1 -> 27 in the cache */
   /* replace99_2 -> 74 in the cache */
   /* replace99 -> 75 in the cache */

   /* ('b2b32', 'a@1') => ('bcsel', 'a', -1, 0) */
   /* search100_0 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2b32,
      -1, 0,
      { 13 },
      -1,
   } },

   /* replace100_0 -> 13 in the cache */
   /* replace100_1 -> 74 in the cache */
   /* replace100_2 -> 27 in the cache */
   /* replace100 -> 78 in the cache */

};

UNUSED static const nir_search_expression_cond jay_nir_lower_bool_expression_cond[] = {
   is_used_once,
};


static const struct transform jay_nir_lower_bool_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 17, 19, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 81, 78, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 21, 24, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 25, 29, 0 },
   { 56, 61, 0 },
   { 66, 71, 0 },
   { 76, 28, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 35, 40, 0 },
   { 45, 50, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 3, 7, 0 },
   { 17, 19, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 8, 9, 0 },
   { 15, 16, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 12, 10, 0 },
   { 81, 78, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 80, 75, 0 },
   { 81, 78, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 57, 58, 0 },
   { 67, 68, 0 },
   { 77, 78, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 36, 37, 0 },
   { 46, 47, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 25, 29, 0 },
   { 51, 60, 0 },
   { 56, 61, 0 },
   { 62, 70, 0 },
   { 66, 71, 0 },
   { 72, 79, 0 },
   { 76, 28, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 30, 39, 0 },
   { 35, 40, 0 },
   { 41, 49, 0 },
   { 45, 50, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 52, 55, 0 },
   { 57, 58, 0 },
   { 63, 65, 0 },
   { 67, 68, 0 },
   { 73, 75, 0 },
   { 77, 78, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 31, 34, 0 },
   { 36, 37, 0 },
   { 42, 44, 0 },
   { 46, 47, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table jay_nir_lower_bool_pass_op_table[nir_num_search_ops] = {
   [nir_op_ieq] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         2,
         11,
         11,
         11,
      },
   },
   [nir_op_iand] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
   [nir_op_ine] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         4,
         12,
         12,
         12,
      },
   },
   [nir_op_b2b32] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         2,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         5,
         13,
         14,
      },
   },
   [nir_op_b2b1] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         6,
      },
   },
   [nir_op_bcsel] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         7,
      },
   },
   [nir_search_op_b2i] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         8,
         17,
      },
   },
   [nir_op_fneg] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         2,
         0,
         0,
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         0,
         16,
         20,
      },
   },
   [nir_search_op_b2f] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         9,
         18,
      },
   },
   [nir_op_inot] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         10,
      },
   },
   [nir_op_ineg] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         2,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         0,
         15,
         19,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t jay_nir_lower_bool_transform_offsets[] = {
   0,
   0,
   1,
   0,
   3,
   5,
   0,
   7,
   9,
   14,
   0,
   17,
   20,
   23,
   26,
   29,
   33,
   36,
   44,
   49,
   56,
};

static const nir_algebraic_table jay_nir_lower_bool_table = {
   .transforms = jay_nir_lower_bool_transforms,
   .transform_offsets = jay_nir_lower_bool_transform_offsets,
   .pass_op_table = jay_nir_lower_bool_pass_op_table,
   .values = jay_nir_lower_bool_values,
   .expression_cond = jay_nir_lower_bool_expression_cond,
   .variable_cond = NULL,
};

bool
jay_nir_lower_bool(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(82 == ARRAY_SIZE(jay_nir_lower_bool_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &jay_nir_lower_bool_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 2
 * transforms:
 *    ('bfmul', 'a', 'b') => ('bfmul_mixed_intel', 'a', ('bf2f', 'b'))
 *    ('bffma', 'a', 'b', 'c') => ('bffma_mixed_intel', ('bf2f', 'a'), 'b', 'c')
 */


static const nir_search_value_union jay_nir_lower_bfloat_math_values[] = {
   /* ('bfmul', 'a', 'b') => ('bfmul_mixed_intel', 'a', ('bf2f', 'b')) */
   { .variable = {
      { nir_search_value_variable, 16 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, 16 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfmul,
      0, 1,
      { 0, 1 },
      -1,
   } },

   /* replace101_0 -> 0 in the cache */
   /* replace101_1_0 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bf2f,
      -1, 0,
      { 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bfmul_mixed_intel,
      -1, 0,
      { 0, 3 },
      -1,
   } },

   /* ('bffma', 'a', 'b', 'c') => ('bffma_mixed_intel', ('bf2f', 'a'), 'b', 'c') */
   /* search102_0 -> 0 in the cache */
   /* search102_1 -> 1 in the cache */
   { .variable = {
      { nir_search_value_variable, 16 },
      2, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bffma,
      0, 1,
      { 0, 1, 5 },
      -1,
   } },

   /* replace102_0_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bf2f,
      -1, 0,
      { 0 },
      -1,
   } },
   /* replace102_1 -> 1 in the cache */
   /* replace102_2 -> 5 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bffma_mixed_intel,
      -1, 0,
      { 7, 1, 5 },
      -1,
   } },

};



static const struct transform jay_nir_lower_bfloat_math_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 2, 4, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 6, 8, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table jay_nir_lower_bfloat_math_pass_op_table[nir_num_search_ops] = {
   [nir_op_bfmul] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_bffma] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t jay_nir_lower_bfloat_math_transform_offsets[] = {
   0,
   0,
   1,
   3,
};

static const nir_algebraic_table jay_nir_lower_bfloat_math_table = {
   .transforms = jay_nir_lower_bfloat_math_transforms,
   .transform_offsets = jay_nir_lower_bfloat_math_transform_offsets,
   .pass_op_table = jay_nir_lower_bfloat_math_pass_op_table,
   .values = jay_nir_lower_bfloat_math_values,
   .expression_cond = NULL,
   .variable_cond = NULL,
};

bool
jay_nir_lower_bfloat_math(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(9 == ARRAY_SIZE(jay_nir_lower_bfloat_math_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &jay_nir_lower_bfloat_math_table);
   }

   return progress;
}
