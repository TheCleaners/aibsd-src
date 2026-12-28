#include "nak_private.h"
#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 70
 * transforms:
 *    ('imin', 'a', 'b') => ('bcsel', ('ilt', 'a', 'b'), 'a', 'b')
 *    ('imax', 'a', 'b') => ('bcsel', ('ilt', 'a', 'b'), 'b', 'a')
 *    ('umin', 'a', 'b') => ('bcsel', ('ult', 'a', 'b'), 'a', 'b')
 *    ('umax', 'a', 'b') => ('bcsel', ('ult', 'a', 'b'), 'b', 'a')
 *    ('iadd', 'a@64', ('ineg', 'b@64')) => ('isub', 'a', 'b')
 *    ('iadd', ('iadd(is_only_used_by_iadd)', 'a(is_not_const)', '#b'), 'c(is_not_const)') => ('iadd3', 'a', 'b', 'c')
 *    ('iadd', ('iadd(is_only_used_by_iadd)', 'a(is_not_const)', 'b(is_not_const)'), '#c') => ('iadd3', 'a', 'b', 'c')
 *    ('iadd', ('ineg(is_only_used_by_iadd)', ('iadd(is_used_once)', 'a(is_not_const)', '#b')), 'c(is_not_const)') => ('iadd3', ('ineg', 'a'), ('ineg', 'b'), 'c')
 *    ('iadd', ('ineg(is_only_used_by_iadd)', ('iadd(is_used_once)', 'a(is_not_const)', 'b(is_not_const)')), '#c') => ('iadd3', ('ineg', 'a'), 'c', ('ineg', 'b'))
 *    ('iadd', 'a@32', ('ishl', 'b@32', '#s@32')) => ('lea_nv', 'a', 'b', 's')
 *    ('iadd', 'a@64', ('ishl', 'b@64', '#s@32')) => ('lea_nv', 'a', 'b', 's')
 *    ('vec2', ('f2f16(is_used_once)', 'a@32'), ('f2f16(is_used_once)', 'b@32')) => ('f2f16', ('vec2', 'a', 'b'))
 *    ('vec2', ('f2f16_rtz(is_used_once)', 'a@32'), ('f2f16_rtz(is_used_once)', 'b@32')) => ('f2f16_rtz', ('vec2', 'a', 'b'))
 *    ('vec2', ('f2f16_rtne(is_used_once)', 'a@32'), ('f2f16_rtne(is_used_once)', 'b@32')) => ('f2f16_rtne', ('vec2', 'a', 'b'))
 *    ('f2f16_rtz(ninf)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a')
 *    ('f2f16(ninf)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a')
 *    ('f2f16_rtz(ninf)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a')
 *    ('f2f16(ninf)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a')
 *    ('f2f16_rtz', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f16', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f16_rtz', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a')
 *    ('f2f16', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a')
 *    ('f2f16_rtz', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a')
 *    ('f2f16', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a')
 *    ('f2f16_rtz', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f16', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f16_rtz', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a')
 *    ('f2f16', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a')
 *    ('f2f16_rtz(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f32(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f16_rtne(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f32(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f16(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f32(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f16', 'a@32'))) => ('fcos_normalized_2_pi', 'a')
 *    ('f2f16_rtz(contract)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a')
 *    ('f2f32(contract)', ('fexp2(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fexp2', 'a')
 *    ('f2f16_rtne(contract)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a')
 *    ('f2f32(contract)', ('fexp2(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fexp2', 'a')
 *    ('f2f16(contract)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a')
 *    ('f2f32(contract)', ('fexp2(is_used_once)', ('f2f16', 'a@32'))) => ('fexp2', 'a')
 *    ('f2f16_rtz(contract)', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a')
 *    ('f2f32(contract)', ('flog2(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('flog2', 'a')
 *    ('f2f16_rtne(contract)', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a')
 *    ('f2f32(contract)', ('flog2(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('flog2', 'a')
 *    ('f2f16(contract)', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a')
 *    ('f2f32(contract)', ('flog2(is_used_once)', ('f2f16', 'a@32'))) => ('flog2', 'a')
 *    ('f2f16_rtz(contract)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a')
 *    ('f2f32(contract)', ('frcp(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('frcp', 'a')
 *    ('f2f16_rtne(contract)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a')
 *    ('f2f32(contract)', ('frcp(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('frcp', 'a')
 *    ('f2f16(contract)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a')
 *    ('f2f32(contract)', ('frcp(is_used_once)', ('f2f16', 'a@32'))) => ('frcp', 'a')
 *    ('f2f16_rtz(contract)', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a')
 *    ('f2f32(contract)', ('frsq(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('frsq', 'a')
 *    ('f2f16_rtne(contract)', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a')
 *    ('f2f32(contract)', ('frsq(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('frsq', 'a')
 *    ('f2f16(contract)', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a')
 *    ('f2f32(contract)', ('frsq(is_used_once)', ('f2f16', 'a@32'))) => ('frsq', 'a')
 *    ('f2f16_rtz(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f32(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f16_rtne(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f32(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f16(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f32(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f16', 'a@32'))) => ('fsin_normalized_2_pi', 'a')
 *    ('f2f16_rtz(contract)', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a')
 *    ('f2f32(contract)', ('fsqrt(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fsqrt', 'a')
 *    ('f2f16_rtne(contract)', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a')
 *    ('f2f32(contract)', ('fsqrt(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fsqrt', 'a')
 *    ('f2f16(contract)', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a')
 *    ('f2f32(contract)', ('fsqrt(is_used_once)', ('f2f16', 'a@32'))) => ('fsqrt', 'a')
 */


static const nir_search_value_union nak_nir_lower_algebraic_late_values[] = {
   /* ('imin', 'a', 'b') => ('bcsel', ('ilt', 'a', 'b'), 'a', 'b') */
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
      nir_op_imin,
      0, 1,
      { 0, 1 },
      -1,
   } },

   /* replace0_0_0 -> 0 in the cache */
   /* replace0_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ilt,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* replace0_1 -> 0 in the cache */
   /* replace0_2 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 3, 0, 1 },
      -1,
   } },

   /* ('imax', 'a', 'b') => ('bcsel', ('ilt', 'a', 'b'), 'b', 'a') */
   /* search1_0 -> 0 in the cache */
   /* search1_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_imax,
      0, 1,
      { 0, 1 },
      -1,
   } },

   /* replace1_0_0 -> 0 in the cache */
   /* replace1_0_1 -> 1 in the cache */
   /* replace1_0 -> 3 in the cache */
   /* replace1_1 -> 1 in the cache */
   /* replace1_2 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 3, 1, 0 },
      -1,
   } },

   /* ('umin', 'a', 'b') => ('bcsel', ('ult', 'a', 'b'), 'a', 'b') */
   /* search2_0 -> 0 in the cache */
   /* search2_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umin,
      0, 1,
      { 0, 1 },
      -1,
   } },

   /* replace2_0_0 -> 0 in the cache */
   /* replace2_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ult,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* replace2_1 -> 0 in the cache */
   /* replace2_2 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 8, 0, 1 },
      -1,
   } },

   /* ('umax', 'a', 'b') => ('bcsel', ('ult', 'a', 'b'), 'b', 'a') */
   /* search3_0 -> 0 in the cache */
   /* search3_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_umax,
      0, 1,
      { 0, 1 },
      -1,
   } },

   /* replace3_0_0 -> 0 in the cache */
   /* replace3_0_1 -> 1 in the cache */
   /* replace3_0 -> 8 in the cache */
   /* replace3_1 -> 1 in the cache */
   /* replace3_2 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 8, 1, 0 },
      -1,
   } },

   /* ('iadd', 'a@64', ('ineg', 'b@64')) => ('isub', 'a', 'b') */
   { .variable = {
      { nir_search_value_variable, 64 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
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
      nir_op_ineg,
      -1, 0,
      { 13 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 12, 14 },
      -1,
   } },

   /* replace4_0 -> 12 in the cache */
   /* replace4_1 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_isub,
      -1, 0,
      { 12, 13 },
      -1,
   } },

   /* ('iadd', ('iadd(is_only_used_by_iadd)', 'a(is_not_const)', '#b'), 'c(is_not_const)') => ('iadd3', 'a', 'b', 'c') */
   { .variable = {
      { nir_search_value_variable, -3 },
      0, /* a */
      false,
      0,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, -3 },
      1, /* b */
      true,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      1, 1,
      { 17, 18 },
      0,
   } },
   { .variable = {
      { nir_search_value_variable, -3 },
      2, /* c */
      false,
      0,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 19, 20 },
      -1,
   } },

   { .variable = {
      { nir_search_value_variable, -3 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, -3 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, -3 },
      2, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd3,
      0, 1,
      { 22, 23, 24 },
      -1,
   } },

   /* ('iadd', ('iadd(is_only_used_by_iadd)', 'a(is_not_const)', 'b(is_not_const)'), '#c') => ('iadd3', 'a', 'b', 'c') */
   /* search6_0_0 -> 17 in the cache */
   { .variable = {
      { nir_search_value_variable, -3 },
      1, /* b */
      false,
      0,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      1, 1,
      { 17, 26 },
      0,
   } },
   { .variable = {
      { nir_search_value_variable, -3 },
      2, /* c */
      true,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 27, 28 },
      -1,
   } },

   /* replace6_0 -> 22 in the cache */
   /* replace6_1 -> 23 in the cache */
   /* replace6_2 -> 24 in the cache */
   /* replace6 -> 25 in the cache */

   /* ('iadd', ('ineg(is_only_used_by_iadd)', ('iadd(is_used_once)', 'a(is_not_const)', '#b')), 'c(is_not_const)') => ('iadd3', ('ineg', 'a'), ('ineg', 'b'), 'c') */
   /* search7_0_0_0 -> 17 in the cache */
   /* search7_0_0_1 -> 18 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      1, 1,
      { 17, 18 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 1,
      { 30 },
      0,
   } },
   /* search7_1 -> 20 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 31, 20 },
      -1,
   } },

   /* replace7_0_0 -> 22 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 22 },
      -1,
   } },
   /* replace7_1_0 -> 23 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 0,
      { 23 },
      -1,
   } },
   /* replace7_2 -> 24 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd3,
      0, 1,
      { 33, 34, 24 },
      -1,
   } },

   /* ('iadd', ('ineg(is_only_used_by_iadd)', ('iadd(is_used_once)', 'a(is_not_const)', 'b(is_not_const)')), '#c') => ('iadd3', ('ineg', 'a'), 'c', ('ineg', 'b')) */
   /* search8_0_0_0 -> 17 in the cache */
   /* search8_0_0_1 -> 26 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      1, 1,
      { 17, 26 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ineg,
      -1, 1,
      { 36 },
      0,
   } },
   /* search8_1 -> 28 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 2,
      { 37, 28 },
      -1,
   } },

   /* replace8_0_0 -> 22 in the cache */
   /* replace8_0 -> 33 in the cache */
   /* replace8_1 -> 24 in the cache */
   /* replace8_2_0 -> 23 in the cache */
   /* replace8_2 -> 34 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd3,
      0, 1,
      { 33, 24, 34 },
      -1,
   } },

   /* ('iadd', 'a@32', ('ishl', 'b@32', '#s@32')) => ('lea_nv', 'a', 'b', 's') */
   { .variable = {
      { nir_search_value_variable, 32 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      1, /* b */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      2, /* s */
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
      nir_op_ishl,
      -1, 0,
      { 41, 42 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 40, 43 },
      -1,
   } },

   /* replace9_0 -> 40 in the cache */
   /* replace9_1 -> 41 in the cache */
   { .variable = {
      { nir_search_value_variable, 32 },
      2, /* s */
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
      nir_op_lea_nv,
      -1, 0,
      { 40, 41, 45 },
      -1,
   } },

   /* ('iadd', 'a@64', ('ishl', 'b@64', '#s@32')) => ('lea_nv', 'a', 'b', 's') */
   /* search10_0 -> 12 in the cache */
   /* search10_1_0 -> 13 in the cache */
   /* search10_1_1 -> 42 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ishl,
      -1, 0,
      { 13, 42 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_iadd,
      0, 1,
      { 12, 47 },
      -1,
   } },

   /* replace10_0 -> 12 in the cache */
   /* replace10_1 -> 13 in the cache */
   /* replace10_2 -> 45 in the cache */
   { .expression = {
      { nir_search_value_expression, 64 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_lea_nv,
      -1, 0,
      { 12, 13, 45 },
      -1,
   } },

   /* ('vec2', ('f2f16(is_used_once)', 'a@32'), ('f2f16(is_used_once)', 'b@32')) => ('f2f16', ('vec2', 'a', 'b')) */
   /* search11_0_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 40 },
      1,
   } },
   /* search11_1_0 -> 41 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 41 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_vec2,
      -1, 0,
      { 50, 51 },
      -1,
   } },

   /* replace11_0_0 -> 40 in the cache */
   /* replace11_0_1 -> 41 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_vec2,
      -1, 0,
      { 40, 41 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 53 },
      -1,
   } },

   /* ('vec2', ('f2f16_rtz(is_used_once)', 'a@32'), ('f2f16_rtz(is_used_once)', 'b@32')) => ('f2f16_rtz', ('vec2', 'a', 'b')) */
   /* search12_0_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 40 },
      1,
   } },
   /* search12_1_0 -> 41 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 41 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_vec2,
      -1, 0,
      { 55, 56 },
      -1,
   } },

   /* replace12_0_0 -> 40 in the cache */
   /* replace12_0_1 -> 41 in the cache */
   /* replace12_0 -> 53 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 53 },
      -1,
   } },

   /* ('vec2', ('f2f16_rtne(is_used_once)', 'a@32'), ('f2f16_rtne(is_used_once)', 'b@32')) => ('f2f16_rtne', ('vec2', 'a', 'b')) */
   /* search13_0_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 40 },
      1,
   } },
   /* search13_1_0 -> 41 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 41 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_vec2,
      -1, 0,
      { 59, 60 },
      -1,
   } },

   /* replace13_0_0 -> 40 in the cache */
   /* replace13_0_1 -> 41 in the cache */
   /* replace13_0 -> 53 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 53 },
      -1,
   } },

   /* ('f2f16_rtz(ninf)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a') */
   { .variable = {
      { nir_search_value_variable, 16 },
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
      nir_op_f2f32,
      -1, 0,
      { 63 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fexp2,
      -1, 0,
      { 64 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_preserve_inf,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 65 },
      -1,
   } },

   /* replace14_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fexp2,
      -1, 0,
      { 63 },
      -1,
   } },

   /* ('f2f16(ninf)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a') */
   /* search15_0_0_0 -> 63 in the cache */
   /* search15_0_0 -> 64 in the cache */
   /* search15_0 -> 65 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_preserve_inf,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 65 },
      -1,
   } },

   /* replace15_0 -> 63 in the cache */
   /* replace15 -> 67 in the cache */

   /* ('f2f16_rtz(ninf)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a') */
   /* search16_0_0_0 -> 63 in the cache */
   /* search16_0_0 -> 64 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frcp,
      -1, 0,
      { 64 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_preserve_inf,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 69 },
      -1,
   } },

   /* replace16_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frcp,
      -1, 0,
      { 63 },
      -1,
   } },

   /* ('f2f16(ninf)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a') */
   /* search17_0_0_0 -> 63 in the cache */
   /* search17_0_0 -> 64 in the cache */
   /* search17_0 -> 69 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_preserve_inf,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 69 },
      -1,
   } },

   /* replace17_0 -> 63 in the cache */
   /* replace17 -> 71 in the cache */

   /* ('f2f16_rtz', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a') */
   /* search18_0_0_0 -> 63 in the cache */
   /* search18_0_0 -> 64 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos_normalized_2_pi,
      -1, 0,
      { 64 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 73 },
      -1,
   } },

   /* replace18_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos_normalized_2_pi,
      -1, 0,
      { 63 },
      -1,
   } },

   /* ('f2f16', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a') */
   /* search19_0_0_0 -> 63 in the cache */
   /* search19_0_0 -> 64 in the cache */
   /* search19_0 -> 73 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 73 },
      -1,
   } },

   /* replace19_0 -> 63 in the cache */
   /* replace19 -> 75 in the cache */

   /* ('f2f16_rtz', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a') */
   /* search20_0_0_0 -> 63 in the cache */
   /* search20_0_0 -> 64 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flog2,
      -1, 0,
      { 64 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 77 },
      -1,
   } },

   /* replace20_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flog2,
      -1, 0,
      { 63 },
      -1,
   } },

   /* ('f2f16', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a') */
   /* search21_0_0_0 -> 63 in the cache */
   /* search21_0_0 -> 64 in the cache */
   /* search21_0 -> 77 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 77 },
      -1,
   } },

   /* replace21_0 -> 63 in the cache */
   /* replace21 -> 79 in the cache */

   /* ('f2f16_rtz', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a') */
   /* search22_0_0_0 -> 63 in the cache */
   /* search22_0_0 -> 64 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frsq,
      -1, 0,
      { 64 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 81 },
      -1,
   } },

   /* replace22_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frsq,
      -1, 0,
      { 63 },
      -1,
   } },

   /* ('f2f16', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a') */
   /* search23_0_0_0 -> 63 in the cache */
   /* search23_0_0 -> 64 in the cache */
   /* search23_0 -> 81 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 81 },
      -1,
   } },

   /* replace23_0 -> 63 in the cache */
   /* replace23 -> 83 in the cache */

   /* ('f2f16_rtz', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a') */
   /* search24_0_0_0 -> 63 in the cache */
   /* search24_0_0 -> 64 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin_normalized_2_pi,
      -1, 0,
      { 64 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 85 },
      -1,
   } },

   /* replace24_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin_normalized_2_pi,
      -1, 0,
      { 63 },
      -1,
   } },

   /* ('f2f16', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a') */
   /* search25_0_0_0 -> 63 in the cache */
   /* search25_0_0 -> 64 in the cache */
   /* search25_0 -> 85 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 85 },
      -1,
   } },

   /* replace25_0 -> 63 in the cache */
   /* replace25 -> 87 in the cache */

   /* ('f2f16_rtz', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a') */
   /* search26_0_0_0 -> 63 in the cache */
   /* search26_0_0 -> 64 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsqrt,
      -1, 0,
      { 64 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 89 },
      -1,
   } },

   /* replace26_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsqrt,
      -1, 0,
      { 63 },
      -1,
   } },

   /* ('f2f16', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a') */
   /* search27_0_0_0 -> 63 in the cache */
   /* search27_0_0 -> 64 in the cache */
   /* search27_0 -> 89 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 89 },
      -1,
   } },

   /* replace27_0 -> 63 in the cache */
   /* replace27 -> 91 in the cache */

   /* ('f2f16_rtz(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a') */
   /* search28_0_0_0 -> 63 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 63 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos_normalized_2_pi,
      -1, 0,
      { 93 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 94 },
      -1,
   } },

   /* replace28_0 -> 63 in the cache */
   /* replace28 -> 75 in the cache */

   /* ('f2f32(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fcos_normalized_2_pi', 'a') */
   /* search29_0_0_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 40 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos_normalized_2_pi,
      -1, 0,
      { 96 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 97 },
      -1,
   } },

   /* replace29_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos_normalized_2_pi,
      -1, 0,
      { 40 },
      -1,
   } },

   /* ('f2f16_rtne(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a') */
   /* search30_0_0_0 -> 63 in the cache */
   /* search30_0_0 -> 93 in the cache */
   /* search30_0 -> 94 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 94 },
      -1,
   } },

   /* replace30_0 -> 63 in the cache */
   /* replace30 -> 75 in the cache */

   /* ('f2f32(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fcos_normalized_2_pi', 'a') */
   /* search31_0_0_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 40 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos_normalized_2_pi,
      -1, 0,
      { 101 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 102 },
      -1,
   } },

   /* replace31_0 -> 40 in the cache */
   /* replace31 -> 99 in the cache */

   /* ('f2f16(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fcos_normalized_2_pi', 'a') */
   /* search32_0_0_0 -> 63 in the cache */
   /* search32_0_0 -> 93 in the cache */
   /* search32_0 -> 94 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 94 },
      -1,
   } },

   /* replace32_0 -> 63 in the cache */
   /* replace32 -> 75 in the cache */

   /* ('f2f32(contract)', ('fcos_normalized_2_pi(is_used_once)', ('f2f16', 'a@32'))) => ('fcos_normalized_2_pi', 'a') */
   /* search33_0_0_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 40 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos_normalized_2_pi,
      -1, 0,
      { 105 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 106 },
      -1,
   } },

   /* replace33_0 -> 40 in the cache */
   /* replace33 -> 99 in the cache */

   /* ('f2f16_rtz(contract)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a') */
   /* search34_0_0_0 -> 63 in the cache */
   /* search34_0_0 -> 93 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fexp2,
      -1, 0,
      { 93 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 108 },
      -1,
   } },

   /* replace34_0 -> 63 in the cache */
   /* replace34 -> 67 in the cache */

   /* ('f2f32(contract)', ('fexp2(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fexp2', 'a') */
   /* search35_0_0_0 -> 40 in the cache */
   /* search35_0_0 -> 96 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fexp2,
      -1, 0,
      { 96 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 110 },
      -1,
   } },

   /* replace35_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fexp2,
      -1, 0,
      { 40 },
      -1,
   } },

   /* ('f2f16_rtne(contract)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a') */
   /* search36_0_0_0 -> 63 in the cache */
   /* search36_0_0 -> 93 in the cache */
   /* search36_0 -> 108 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 108 },
      -1,
   } },

   /* replace36_0 -> 63 in the cache */
   /* replace36 -> 67 in the cache */

   /* ('f2f32(contract)', ('fexp2(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fexp2', 'a') */
   /* search37_0_0_0 -> 40 in the cache */
   /* search37_0_0 -> 101 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fexp2,
      -1, 0,
      { 101 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 114 },
      -1,
   } },

   /* replace37_0 -> 40 in the cache */
   /* replace37 -> 112 in the cache */

   /* ('f2f16(contract)', ('fexp2(is_used_once)', ('f2f32', 'a@16'))) => ('fexp2', 'a') */
   /* search38_0_0_0 -> 63 in the cache */
   /* search38_0_0 -> 93 in the cache */
   /* search38_0 -> 108 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 108 },
      -1,
   } },

   /* replace38_0 -> 63 in the cache */
   /* replace38 -> 67 in the cache */

   /* ('f2f32(contract)', ('fexp2(is_used_once)', ('f2f16', 'a@32'))) => ('fexp2', 'a') */
   /* search39_0_0_0 -> 40 in the cache */
   /* search39_0_0 -> 105 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fexp2,
      -1, 0,
      { 105 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 117 },
      -1,
   } },

   /* replace39_0 -> 40 in the cache */
   /* replace39 -> 112 in the cache */

   /* ('f2f16_rtz(contract)', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a') */
   /* search40_0_0_0 -> 63 in the cache */
   /* search40_0_0 -> 93 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flog2,
      -1, 0,
      { 93 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 119 },
      -1,
   } },

   /* replace40_0 -> 63 in the cache */
   /* replace40 -> 79 in the cache */

   /* ('f2f32(contract)', ('flog2(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('flog2', 'a') */
   /* search41_0_0_0 -> 40 in the cache */
   /* search41_0_0 -> 96 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flog2,
      -1, 0,
      { 96 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 121 },
      -1,
   } },

   /* replace41_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flog2,
      -1, 0,
      { 40 },
      -1,
   } },

   /* ('f2f16_rtne(contract)', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a') */
   /* search42_0_0_0 -> 63 in the cache */
   /* search42_0_0 -> 93 in the cache */
   /* search42_0 -> 119 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 119 },
      -1,
   } },

   /* replace42_0 -> 63 in the cache */
   /* replace42 -> 79 in the cache */

   /* ('f2f32(contract)', ('flog2(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('flog2', 'a') */
   /* search43_0_0_0 -> 40 in the cache */
   /* search43_0_0 -> 101 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flog2,
      -1, 0,
      { 101 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 125 },
      -1,
   } },

   /* replace43_0 -> 40 in the cache */
   /* replace43 -> 123 in the cache */

   /* ('f2f16(contract)', ('flog2(is_used_once)', ('f2f32', 'a@16'))) => ('flog2', 'a') */
   /* search44_0_0_0 -> 63 in the cache */
   /* search44_0_0 -> 93 in the cache */
   /* search44_0 -> 119 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 119 },
      -1,
   } },

   /* replace44_0 -> 63 in the cache */
   /* replace44 -> 79 in the cache */

   /* ('f2f32(contract)', ('flog2(is_used_once)', ('f2f16', 'a@32'))) => ('flog2', 'a') */
   /* search45_0_0_0 -> 40 in the cache */
   /* search45_0_0 -> 105 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flog2,
      -1, 0,
      { 105 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 128 },
      -1,
   } },

   /* replace45_0 -> 40 in the cache */
   /* replace45 -> 123 in the cache */

   /* ('f2f16_rtz(contract)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a') */
   /* search46_0_0_0 -> 63 in the cache */
   /* search46_0_0 -> 93 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frcp,
      -1, 0,
      { 93 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 130 },
      -1,
   } },

   /* replace46_0 -> 63 in the cache */
   /* replace46 -> 71 in the cache */

   /* ('f2f32(contract)', ('frcp(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('frcp', 'a') */
   /* search47_0_0_0 -> 40 in the cache */
   /* search47_0_0 -> 96 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frcp,
      -1, 0,
      { 96 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 132 },
      -1,
   } },

   /* replace47_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frcp,
      -1, 0,
      { 40 },
      -1,
   } },

   /* ('f2f16_rtne(contract)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a') */
   /* search48_0_0_0 -> 63 in the cache */
   /* search48_0_0 -> 93 in the cache */
   /* search48_0 -> 130 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 130 },
      -1,
   } },

   /* replace48_0 -> 63 in the cache */
   /* replace48 -> 71 in the cache */

   /* ('f2f32(contract)', ('frcp(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('frcp', 'a') */
   /* search49_0_0_0 -> 40 in the cache */
   /* search49_0_0 -> 101 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frcp,
      -1, 0,
      { 101 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 136 },
      -1,
   } },

   /* replace49_0 -> 40 in the cache */
   /* replace49 -> 134 in the cache */

   /* ('f2f16(contract)', ('frcp(is_used_once)', ('f2f32', 'a@16'))) => ('frcp', 'a') */
   /* search50_0_0_0 -> 63 in the cache */
   /* search50_0_0 -> 93 in the cache */
   /* search50_0 -> 130 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 130 },
      -1,
   } },

   /* replace50_0 -> 63 in the cache */
   /* replace50 -> 71 in the cache */

   /* ('f2f32(contract)', ('frcp(is_used_once)', ('f2f16', 'a@32'))) => ('frcp', 'a') */
   /* search51_0_0_0 -> 40 in the cache */
   /* search51_0_0 -> 105 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frcp,
      -1, 0,
      { 105 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 139 },
      -1,
   } },

   /* replace51_0 -> 40 in the cache */
   /* replace51 -> 134 in the cache */

   /* ('f2f16_rtz(contract)', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a') */
   /* search52_0_0_0 -> 63 in the cache */
   /* search52_0_0 -> 93 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frsq,
      -1, 0,
      { 93 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 141 },
      -1,
   } },

   /* replace52_0 -> 63 in the cache */
   /* replace52 -> 83 in the cache */

   /* ('f2f32(contract)', ('frsq(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('frsq', 'a') */
   /* search53_0_0_0 -> 40 in the cache */
   /* search53_0_0 -> 96 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frsq,
      -1, 0,
      { 96 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 143 },
      -1,
   } },

   /* replace53_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frsq,
      -1, 0,
      { 40 },
      -1,
   } },

   /* ('f2f16_rtne(contract)', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a') */
   /* search54_0_0_0 -> 63 in the cache */
   /* search54_0_0 -> 93 in the cache */
   /* search54_0 -> 141 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 141 },
      -1,
   } },

   /* replace54_0 -> 63 in the cache */
   /* replace54 -> 83 in the cache */

   /* ('f2f32(contract)', ('frsq(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('frsq', 'a') */
   /* search55_0_0_0 -> 40 in the cache */
   /* search55_0_0 -> 101 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frsq,
      -1, 0,
      { 101 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 147 },
      -1,
   } },

   /* replace55_0 -> 40 in the cache */
   /* replace55 -> 145 in the cache */

   /* ('f2f16(contract)', ('frsq(is_used_once)', ('f2f32', 'a@16'))) => ('frsq', 'a') */
   /* search56_0_0_0 -> 63 in the cache */
   /* search56_0_0 -> 93 in the cache */
   /* search56_0 -> 141 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 141 },
      -1,
   } },

   /* replace56_0 -> 63 in the cache */
   /* replace56 -> 83 in the cache */

   /* ('f2f32(contract)', ('frsq(is_used_once)', ('f2f16', 'a@32'))) => ('frsq', 'a') */
   /* search57_0_0_0 -> 40 in the cache */
   /* search57_0_0 -> 105 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_frsq,
      -1, 0,
      { 105 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 150 },
      -1,
   } },

   /* replace57_0 -> 40 in the cache */
   /* replace57 -> 145 in the cache */

   /* ('f2f16_rtz(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a') */
   /* search58_0_0_0 -> 63 in the cache */
   /* search58_0_0 -> 93 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin_normalized_2_pi,
      -1, 0,
      { 93 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 152 },
      -1,
   } },

   /* replace58_0 -> 63 in the cache */
   /* replace58 -> 87 in the cache */

   /* ('f2f32(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fsin_normalized_2_pi', 'a') */
   /* search59_0_0_0 -> 40 in the cache */
   /* search59_0_0 -> 96 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin_normalized_2_pi,
      -1, 0,
      { 96 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 154 },
      -1,
   } },

   /* replace59_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin_normalized_2_pi,
      -1, 0,
      { 40 },
      -1,
   } },

   /* ('f2f16_rtne(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a') */
   /* search60_0_0_0 -> 63 in the cache */
   /* search60_0_0 -> 93 in the cache */
   /* search60_0 -> 152 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 152 },
      -1,
   } },

   /* replace60_0 -> 63 in the cache */
   /* replace60 -> 87 in the cache */

   /* ('f2f32(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fsin_normalized_2_pi', 'a') */
   /* search61_0_0_0 -> 40 in the cache */
   /* search61_0_0 -> 101 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin_normalized_2_pi,
      -1, 0,
      { 101 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 158 },
      -1,
   } },

   /* replace61_0 -> 40 in the cache */
   /* replace61 -> 156 in the cache */

   /* ('f2f16(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f32', 'a@16'))) => ('fsin_normalized_2_pi', 'a') */
   /* search62_0_0_0 -> 63 in the cache */
   /* search62_0_0 -> 93 in the cache */
   /* search62_0 -> 152 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 152 },
      -1,
   } },

   /* replace62_0 -> 63 in the cache */
   /* replace62 -> 87 in the cache */

   /* ('f2f32(contract)', ('fsin_normalized_2_pi(is_used_once)', ('f2f16', 'a@32'))) => ('fsin_normalized_2_pi', 'a') */
   /* search63_0_0_0 -> 40 in the cache */
   /* search63_0_0 -> 105 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin_normalized_2_pi,
      -1, 0,
      { 105 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 161 },
      -1,
   } },

   /* replace63_0 -> 40 in the cache */
   /* replace63 -> 156 in the cache */

   /* ('f2f16_rtz(contract)', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a') */
   /* search64_0_0_0 -> 63 in the cache */
   /* search64_0_0 -> 93 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsqrt,
      -1, 0,
      { 93 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtz,
      -1, 0,
      { 163 },
      -1,
   } },

   /* replace64_0 -> 63 in the cache */
   /* replace64 -> 91 in the cache */

   /* ('f2f32(contract)', ('fsqrt(is_used_once)', ('f2f16_rtz', 'a@32'))) => ('fsqrt', 'a') */
   /* search65_0_0_0 -> 40 in the cache */
   /* search65_0_0 -> 96 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsqrt,
      -1, 0,
      { 96 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 165 },
      -1,
   } },

   /* replace65_0 -> 40 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsqrt,
      -1, 0,
      { 40 },
      -1,
   } },

   /* ('f2f16_rtne(contract)', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a') */
   /* search66_0_0_0 -> 63 in the cache */
   /* search66_0_0 -> 93 in the cache */
   /* search66_0 -> 163 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16_rtne,
      -1, 0,
      { 163 },
      -1,
   } },

   /* replace66_0 -> 63 in the cache */
   /* replace66 -> 91 in the cache */

   /* ('f2f32(contract)', ('fsqrt(is_used_once)', ('f2f16_rtne', 'a@32'))) => ('fsqrt', 'a') */
   /* search67_0_0_0 -> 40 in the cache */
   /* search67_0_0 -> 101 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsqrt,
      -1, 0,
      { 101 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 169 },
      -1,
   } },

   /* replace67_0 -> 40 in the cache */
   /* replace67 -> 167 in the cache */

   /* ('f2f16(contract)', ('fsqrt(is_used_once)', ('f2f32', 'a@16'))) => ('fsqrt', 'a') */
   /* search68_0_0_0 -> 63 in the cache */
   /* search68_0_0 -> 93 in the cache */
   /* search68_0 -> 163 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f16,
      -1, 0,
      { 163 },
      -1,
   } },

   /* replace68_0 -> 63 in the cache */
   /* replace68 -> 91 in the cache */

   /* ('f2f32(contract)', ('fsqrt(is_used_once)', ('f2f16', 'a@32'))) => ('fsqrt', 'a') */
   /* search69_0_0_0 -> 40 in the cache */
   /* search69_0_0 -> 105 in the cache */
   { .expression = {
      { nir_search_value_expression, 16 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsqrt,
      -1, 0,
      { 105 },
      1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_no_contract,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2f32,
      -1, 0,
      { 172 },
      -1,
   } },

   /* replace69_0 -> 40 in the cache */
   /* replace69 -> 167 in the cache */

};

UNUSED static const nir_search_expression_cond nak_nir_lower_algebraic_late_expression_cond[] = {
   is_only_used_by_iadd,
   is_used_once,
};

static const nir_search_variable_cond nak_nir_lower_algebraic_late_variable_cond[] = {
   (is_not_const),
};

static const struct transform nak_nir_lower_algebraic_late_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 2, 4, 1 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 5, 6, 1 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 7, 9, 1 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 10, 11, 1 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 21, 25, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 44, 46, 3 },
   { 48, 49, 3 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 29, 25, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 21, 25, 2 },
   { 29, 25, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 44, 46, 3 },
   { 48, 49, 3 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { 21, 25, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 21, 25, 2 },
   { 44, 46, 3 },
   { 48, 49, 3 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { 44, 46, 3 },
   { 48, 49, 3 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 52, 54, 4 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 57, 58, 4 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 61, 62, 4 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { 32, 35, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { 38, 39, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { 32, 35, 2 },
   { 38, 39, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { 21, 25, 2 },
   { 32, 35, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { 32, 35, 2 },
   { 44, 46, 3 },
   { 48, 49, 3 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 68, 67, 6 },
   { 116, 67, 5 },
   { 118, 112, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 111, 112, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 115, 112, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 72, 71, 6 },
   { 138, 71, 5 },
   { 140, 134, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 133, 134, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 137, 134, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 76, 75, 6 },
   { 104, 75, 5 },
   { 107, 99, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 98, 99, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 103, 99, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 80, 79, 6 },
   { 127, 79, 5 },
   { 129, 123, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 122, 123, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 126, 123, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 84, 83, 6 },
   { 149, 83, 5 },
   { 151, 145, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 144, 145, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 148, 145, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 88, 87, 6 },
   { 160, 87, 5 },
   { 162, 156, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 155, 156, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 159, 156, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 92, 91, 6 },
   { 171, 91, 5 },
   { 173, 167, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 166, 167, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 170, 167, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 66, 67, 5 },
   { 109, 67, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 70, 71, 5 },
   { 131, 71, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 74, 75, 5 },
   { 95, 75, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 78, 79, 5 },
   { 120, 79, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 82, 83, 5 },
   { 142, 83, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 86, 87, 5 },
   { 153, 87, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 90, 91, 5 },
   { 164, 91, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 113, 67, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 135, 71, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 100, 75, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 124, 79, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 146, 83, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 157, 87, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 168, 91, 5 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table nak_nir_lower_algebraic_late_pass_op_table[nir_num_search_ops] = {
   [nir_op_imin] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_imax] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
   [nir_op_umin] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         4,
      },
   },
   [nir_op_umax] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         5,
      },
   },
   [nir_op_iadd] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         0,
         2,
         3,
         4,
         5,
         0,
         0,
         0,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         2,
         2,
         2,
         6,
         7,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         3,
         3,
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
      
      .num_filtered_states = 8,
      .table = (const uint16_t []) {
      
         6,
         7,
         6,
         13,
         14,
         15,
         14,
         49,
         7,
         7,
         16,
         17,
         18,
         19,
         50,
         51,
         6,
         16,
         6,
         13,
         14,
         15,
         14,
         49,
         13,
         17,
         13,
         13,
         20,
         21,
         20,
         52,
         14,
         18,
         14,
         20,
         14,
         22,
         14,
         49,
         15,
         19,
         15,
         21,
         22,
         15,
         22,
         53,
         14,
         50,
         14,
         20,
         14,
         22,
         14,
         49,
         49,
         51,
         49,
         52,
         49,
         53,
         49,
         49,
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
         1,
         2,
         0,
         0,
         0,
         0,
         0,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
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
         2,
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
      
         8,
         23,
         24,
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
   [nir_op_vec2] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         0,
         0,
         0,
         0,
         25,
         0,
         0,
         0,
         0,
         26,
         0,
         0,
         0,
         0,
         27,
      },
   },
   [nir_search_op_f2f] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         5,
         6,
         7,
         8,
         9,
         10,
         11,
         12,
         13,
         14,
         15,
         16,
         17,
         18,
         19,
         20,
         21,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
      
      .num_filtered_states = 22,
      .table = (const uint16_t []) {
      
         10,
         54,
         55,
         56,
         57,
         58,
         59,
         60,
         61,
         62,
         63,
         64,
         65,
         66,
         67,
         68,
         69,
         70,
         71,
         72,
         73,
         74,
      },
   },
   [nir_op_f2f16_rtz] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         2,
         0,
         0,
         3,
         0,
         0,
         4,
         0,
         0,
         5,
         0,
         0,
         6,
         0,
         0,
         7,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
      
      .num_filtered_states = 8,
      .table = (const uint16_t []) {
      
         11,
         75,
         76,
         77,
         78,
         79,
         80,
         81,
      },
   },
   [nir_op_f2f16_rtne] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         2,
         0,
         0,
         3,
         0,
         0,
         4,
         0,
         0,
         5,
         0,
         0,
         6,
         0,
         0,
         7,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
      
      .num_filtered_states = 8,
      .table = (const uint16_t []) {
      
         12,
         82,
         83,
         84,
         85,
         86,
         87,
         88,
      },
   },
   [nir_op_fexp2] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         28,
         29,
         30,
      },
   },
   [nir_op_frcp] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         31,
         32,
         33,
      },
   },
   [nir_op_fcos_normalized_2_pi] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         34,
         35,
         36,
      },
   },
   [nir_op_flog2] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         37,
         38,
         39,
      },
   },
   [nir_op_frsq] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         40,
         41,
         42,
      },
   },
   [nir_op_fsin_normalized_2_pi] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         43,
         44,
         45,
      },
   },
   [nir_op_fsqrt] = {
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         1,
         2,
         2,
         2,
         2,
         2,
         2,
         2,
         3,
         3,
         3,
         3,
         3,
         3,
         3,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         46,
         47,
         48,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t nak_nir_lower_algebraic_late_transform_offsets[] = {
   0,
   0,
   1,
   3,
   5,
   7,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   9,
   11,
   13,
   16,
   18,
   21,
   23,
   26,
   29,
   33,
   0,
   0,
   37,
   39,
   41,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   43,
   46,
   49,
   53,
   57,
   62,
   66,
   68,
   70,
   74,
   76,
   78,
   82,
   84,
   86,
   90,
   92,
   94,
   98,
   100,
   102,
   106,
   108,
   110,
   114,
   116,
   118,
   121,
   124,
   127,
   130,
   133,
   136,
   139,
   141,
   143,
   145,
   147,
   149,
   151,
};

static const nir_algebraic_table nak_nir_lower_algebraic_late_table = {
   .transforms = nak_nir_lower_algebraic_late_transforms,
   .transform_offsets = nak_nir_lower_algebraic_late_transform_offsets,
   .pass_op_table = nak_nir_lower_algebraic_late_pass_op_table,
   .values = nak_nir_lower_algebraic_late_values,
   .expression_cond = nak_nir_lower_algebraic_late_expression_cond,
   .variable_cond = nak_nir_lower_algebraic_late_variable_cond,
};

bool
nak_nir_lower_algebraic_late(
   nir_shader *shader
   , const struct nak_compiler * nak
) {
   bool progress = false;
   bool condition_flags[7];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(174 == ARRAY_SIZE(nak_nir_lower_algebraic_late_values));
   condition_flags[0] = true;
   condition_flags[1] = nak->sm >= 70 && nak->sm < 73;
   condition_flags[2] = options->has_iadd3;
   condition_flags[3] = nak->sm >= 70;
   condition_flags[4] = nak->sm >= 86;
   condition_flags[5] = nak->sm >= 73;
   condition_flags[6] = nak->sm >= 73 && nir_is_rounding_mode_rtz(info->float_controls_execution_mode, 16);

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &nak_nir_lower_algebraic_late_table);
   }

   return progress;
}
