#include "compiler/r300_nir.h"
#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 2
 * transforms:
 *    ('fsin', 'a(needs_vs_trig_input_fixup)') => ('fsin', ('fadd', ('fmul', ('ffract', ('fadd', ('fmul', 'a', 0.15915494309189535), 0.5)), 6.283185307179586), -3.141592653589793))
 *    ('fcos', 'a(needs_vs_trig_input_fixup)') => ('fcos', ('fadd', ('fmul', ('ffract', ('fadd', ('fmul', 'a', 0.15915494309189535), 0.5)), 6.283185307179586), -3.141592653589793))
 */


static const nir_search_value_union r300_transform_vs_trig_input_values[] = {
   /* ('fsin', 'a(needs_vs_trig_input_fixup)') => ('fsin', ('fadd', ('fmul', ('ffract', ('fadd', ('fmul', 'a', 0.15915494309189535), 0.5)), 6.283185307179586), -3.141592653589793)) */
   { .variable = {
      { nir_search_value_variable, -1 },
      0, /* a */
      false,
      0,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin,
      -1, 0,
      { 0 },
      -1,
   } },

   { .variable = {
      { nir_search_value_variable, -1 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x3fc45f306dc9c883ull /* 0.15915494309189535 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      3, 1,
      { 2, 3 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x3fe0000000000000ull /* 0.5 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fadd,
      2, 2,
      { 4, 5 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ffract,
      -1, 2,
      { 6 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x401921fb54442d18ull /* 6.283185307179586 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 3,
      { 7, 8 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0xc00921fb54442d18ull /* -3.141592653589793 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fadd,
      0, 4,
      { 9, 10 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin,
      -1, 4,
      { 11 },
      -1,
   } },

   /* ('fcos', 'a(needs_vs_trig_input_fixup)') => ('fcos', ('fadd', ('fmul', ('ffract', ('fadd', ('fmul', 'a', 0.15915494309189535), 0.5)), 6.283185307179586), -3.141592653589793)) */
   /* search1_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos,
      -1, 0,
      { 0 },
      -1,
   } },

   /* replace1_0_0_0_0_0_0 -> 2 in the cache */
   /* replace1_0_0_0_0_0_1 -> 3 in the cache */
   /* replace1_0_0_0_0_0 -> 4 in the cache */
   /* replace1_0_0_0_0_1 -> 5 in the cache */
   /* replace1_0_0_0_0 -> 6 in the cache */
   /* replace1_0_0_0 -> 7 in the cache */
   /* replace1_0_0_1 -> 8 in the cache */
   /* replace1_0_0 -> 9 in the cache */
   /* replace1_0_1 -> 10 in the cache */
   /* replace1_0 -> 11 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos,
      -1, 4,
      { 11 },
      -1,
   } },

};


static const nir_search_variable_cond r300_transform_vs_trig_input_variable_cond[] = {
   (needs_vs_trig_input_fixup),
};

static const struct transform r300_transform_vs_trig_input_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 1, 12, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 13, 14, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_transform_vs_trig_input_pass_op_table[nir_num_search_ops] = {
   [nir_op_fsin] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_fcos] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_transform_vs_trig_input_transform_offsets[] = {
   0,
   0,
   1,
   3,
};

static const nir_algebraic_table r300_transform_vs_trig_input_table = {
   .transforms = r300_transform_vs_trig_input_transforms,
   .transform_offsets = r300_transform_vs_trig_input_transform_offsets,
   .pass_op_table = r300_transform_vs_trig_input_pass_op_table,
   .values = r300_transform_vs_trig_input_values,
   .expression_cond = NULL,
   .variable_cond = r300_transform_vs_trig_input_variable_cond,
};

bool
r300_transform_vs_trig_input(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(15 == ARRAY_SIZE(r300_transform_vs_trig_input_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_transform_vs_trig_input_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 2
 * transforms:
 *    ('fsin', 'a') => ('fsin', ('ffract', ('fmul', 'a', 0.15915494309189535)))
 *    ('fcos', 'a') => ('fcos', ('ffract', ('fmul', 'a', 0.15915494309189535)))
 */


static const nir_search_value_union r300_transform_fs_trig_input_values[] = {
   /* ('fsin', 'a') => ('fsin', ('ffract', ('fmul', 'a', 0.15915494309189535))) */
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
      nir_op_fsin,
      -1, 0,
      { 0 },
      -1,
   } },

   /* replace2_0_0_0 -> 0 in the cache */
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x3fc45f306dc9c883ull /* 0.15915494309189535 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      0, 1,
      { 0, 2 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ffract,
      -1, 1,
      { 3 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsin,
      -1, 1,
      { 4 },
      -1,
   } },

   /* ('fcos', 'a') => ('fcos', ('ffract', ('fmul', 'a', 0.15915494309189535))) */
   /* search3_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos,
      -1, 0,
      { 0 },
      -1,
   } },

   /* replace3_0_0_0 -> 0 in the cache */
   /* replace3_0_0_1 -> 2 in the cache */
   /* replace3_0_0 -> 3 in the cache */
   /* replace3_0 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcos,
      -1, 1,
      { 4 },
      -1,
   } },

};



static const struct transform r300_transform_fs_trig_input_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 1, 5, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 6, 7, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_transform_fs_trig_input_pass_op_table[nir_num_search_ops] = {
   [nir_op_fsin] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_fcos] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_transform_fs_trig_input_transform_offsets[] = {
   0,
   0,
   1,
   3,
};

static const nir_algebraic_table r300_transform_fs_trig_input_table = {
   .transforms = r300_transform_fs_trig_input_transforms,
   .transform_offsets = r300_transform_fs_trig_input_transform_offsets,
   .pass_op_table = r300_transform_fs_trig_input_pass_op_table,
   .values = r300_transform_fs_trig_input_values,
   .expression_cond = NULL,
   .variable_cond = NULL,
};

bool
r300_transform_fs_trig_input(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(8 == ARRAY_SIZE(r300_transform_fs_trig_input_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_transform_fs_trig_input_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 3
 * transforms:
 *    ('f2i32', ('fadd', 'a', ('fmul', ('fadd', ('b2f', ('!flt', 0.0, 'a')), ('fneg', ('b2f', ('!flt', 'a', 0.0)))), 0.5))) => ('f2i32', ('fround_even', 'a'))
 *    ('f2i32', ('fmad', ('fadd', ('b2f', ('!flt', 0.0, 'a')), ('fneg', ('b2f', ('!flt', 'a', 0.0)))), 0.5, 'a')) => ('f2i32', ('fround_even', 'a'))
 *    ('fmul', ('fadd', ('fadd', ('fabs', 'a'), 0.5), ('fneg', ('ffract', ('fadd', ('fabs', 'a'), 0.5)))), ('fadd', ('b2f', ('!flt', 0.0, 'a')), ('fneg', ('b2f', ('!flt', 'a', 0.0))))) => ('fround_even', 'a')
 */


static const nir_search_value_union r300_nir_fuse_fround_d3d9_values[] = {
   /* ('f2i32', ('fadd', 'a', ('fmul', ('fadd', ('b2f', ('!flt', 0.0, 'a')), ('fneg', ('b2f', ('!flt', 'a', 0.0)))), 0.5))) => ('f2i32', ('fround_even', 'a')) */
   { .variable = {
      { nir_search_value_variable, -1 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x0ull /* 0.0 */ },
   } },
   /* search4_0_1_0_0_0_1 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_exact,
      false,
      -1,
      nir_op_flt,
      -1, 0,
      { 1, 0 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_search_op_b2f,
      -1, 0,
      { 2 },
      -1,
   } },
   /* search4_0_1_0_1_0_0_0 -> 0 in the cache */
   /* search4_0_1_0_1_0_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_exact,
      true,
      -1,
      nir_op_flt,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_search_op_b2f,
      -1, 0,
      { 4 },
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
      { 5 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      2, 1,
      { 3, 6 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x3fe0000000000000ull /* 0.5 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 2,
      { 7, 8 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 3,
      { 0, 9 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2i32,
      -1, 3,
      { 10 },
      -1,
   } },

   /* replace4_0_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fround_even,
      -1, 0,
      { 0 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2i32,
      -1, 0,
      { 12 },
      -1,
   } },

   /* ('f2i32', ('fmad', ('fadd', ('b2f', ('!flt', 0.0, 'a')), ('fneg', ('b2f', ('!flt', 'a', 0.0)))), 0.5, 'a')) => ('f2i32', ('fround_even', 'a')) */
   /* search5_0_0_0_0_0 -> 1 in the cache */
   /* search5_0_0_0_0_1 -> 0 in the cache */
   /* search5_0_0_0_0 -> 2 in the cache */
   /* search5_0_0_0 -> 3 in the cache */
   /* search5_0_0_1_0_0_0 -> 0 in the cache */
   /* search5_0_0_1_0_0_1 -> 1 in the cache */
   /* search5_0_0_1_0_0 -> 4 in the cache */
   /* search5_0_0_1_0 -> 5 in the cache */
   /* search5_0_0_1 -> 6 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      1, 1,
      { 3, 6 },
      -1,
   } },
   /* search5_0_1 -> 8 in the cache */
   /* search5_0_2 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmad,
      0, 2,
      { 14, 8, 0 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_f2i32,
      -1, 2,
      { 15 },
      -1,
   } },

   /* replace5_0_0 -> 0 in the cache */
   /* replace5_0 -> 12 in the cache */
   /* replace5 -> 13 in the cache */

   /* ('fmul', ('fadd', ('fadd', ('fabs', 'a'), 0.5), ('fneg', ('ffract', ('fadd', ('fabs', 'a'), 0.5)))), ('fadd', ('b2f', ('!flt', 0.0, 'a')), ('fneg', ('b2f', ('!flt', 'a', 0.0))))) => ('fround_even', 'a') */
   /* search6_0_0_0_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fabs,
      -1, 0,
      { 0 },
      -1,
   } },
   /* search6_0_0_1 -> 8 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fadd,
      2, 1,
      { 17, 8 },
      -1,
   } },
   /* search6_0_1_0_0_0_0 -> 0 in the cache */
   /* search6_0_1_0_0_0 -> 17 in the cache */
   /* search6_0_1_0_0_1 -> 8 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fadd,
      3, 1,
      { 17, 8 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ffract,
      -1, 1,
      { 19 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 1,
      { 20 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      1, 3,
      { 18, 21 },
      -1,
   } },
   /* search6_1_0_0_0 -> 1 in the cache */
   /* search6_1_0_0_1 -> 0 in the cache */
   /* search6_1_0_0 -> 2 in the cache */
   /* search6_1_0 -> 3 in the cache */
   /* search6_1_1_0_0_0 -> 0 in the cache */
   /* search6_1_1_0_0_1 -> 1 in the cache */
   /* search6_1_1_0_0 -> 4 in the cache */
   /* search6_1_1_0 -> 5 in the cache */
   /* search6_1_1 -> 6 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      4, 1,
      { 3, 6 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 5,
      { 22, 23 },
      -1,
   } },

   /* replace6_0 -> 0 in the cache */
   /* replace6 -> 12 in the cache */

};



static const struct transform r300_nir_fuse_fround_d3d9_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 16, 13, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 24, 12, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 11, 13, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_fuse_fround_d3d9_pass_op_table[nir_num_search_ops] = {
   [nir_search_op_f2i] = {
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
         1,
         0,
         2,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         0,
         18,
         20,
      },
   },
   [nir_op_fadd] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         2,
         0,
         3,
         3,
         4,
         5,
         0,
         0,
         6,
         7,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 8,
      .table = (const uint16_t []) {
      
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         17,
         0,
         0,
         9,
         0,
         0,
         0,
         0,
         17,
         0,
         9,
         0,
         0,
         0,
         0,
         0,
         17,
         0,
         0,
         0,
         0,
         0,
         12,
         0,
         17,
         0,
         0,
         0,
         0,
         0,
         0,
         16,
         17,
         0,
         0,
         0,
         12,
         0,
         0,
         0,
         17,
         0,
         0,
         0,
         0,
         16,
         0,
         0,
         17,
         17,
         17,
         17,
         17,
         17,
         17,
         17,
         17,
      },
   },
   [nir_op_fmul] = {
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
         2,
         0,
         0,
         0,
         3,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         0,
         0,
         0,
         0,
         0,
         14,
         0,
         0,
         14,
         0,
         19,
         0,
         0,
         19,
         0,
      },
   },
   [nir_search_op_b2f] = {
      .filter = (const uint16_t []) {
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
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         6,
         7,
         8,
      },
   },
   [nir_op_flt] = {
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
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         2,
         3,
         4,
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
         1,
         0,
         1,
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
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         0,
         10,
         13,
      },
   },
   [nir_op_fmad] = {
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
         2,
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         15,
         15,
         15,
         0,
         0,
         0,
         15,
         15,
         15,
         0,
         0,
         0,
      },
   },
   [nir_op_fabs] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         5,
      },
   },
   [nir_op_ffract] = {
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
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         11,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_fuse_fround_d3d9_transform_offsets[] = {
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
   0,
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
   3,
   5,
};

static const nir_algebraic_table r300_nir_fuse_fround_d3d9_table = {
   .transforms = r300_nir_fuse_fround_d3d9_transforms,
   .transform_offsets = r300_nir_fuse_fround_d3d9_transform_offsets,
   .pass_op_table = r300_nir_fuse_fround_d3d9_pass_op_table,
   .values = r300_nir_fuse_fround_d3d9_values,
   .expression_cond = NULL,
   .variable_cond = NULL,
};

bool
r300_nir_fuse_fround_d3d9(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(25 == ARRAY_SIZE(r300_nir_fuse_fround_d3d9_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_fuse_fround_d3d9_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 8
 * transforms:
 *    ('bcsel@32(is_only_used_as_float)', ('feq', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('seq', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('seq', 'a', 'b'))))
 *    ('bcsel@32(is_only_used_as_float)', ('fneu', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('sne', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('sne', 'a', 'b'))))
 *    ('bcsel@32(is_only_used_as_float)', ('flt', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('slt', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('slt', 'a', 'b'))))
 *    ('bcsel@32(is_only_used_as_float)', ('fge', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('sge', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('sge', 'a', 'b'))))
 *    ('bcsel@32(is_only_used_as_float)', ('feq', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('seq', 'a', 'b'), 'c', 'd')
 *    ('bcsel@32(is_only_used_as_float)', ('fneu', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('sne', 'a', 'b'), 'c', 'd')
 *    ('bcsel@32(is_only_used_as_float)', ('flt', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('slt', 'a', 'b'), 'c', 'd')
 *    ('bcsel@32(is_only_used_as_float)', ('fge', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('sge', 'a', 'b'), 'c', 'd')
 */


static const nir_search_value_union r300_nir_lower_bool_to_float_values[] = {
   /* ('bcsel@32(is_only_used_as_float)', ('feq', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('seq', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('seq', 'a', 'b')))) */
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
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_feq,
      0, 1,
      { 0, 1 },
      -1,
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      2, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      3, /* d */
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
      nir_op_bcsel,
      -1, 1,
      { 2, 3, 4 },
      0,
   } },

   /* replace7_0_0 -> 3 in the cache */
   /* replace7_0_1_0 -> 0 in the cache */
   /* replace7_0_1_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_seq,
      2, 1,
      { 0, 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      1, 2,
      { 3, 6 },
      -1,
   } },
   /* replace7_1_0 -> 4 in the cache */
   /* replace7_1_1_0 -> 4 in the cache */
   /* replace7_1_1_1_0 -> 0 in the cache */
   /* replace7_1_1_1_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_seq,
      4, 1,
      { 0, 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      3, 2,
      { 4, 8 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsub,
      -1, 2,
      { 4, 9 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 5,
      { 7, 10 },
      -1,
   } },

   /* ('bcsel@32(is_only_used_as_float)', ('fneu', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('sne', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('sne', 'a', 'b')))) */
   /* search8_0_0 -> 0 in the cache */
   /* search8_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneu,
      0, 1,
      { 0, 1 },
      -1,
   } },
   /* search8_1 -> 3 in the cache */
   /* search8_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 1,
      { 12, 3, 4 },
      0,
   } },

   /* replace8_0_0 -> 3 in the cache */
   /* replace8_0_1_0 -> 0 in the cache */
   /* replace8_0_1_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sne,
      2, 1,
      { 0, 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      1, 2,
      { 3, 14 },
      -1,
   } },
   /* replace8_1_0 -> 4 in the cache */
   /* replace8_1_1_0 -> 4 in the cache */
   /* replace8_1_1_1_0 -> 0 in the cache */
   /* replace8_1_1_1_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sne,
      4, 1,
      { 0, 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      3, 2,
      { 4, 16 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsub,
      -1, 2,
      { 4, 17 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 5,
      { 15, 18 },
      -1,
   } },

   /* ('bcsel@32(is_only_used_as_float)', ('flt', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('slt', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('slt', 'a', 'b')))) */
   /* search9_0_0 -> 0 in the cache */
   /* search9_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flt,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* search9_1 -> 3 in the cache */
   /* search9_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 20, 3, 4 },
      0,
   } },

   /* replace9_0_0 -> 3 in the cache */
   /* replace9_0_1_0 -> 0 in the cache */
   /* replace9_0_1_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_slt,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      1, 1,
      { 3, 22 },
      -1,
   } },
   /* replace9_1_0 -> 4 in the cache */
   /* replace9_1_1_0 -> 4 in the cache */
   /* replace9_1_1_1_0 -> 0 in the cache */
   /* replace9_1_1_1_1 -> 1 in the cache */
   /* replace9_1_1_1 -> 22 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      2, 1,
      { 4, 22 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsub,
      -1, 1,
      { 4, 24 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 3,
      { 23, 25 },
      -1,
   } },

   /* ('bcsel@32(is_only_used_as_float)', ('fge', 'a@32', 'b@32'), 'c', 'd') => ('fadd', ('fmul', 'c', ('sge', 'a', 'b')), ('fsub', 'd', ('fmul', 'd', ('sge', 'a', 'b')))) */
   /* search10_0_0 -> 0 in the cache */
   /* search10_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fge,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* search10_1 -> 3 in the cache */
   /* search10_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 27, 3, 4 },
      0,
   } },

   /* replace10_0_0 -> 3 in the cache */
   /* replace10_0_1_0 -> 0 in the cache */
   /* replace10_0_1_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sge,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      1, 1,
      { 3, 29 },
      -1,
   } },
   /* replace10_1_0 -> 4 in the cache */
   /* replace10_1_1_0 -> 4 in the cache */
   /* replace10_1_1_1_0 -> 0 in the cache */
   /* replace10_1_1_1_1 -> 1 in the cache */
   /* replace10_1_1_1 -> 29 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      2, 1,
      { 4, 29 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fsub,
      -1, 1,
      { 4, 31 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 3,
      { 30, 32 },
      -1,
   } },

   /* ('bcsel@32(is_only_used_as_float)', ('feq', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('seq', 'a', 'b'), 'c', 'd') */
   /* search11_0_0 -> 0 in the cache */
   /* search11_0_1 -> 1 in the cache */
   /* search11_0 -> 2 in the cache */
   /* search11_1 -> 3 in the cache */
   /* search11_2 -> 4 in the cache */
   /* search11 -> 5 in the cache */

   /* replace11_0_0 -> 0 in the cache */
   /* replace11_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_seq,
      0, 1,
      { 0, 1 },
      -1,
   } },
   /* replace11_1 -> 3 in the cache */
   /* replace11_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel,
      -1, 1,
      { 34, 3, 4 },
      -1,
   } },

   /* ('bcsel@32(is_only_used_as_float)', ('fneu', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('sne', 'a', 'b'), 'c', 'd') */
   /* search12_0_0 -> 0 in the cache */
   /* search12_0_1 -> 1 in the cache */
   /* search12_0 -> 12 in the cache */
   /* search12_1 -> 3 in the cache */
   /* search12_2 -> 4 in the cache */
   /* search12 -> 13 in the cache */

   /* replace12_0_0 -> 0 in the cache */
   /* replace12_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sne,
      0, 1,
      { 0, 1 },
      -1,
   } },
   /* replace12_1 -> 3 in the cache */
   /* replace12_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel,
      -1, 1,
      { 36, 3, 4 },
      -1,
   } },

   /* ('bcsel@32(is_only_used_as_float)', ('flt', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('slt', 'a', 'b'), 'c', 'd') */
   /* search13_0_0 -> 0 in the cache */
   /* search13_0_1 -> 1 in the cache */
   /* search13_0 -> 20 in the cache */
   /* search13_1 -> 3 in the cache */
   /* search13_2 -> 4 in the cache */
   /* search13 -> 21 in the cache */

   /* replace13_0_0 -> 0 in the cache */
   /* replace13_0_1 -> 1 in the cache */
   /* replace13_0 -> 22 in the cache */
   /* replace13_1 -> 3 in the cache */
   /* replace13_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel,
      -1, 0,
      { 22, 3, 4 },
      -1,
   } },

   /* ('bcsel@32(is_only_used_as_float)', ('fge', 'a@32', 'b@32'), 'c', 'd') => ('fcsel', ('sge', 'a', 'b'), 'c', 'd') */
   /* search14_0_0 -> 0 in the cache */
   /* search14_0_1 -> 1 in the cache */
   /* search14_0 -> 27 in the cache */
   /* search14_1 -> 3 in the cache */
   /* search14_2 -> 4 in the cache */
   /* search14 -> 28 in the cache */

   /* replace14_0_0 -> 0 in the cache */
   /* replace14_0_1 -> 1 in the cache */
   /* replace14_0 -> 29 in the cache */
   /* replace14_1 -> 3 in the cache */
   /* replace14_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel,
      -1, 0,
      { 29, 3, 4 },
      -1,
   } },

};

UNUSED static const nir_search_expression_cond r300_nir_lower_bool_to_float_expression_cond[] = {
   is_only_used_as_float,
};


static const struct transform r300_nir_lower_bool_to_float_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 5, 11, 1 },
   { 5, 35, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 13, 19, 1 },
   { 13, 37, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 21, 26, 1 },
   { 21, 38, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 28, 33, 1 },
   { 28, 39, 2 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_lower_bool_to_float_pass_op_table[nir_num_search_ops] = {
   [nir_op_bcsel] = {
      .filter = (const uint16_t []) {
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
      },
      
      .num_filtered_states = 5,
      .table = (const uint16_t []) {
      
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
      },
   },
   [nir_op_feq] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_fneu] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
   [nir_op_flt] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         4,
      },
   },
   [nir_op_fge] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         5,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_lower_bool_to_float_transform_offsets[] = {
   0,
   0,
   0,
   0,
   0,
   0,
   1,
   4,
   7,
   10,
};

static const nir_algebraic_table r300_nir_lower_bool_to_float_table = {
   .transforms = r300_nir_lower_bool_to_float_transforms,
   .transform_offsets = r300_nir_lower_bool_to_float_transform_offsets,
   .pass_op_table = r300_nir_lower_bool_to_float_pass_op_table,
   .values = r300_nir_lower_bool_to_float_values,
   .expression_cond = r300_nir_lower_bool_to_float_expression_cond,
   .variable_cond = NULL,
};

bool
r300_nir_lower_bool_to_float(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[3];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(40 == ARRAY_SIZE(r300_nir_lower_bool_to_float_values));
   condition_flags[0] = true;
   condition_flags[1] = !options->has_fused_comp_and_csel;
   condition_flags[2] = options->has_fused_comp_and_csel;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_lower_bool_to_float_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 8
 * transforms:
 *    ('bcsel@32(r300_is_only_used_as_float)', ('feq', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 'c', 'd')
 *    ('bcsel@32(r300_is_only_used_as_float)', ('fneu', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 'd', 'c')
 *    ('bcsel@32(r300_is_only_used_as_float)', ('flt', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 'd', 'c')
 *    ('bcsel@32(r300_is_only_used_as_float)', ('fge', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 'c', 'd')
 *    ('b2f32', ('feq', 'a@32', 'b@32')) => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 1.0, 0.0)
 *    ('b2f32', ('fneu', 'a@32', 'b@32')) => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 0.0, 1.0)
 *    ('b2f32', ('flt', 'a@32', 'b@32')) => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 0.0, 1.0)
 *    ('b2f32', ('fge', 'a@32', 'b@32')) => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 1.0, 0.0)
 */


static const nir_search_value_union r300_nir_lower_bool_to_float_fs_values[] = {
   /* ('bcsel@32(r300_is_only_used_as_float)', ('feq', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 'c', 'd') */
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
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_feq,
      0, 1,
      { 0, 1 },
      -1,
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      2, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      3, /* d */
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
      nir_op_bcsel,
      -1, 1,
      { 2, 3, 4 },
      0,
   } },

   /* replace15_0_0_0_0 -> 0 in the cache */
   /* replace15_0_0_0_1_0 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 0, 6 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fabs,
      -1, 1,
      { 7 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 1,
      { 8 },
      -1,
   } },
   /* replace15_1 -> 3 in the cache */
   /* replace15_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 9, 3, 4 },
      -1,
   } },

   /* ('bcsel@32(r300_is_only_used_as_float)', ('fneu', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 'd', 'c') */
   /* search16_0_0 -> 0 in the cache */
   /* search16_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneu,
      0, 1,
      { 0, 1 },
      -1,
   } },
   /* search16_1 -> 3 in the cache */
   /* search16_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 1,
      { 11, 3, 4 },
      0,
   } },

   /* replace16_0_0_0_0 -> 0 in the cache */
   /* replace16_0_0_0_1_0 -> 1 in the cache */
   /* replace16_0_0_0_1 -> 6 in the cache */
   /* replace16_0_0_0 -> 7 in the cache */
   /* replace16_0_0 -> 8 in the cache */
   /* replace16_0 -> 9 in the cache */
   /* replace16_1 -> 4 in the cache */
   /* replace16_2 -> 3 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 9, 4, 3 },
      -1,
   } },

   /* ('bcsel@32(r300_is_only_used_as_float)', ('flt', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 'd', 'c') */
   /* search17_0_0 -> 0 in the cache */
   /* search17_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flt,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* search17_1 -> 3 in the cache */
   /* search17_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 14, 3, 4 },
      0,
   } },

   /* replace17_0_0 -> 0 in the cache */
   /* replace17_0_1_0 -> 1 in the cache */
   /* replace17_0_1 -> 6 in the cache */
   /* replace17_0 -> 7 in the cache */
   /* replace17_1 -> 4 in the cache */
   /* replace17_2 -> 3 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 7, 4, 3 },
      -1,
   } },

   /* ('bcsel@32(r300_is_only_used_as_float)', ('fge', 'a@32', 'b@32'), 'c', 'd') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 'c', 'd') */
   /* search18_0_0 -> 0 in the cache */
   /* search18_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fge,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* search18_1 -> 3 in the cache */
   /* search18_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_bcsel,
      -1, 0,
      { 17, 3, 4 },
      0,
   } },

   /* replace18_0_0 -> 0 in the cache */
   /* replace18_0_1_0 -> 1 in the cache */
   /* replace18_0_1 -> 6 in the cache */
   /* replace18_0 -> 7 in the cache */
   /* replace18_1 -> 3 in the cache */
   /* replace18_2 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 7, 3, 4 },
      -1,
   } },

   /* ('b2f32', ('feq', 'a@32', 'b@32')) => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 1.0, 0.0) */
   /* search19_0_0 -> 0 in the cache */
   /* search19_0_1 -> 1 in the cache */
   /* search19_0 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f32,
      -1, 1,
      { 2 },
      -1,
   } },

   /* replace19_0_0_0_0 -> 0 in the cache */
   /* replace19_0_0_0_1_0 -> 1 in the cache */
   /* replace19_0_0_0_1 -> 6 in the cache */
   /* replace19_0_0_0 -> 7 in the cache */
   /* replace19_0_0 -> 8 in the cache */
   /* replace19_0 -> 9 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0x3ff0000000000000ull /* 1.0 */ },
   } },
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0x0ull /* 0.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 9, 21, 22 },
      -1,
   } },

   /* ('b2f32', ('fneu', 'a@32', 'b@32')) => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 0.0, 1.0) */
   /* search20_0_0 -> 0 in the cache */
   /* search20_0_1 -> 1 in the cache */
   /* search20_0 -> 11 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f32,
      -1, 1,
      { 11 },
      -1,
   } },

   /* replace20_0_0_0_0 -> 0 in the cache */
   /* replace20_0_0_0_1_0 -> 1 in the cache */
   /* replace20_0_0_0_1 -> 6 in the cache */
   /* replace20_0_0_0 -> 7 in the cache */
   /* replace20_0_0 -> 8 in the cache */
   /* replace20_0 -> 9 in the cache */
   /* replace20_1 -> 22 in the cache */
   /* replace20_2 -> 21 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 9, 22, 21 },
      -1,
   } },

   /* ('b2f32', ('flt', 'a@32', 'b@32')) => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 0.0, 1.0) */
   /* search21_0_0 -> 0 in the cache */
   /* search21_0_1 -> 1 in the cache */
   /* search21_0 -> 14 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f32,
      -1, 0,
      { 14 },
      -1,
   } },

   /* replace21_0_0 -> 0 in the cache */
   /* replace21_0_1_0 -> 1 in the cache */
   /* replace21_0_1 -> 6 in the cache */
   /* replace21_0 -> 7 in the cache */
   /* replace21_1 -> 22 in the cache */
   /* replace21_2 -> 21 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 7, 22, 21 },
      -1,
   } },

   /* ('b2f32', ('fge', 'a@32', 'b@32')) => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 1.0, 0.0) */
   /* search22_0_0 -> 0 in the cache */
   /* search22_0_1 -> 1 in the cache */
   /* search22_0 -> 17 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_b2f32,
      -1, 0,
      { 17 },
      -1,
   } },

   /* replace22_0_0 -> 0 in the cache */
   /* replace22_0_1_0 -> 1 in the cache */
   /* replace22_0_1 -> 6 in the cache */
   /* replace22_0 -> 7 in the cache */
   /* replace22_1 -> 21 in the cache */
   /* replace22_2 -> 22 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 7, 21, 22 },
      -1,
   } },

};

UNUSED static const nir_search_expression_cond r300_nir_lower_bool_to_float_fs_expression_cond[] = {
   r300_is_only_used_as_float,
};


static const struct transform r300_nir_lower_bool_to_float_fs_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 5, 10, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 12, 13, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 15, 16, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 18, 19, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 20, 23, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 24, 25, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 26, 27, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 28, 29, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_lower_bool_to_float_fs_pass_op_table[nir_num_search_ops] = {
   [nir_op_bcsel] = {
      .filter = (const uint16_t []) {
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
      },
      
      .num_filtered_states = 5,
      .table = (const uint16_t []) {
      
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         6,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         7,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         8,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
         9,
      },
   },
   [nir_op_feq] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_fneu] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
   [nir_op_flt] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         4,
      },
   },
   [nir_op_fge] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         5,
      },
   },
   [nir_search_op_b2f] = {
      .filter = (const uint16_t []) {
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
      },
      
      .num_filtered_states = 5,
      .table = (const uint16_t []) {
      
         0,
         10,
         11,
         12,
         13,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_lower_bool_to_float_fs_transform_offsets[] = {
   0,
   0,
   0,
   0,
   0,
   0,
   1,
   3,
   5,
   7,
   9,
   11,
   13,
   15,
};

static const nir_algebraic_table r300_nir_lower_bool_to_float_fs_table = {
   .transforms = r300_nir_lower_bool_to_float_fs_transforms,
   .transform_offsets = r300_nir_lower_bool_to_float_fs_transform_offsets,
   .pass_op_table = r300_nir_lower_bool_to_float_fs_pass_op_table,
   .values = r300_nir_lower_bool_to_float_fs_values,
   .expression_cond = r300_nir_lower_bool_to_float_fs_expression_cond,
   .variable_cond = NULL,
};

bool
r300_nir_lower_bool_to_float_fs(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(30 == ARRAY_SIZE(r300_nir_lower_bool_to_float_fs_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_lower_bool_to_float_fs_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 17
 * transforms:
 *    ('fadd', ('fneg', 'a'), 1.0) => ('fadd', 1.0, ('fneg', 'a'))
 *    ('fadd', 'a', -1.0) => ('fneg', ('fadd', 1.0, ('fneg', 'a')))
 *    ('fadd', -1.0, 'a') => ('fneg', ('fadd', 1.0, ('fneg', 'a')))
 *    ('fmad', 2.0, ('fneg', 'a'), 1.0) => ('fmad', ('fneg', 'a'), 2.0, 1.0)
 *    ('fmad', 'a', -2.0, 1.0) => ('fmad', ('fneg', 'a'), 2.0, 1.0)
 *    ('fmad', -2.0, 'a', 1.0) => ('fmad', ('fneg', 'a'), 2.0, 1.0)
 *    ('fmad', 2.0, 'a', -1.0) => ('fneg', ('fmad', ('fneg', 'a'), 2.0, 1.0))
 *    ('fmad', 'a', 2.0, -1.0) => ('fneg', ('fmad', ('fneg', 'a'), 2.0, 1.0))
 *    ('fmul', 'a(is_ubo_or_input)', 2.0) => ('fadd', 'a', 'a')
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 2.0)) => ('fmul', 2.0, ('fmul', 'a', 'b'))
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 4.0)) => ('fmul', 4.0, ('fmul', 'a', 'b'))
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 8.0)) => ('fmul', 8.0, ('fmul', 'a', 'b'))
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 16.0)) => ('fmul', 16.0, ('fmul', 'a', 'b'))
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.5)) => ('fmul', 0.5, ('fmul', 'a', 'b'))
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.25)) => ('fmul', 0.25, ('fmul', 'a', 'b'))
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.125)) => ('fmul', 0.125, ('fmul', 'a', 'b'))
 *    ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.0625)) => ('fmul', 0.0625, ('fmul', 'a', 'b'))
 */


static const nir_search_value_union r300_nir_prepare_presubtract_values[] = {
   /* ('fadd', ('fneg', 'a'), 1.0) => ('fadd', 1.0, ('fneg', 'a')) */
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
      nir_op_fneg,
      -1, 0,
      { 0 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x3ff0000000000000ull /* 1.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fadd,
      0, 1,
      { 1, 2 },
      -1,
   } },

   /* replace23_0 -> 2 in the cache */
   /* replace23_1_0 -> 0 in the cache */
   /* replace23_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 2, 1 },
      -1,
   } },

   /* ('fadd', 'a', -1.0) => ('fneg', ('fadd', 1.0, ('fneg', 'a'))) */
   /* search24_0 -> 0 in the cache */
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0xbff0000000000000ull /* -1.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fadd,
      0, 1,
      { 0, 5 },
      -1,
   } },

   /* replace24_0_0 -> 2 in the cache */
   /* replace24_0_1_0 -> 0 in the cache */
   /* replace24_0_1 -> 1 in the cache */
   /* replace24_0 -> 4 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 1,
      { 4 },
      -1,
   } },

   /* ('fadd', -1.0, 'a') => ('fneg', ('fadd', 1.0, ('fneg', 'a'))) */
   /* search25_0 -> 5 in the cache */
   /* search25_1 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 5, 0 },
      -1,
   } },

   /* replace25_0_0 -> 2 in the cache */
   /* replace25_0_1_0 -> 0 in the cache */
   /* replace25_0_1 -> 1 in the cache */
   /* replace25_0 -> 4 in the cache */
   /* replace25 -> 7 in the cache */

   /* ('fmad', 2.0, ('fneg', 'a'), 1.0) => ('fmad', ('fneg', 'a'), 2.0, 1.0) */
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x4000000000000000ull /* 2.0 */ },
   } },
   /* search26_1_0 -> 0 in the cache */
   /* search26_1 -> 1 in the cache */
   /* search26_2 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 1,
      { 9, 1, 2 },
      -1,
   } },

   /* replace26_0_0 -> 0 in the cache */
   /* replace26_0 -> 1 in the cache */
   /* replace26_1 -> 9 in the cache */
   /* replace26_2 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmad,
      0, 1,
      { 1, 9, 2 },
      -1,
   } },

   /* ('fmad', 'a', -2.0, 1.0) => ('fmad', ('fneg', 'a'), 2.0, 1.0) */
   /* search27_0 -> 0 in the cache */
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0xc000000000000000ull /* -2.0 */ },
   } },
   /* search27_2 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmad,
      0, 1,
      { 0, 12, 2 },
      -1,
   } },

   /* replace27_0_0 -> 0 in the cache */
   /* replace27_0 -> 1 in the cache */
   /* replace27_1 -> 9 in the cache */
   /* replace27_2 -> 2 in the cache */
   /* replace27 -> 11 in the cache */

   /* ('fmad', -2.0, 'a', 1.0) => ('fmad', ('fneg', 'a'), 2.0, 1.0) */
   /* search28_0 -> 12 in the cache */
   /* search28_1 -> 0 in the cache */
   /* search28_2 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 1,
      { 12, 0, 2 },
      -1,
   } },

   /* replace28_0_0 -> 0 in the cache */
   /* replace28_0 -> 1 in the cache */
   /* replace28_1 -> 9 in the cache */
   /* replace28_2 -> 2 in the cache */
   /* replace28 -> 11 in the cache */

   /* ('fmad', 2.0, 'a', -1.0) => ('fneg', ('fmad', ('fneg', 'a'), 2.0, 1.0)) */
   /* search29_0 -> 9 in the cache */
   /* search29_1 -> 0 in the cache */
   /* search29_2 -> 5 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 1,
      { 9, 0, 5 },
      -1,
   } },

   /* replace29_0_0_0 -> 0 in the cache */
   /* replace29_0_0 -> 1 in the cache */
   /* replace29_0_1 -> 9 in the cache */
   /* replace29_0_2 -> 2 in the cache */
   /* replace29_0 -> 11 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 1,
      { 11 },
      -1,
   } },

   /* ('fmad', 'a', 2.0, -1.0) => ('fneg', ('fmad', ('fneg', 'a'), 2.0, 1.0)) */
   /* search30_0 -> 0 in the cache */
   /* search30_1 -> 9 in the cache */
   /* search30_2 -> 5 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmad,
      0, 1,
      { 0, 9, 5 },
      -1,
   } },

   /* replace30_0_0_0 -> 0 in the cache */
   /* replace30_0_0 -> 1 in the cache */
   /* replace30_0_1 -> 9 in the cache */
   /* replace30_0_2 -> 2 in the cache */
   /* replace30_0 -> 11 in the cache */
   /* replace30 -> 16 in the cache */

   /* ('fmul', 'a(is_ubo_or_input)', 2.0) => ('fadd', 'a', 'a') */
   { .variable = {
      { nir_search_value_variable, -1 },
      0, /* a */
      false,
      0,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   /* search31_1 -> 9 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      0, 1,
      { 18, 9 },
      -1,
   } },

   /* replace31_0 -> 0 in the cache */
   /* replace31_1 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      -1, 0,
      { 0, 0 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 2.0)) => ('fmul', 2.0, ('fmul', 'a', 'b')) */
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
      0,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x4000000000000000ull /* 2.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 23 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 24 },
      -1,
   } },

   /* replace32_0 -> 23 in the cache */
   /* replace32_1_0 -> 21 in the cache */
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
      nir_op_fmul,
      1, 1,
      { 21, 26 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 23, 27 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 4.0)) => ('fmul', 4.0, ('fmul', 'a', 'b')) */
   /* search33_0 -> 21 in the cache */
   /* search33_1_0 -> 22 in the cache */
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x4010000000000000ull /* 4.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 29 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 30 },
      -1,
   } },

   /* replace33_0 -> 29 in the cache */
   /* replace33_1_0 -> 21 in the cache */
   /* replace33_1_1 -> 26 in the cache */
   /* replace33_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 29, 27 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 8.0)) => ('fmul', 8.0, ('fmul', 'a', 'b')) */
   /* search34_0 -> 21 in the cache */
   /* search34_1_0 -> 22 in the cache */
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x4020000000000000ull /* 8.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 33 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 34 },
      -1,
   } },

   /* replace34_0 -> 33 in the cache */
   /* replace34_1_0 -> 21 in the cache */
   /* replace34_1_1 -> 26 in the cache */
   /* replace34_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 33, 27 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 16.0)) => ('fmul', 16.0, ('fmul', 'a', 'b')) */
   /* search35_0 -> 21 in the cache */
   /* search35_1_0 -> 22 in the cache */
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x4030000000000000ull /* 16.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 37 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 38 },
      -1,
   } },

   /* replace35_0 -> 37 in the cache */
   /* replace35_1_0 -> 21 in the cache */
   /* replace35_1_1 -> 26 in the cache */
   /* replace35_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 37, 27 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.5)) => ('fmul', 0.5, ('fmul', 'a', 'b')) */
   /* search36_0 -> 21 in the cache */
   /* search36_1_0 -> 22 in the cache */
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x3fe0000000000000ull /* 0.5 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 41 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 42 },
      -1,
   } },

   /* replace36_0 -> 41 in the cache */
   /* replace36_1_0 -> 21 in the cache */
   /* replace36_1_1 -> 26 in the cache */
   /* replace36_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 41, 27 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.25)) => ('fmul', 0.25, ('fmul', 'a', 'b')) */
   /* search37_0 -> 21 in the cache */
   /* search37_1_0 -> 22 in the cache */
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x3fd0000000000000ull /* 0.25 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 45 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 46 },
      -1,
   } },

   /* replace37_0 -> 45 in the cache */
   /* replace37_1_0 -> 21 in the cache */
   /* replace37_1_1 -> 26 in the cache */
   /* replace37_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 45, 27 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.125)) => ('fmul', 0.125, ('fmul', 'a', 'b')) */
   /* search38_0 -> 21 in the cache */
   /* search38_1_0 -> 22 in the cache */
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x3fc0000000000000ull /* 0.125 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 49 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 50 },
      -1,
   } },

   /* replace38_0 -> 49 in the cache */
   /* replace38_1_0 -> 21 in the cache */
   /* replace38_1_1 -> 26 in the cache */
   /* replace38_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 49, 27 },
      -1,
   } },

   /* ('fmul', 'a', ('fmul(is_used_once)', 'b(is_ubo_or_input)', 0.0625)) => ('fmul', 0.0625, ('fmul', 'a', 'b')) */
   /* search39_0 -> 21 in the cache */
   /* search39_1_0 -> 22 in the cache */
   { .constant = {
      { nir_search_value_constant, -2 },
      nir_type_float, { 0x3fb0000000000000ull /* 0.0625 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fmul,
      1, 1,
      { 22, 53 },
      0,
   } },
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 21, 54 },
      -1,
   } },

   /* replace39_0 -> 53 in the cache */
   /* replace39_1_0 -> 21 in the cache */
   /* replace39_1_1 -> 26 in the cache */
   /* replace39_1 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, -2 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 2,
      { 53, 27 },
      -1,
   } },

};

UNUSED static const nir_search_expression_cond r300_nir_prepare_presubtract_expression_cond[] = {
   is_used_once,
};

static const nir_search_variable_cond r300_nir_prepare_presubtract_variable_cond[] = {
   (is_ubo_or_input),
};

static const struct transform r300_nir_prepare_presubtract_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 6, 7, 0 },
   { 8, 7, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 13, 11, 0 },
   { 14, 11, 0 },
   { 15, 16, 0 },
   { 17, 16, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 19, 20, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 3, 4, 0 },
   { 6, 7, 0 },
   { 8, 7, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 10, 11, 0 },
   { 13, 11, 0 },
   { 14, 11, 0 },
   { 15, 16, 0 },
   { 17, 16, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 25, 28, 0 },
   { 31, 32, 0 },
   { 35, 36, 0 },
   { 39, 40, 0 },
   { 43, 44, 0 },
   { 47, 48, 0 },
   { 51, 52, 0 },
   { 55, 56, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 19, 20, 0 },
   { 25, 28, 0 },
   { 31, 32, 0 },
   { 35, 36, 0 },
   { 39, 40, 0 },
   { 43, 44, 0 },
   { 47, 48, 0 },
   { 51, 52, 0 },
   { 55, 56, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_prepare_presubtract_pass_op_table[nir_num_search_ops] = {
   [nir_op_fadd] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         2,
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
         2,
         0,
         2,
         2,
         6,
         0,
         6,
         0,
      },
   },
   [nir_op_fneg] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
   [nir_op_fmad] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         2,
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
         0,
         0,
         0,
         4,
         0,
         0,
         0,
         0,
         0,
         4,
         0,
         0,
         4,
         0,
         0,
         7,
         0,
         0,
         0,
         0,
         0,
         7,
         0,
         0,
         0,
         0,
      },
   },
   [nir_op_fmul] = {
      .filter = (const uint16_t []) {
         0,
         1,
         0,
         0,
         0,
         2,
         0,
         0,
         0,
         2,
      },
      
      .num_filtered_states = 3,
      .table = (const uint16_t []) {
      
         0,
         5,
         8,
         5,
         5,
         9,
         8,
         9,
         8,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_prepare_presubtract_transform_offsets[] = {
   0,
   0,
   1,
   0,
   4,
   9,
   11,
   15,
   21,
   30,
};

static const nir_algebraic_table r300_nir_prepare_presubtract_table = {
   .transforms = r300_nir_prepare_presubtract_transforms,
   .transform_offsets = r300_nir_prepare_presubtract_transform_offsets,
   .pass_op_table = r300_nir_prepare_presubtract_pass_op_table,
   .values = r300_nir_prepare_presubtract_values,
   .expression_cond = r300_nir_prepare_presubtract_expression_cond,
   .variable_cond = r300_nir_prepare_presubtract_variable_cond,
};

bool
r300_nir_prepare_presubtract(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(57 == ARRAY_SIZE(r300_nir_prepare_presubtract_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_prepare_presubtract_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 13
 * transforms:
 *    ('fneg', ('fneg', 'a')) => a
 *    ('fabs', ('fneg', 'a')) => ('fabs', 'a')
 *    ('fadd', 'a', 0.0) => a
 *    ('fadd', 'a', -0.0) => a
 *    ('fadd', 'a', ('fneg', 0.0)) => a
 *    ('fmad(nsz)', 0.0, ('seq', 'a', 'b'), 'c') => c
 *    ('fmad(nsz)', 0.0, ('sne', 'a', 'b'), 'c') => c
 *    ('fmad(nsz)', 0.0, ('slt', 'a', 'b'), 'c') => c
 *    ('fmad(nsz)', 0.0, ('sge', 'a', 'b'), 'c') => c
 *    ('fcsel_gt', ('fcsel_ge', ('fadd', '#a(is_finite)', ('fneg', 'b')), 0.0, 1.0), 'c', 'd') => ('fcsel_gt', ('fadd', 'b', ('fneg', 'a')), 'c', 'd')
 *    ('fcsel_ge', ('fneg', ('fcsel_ge', 'a', 0.0, 1.0)), 'b', 'c') => ('fcsel_ge', 'a', 'b', 'c')
 *    ('fcsel_ge', ('fneg', ('fcsel_ge', 'a', 1.0, 0.0)), 'b', 'c') => ('fcsel_ge', 'a', 'c', 'b')
 *    ('fcsel_ge(is_only_used_by_terminate_if)', 'a', 0.0, 1.0) => ('fneg', 'a')
 */


static const nir_search_value_union r300_nir_opt_algebraic_late_values[] = {
   /* ('fneg', ('fneg', 'a')) => a */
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
      nir_op_fneg,
      -1, 0,
      { 0 },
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
      { 1 },
      -1,
   } },

   /* replace40 -> 0 in the cache */

   /* ('fabs', ('fneg', 'a')) => ('fabs', 'a') */
   /* search41_0_0 -> 0 in the cache */
   /* search41_0 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fabs,
      -1, 0,
      { 1 },
      -1,
   } },

   /* replace41_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fabs,
      -1, 0,
      { 0 },
      -1,
   } },

   /* ('fadd', 'a', 0.0) => a */
   /* search42_0 -> 0 in the cache */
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
      nir_op_fadd,
      0, 1,
      { 0, 5 },
      -1,
   } },

   /* replace42 -> 0 in the cache */

   /* ('fadd', 'a', -0.0) => a */
   /* search43_0 -> 0 in the cache */
   { .constant = {
      { nir_search_value_constant, -1 },
      nir_type_float, { 0x8000000000000000ull /* -0.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fadd,
      0, 1,
      { 0, 7 },
      -1,
   } },

   /* replace43 -> 0 in the cache */

   /* ('fadd', 'a', ('fneg', 0.0)) => a */
   /* search44_0 -> 0 in the cache */
   /* search44_1_0 -> 5 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 5 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 0, 9 },
      -1,
   } },

   /* replace44 -> 0 in the cache */

   /* ('fmad(nsz)', 0.0, ('seq', 'a', 'b'), 'c') => c */
   { .constant = {
      { nir_search_value_constant, -3 },
      nir_type_float, { 0x0ull /* 0.0 */ },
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
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_seq,
      1, 1,
      { 12, 13 },
      -1,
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
      nir_fp_preserve_signed_zero,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 2,
      { 11, 14, 15 },
      -1,
   } },

   /* replace45 -> 15 in the cache */

   /* ('fmad(nsz)', 0.0, ('sne', 'a', 'b'), 'c') => c */
   /* search46_0 -> 11 in the cache */
   /* search46_1_0 -> 12 in the cache */
   /* search46_1_1 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sne,
      1, 1,
      { 12, 13 },
      -1,
   } },
   /* search46_2 -> 15 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_preserve_signed_zero,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 2,
      { 11, 17, 15 },
      -1,
   } },

   /* replace46 -> 15 in the cache */

   /* ('fmad(nsz)', 0.0, ('slt', 'a', 'b'), 'c') => c */
   /* search47_0 -> 11 in the cache */
   /* search47_1_0 -> 12 in the cache */
   /* search47_1_1 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_slt,
      -1, 0,
      { 12, 13 },
      -1,
   } },
   /* search47_2 -> 15 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_preserve_signed_zero,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 1,
      { 11, 19, 15 },
      -1,
   } },

   /* replace47 -> 15 in the cache */

   /* ('fmad(nsz)', 0.0, ('sge', 'a', 'b'), 'c') => c */
   /* search48_0 -> 11 in the cache */
   /* search48_1_0 -> 12 in the cache */
   /* search48_1_1 -> 13 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sge,
      -1, 0,
      { 12, 13 },
      -1,
   } },
   /* search48_2 -> 15 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_preserve_signed_zero,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 1,
      { 11, 21, 15 },
      -1,
   } },

   /* replace48 -> 15 in the cache */

   /* ('fcsel_gt', ('fcsel_ge', ('fadd', '#a(is_finite)', ('fneg', 'b')), 0.0, 1.0), 'c', 'd') => ('fcsel_gt', ('fadd', 'b', ('fneg', 'a')), 'c', 'd') */
   { .variable = {
      { nir_search_value_variable, 32 },
      0, /* a */
      true,
      0,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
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
      nir_op_fneg,
      -1, 0,
      { 24 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 23, 25 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0x0ull /* 0.0 */ },
   } },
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
      nir_op_fcsel_ge,
      -1, 1,
      { 26, 27, 28 },
      -1,
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      2, /* c */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   { .variable = {
      { nir_search_value_variable, 32 },
      3, /* d */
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
      nir_op_fcsel_gt,
      -1, 1,
      { 29, 30, 31 },
      -1,
   } },

   /* replace49_0_0 -> 24 in the cache */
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
      nir_op_fneg,
      -1, 0,
      { 33 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 24, 34 },
      -1,
   } },
   /* replace49_1 -> 30 in the cache */
   /* replace49_2 -> 31 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_gt,
      -1, 1,
      { 35, 30, 31 },
      -1,
   } },

   /* ('fcsel_ge', ('fneg', ('fcsel_ge', 'a', 0.0, 1.0)), 'b', 'c') => ('fcsel_ge', 'a', 'b', 'c') */
   /* search50_0_0_0 -> 33 in the cache */
   /* search50_0_0_1 -> 27 in the cache */
   /* search50_0_0_2 -> 28 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 0,
      { 33, 27, 28 },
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
      { 37 },
      -1,
   } },
   /* search50_1 -> 24 in the cache */
   /* search50_2 -> 30 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 0,
      { 38, 24, 30 },
      -1,
   } },

   /* replace50_0 -> 33 in the cache */
   /* replace50_1 -> 24 in the cache */
   /* replace50_2 -> 30 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 0,
      { 33, 24, 30 },
      -1,
   } },

   /* ('fcsel_ge', ('fneg', ('fcsel_ge', 'a', 1.0, 0.0)), 'b', 'c') => ('fcsel_ge', 'a', 'c', 'b') */
   /* search51_0_0_0 -> 33 in the cache */
   /* search51_0_0_1 -> 28 in the cache */
   /* search51_0_0_2 -> 27 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 0,
      { 33, 28, 27 },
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
   /* search51_1 -> 24 in the cache */
   /* search51_2 -> 30 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 0,
      { 42, 24, 30 },
      -1,
   } },

   /* replace51_0 -> 33 in the cache */
   /* replace51_1 -> 30 in the cache */
   /* replace51_2 -> 24 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 0,
      { 33, 30, 24 },
      -1,
   } },

   /* ('fcsel_ge(is_only_used_by_terminate_if)', 'a', 0.0, 1.0) => ('fneg', 'a') */
   /* search52_0 -> 33 in the cache */
   /* search52_1 -> 27 in the cache */
   /* search52_2 -> 28 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 0,
      { 33, 27, 28 },
      0,
   } },

   /* replace52_0 -> 33 in the cache */
   /* replace52 -> 34 in the cache */

};

UNUSED static const nir_search_expression_cond r300_nir_opt_algebraic_late_expression_cond[] = {
   is_only_used_by_terminate_if,
};

static const nir_search_variable_cond r300_nir_opt_algebraic_late_variable_cond[] = {
   (is_finite),
};

static const struct transform r300_nir_opt_algebraic_late_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 6, 0, 0 },
   { 8, 0, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 45, 34, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 2, 0, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 3, 4, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 10, 0, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 6, 0, 0 },
   { 8, 0, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 6, 0, 0 },
   { 8, 0, 0 },
   { 10, 0, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 16, 15, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 18, 15, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 20, 15, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 22, 15, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 39, 40, 0 },
   { 43, 44, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 39, 40, 0 },
   { 43, 44, 0 },
   { 45, 34, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 45, 34, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 32, 36, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_opt_algebraic_late_pass_op_table[nir_num_search_ops] = {
   [nir_op_fneg] = {
      .filter = (const uint16_t []) {
         0,
         1,
         2,
         2,
         0,
         0,
         0,
         0,
         0,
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
         3,
         3,
         0,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         2,
         3,
         10,
         11,
      },
   },
   [nir_op_fabs] = {
      .filter = (const uint16_t []) {
         0,
         0,
         1,
         1,
         0,
         0,
         0,
         0,
         0,
         0,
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
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         12,
      },
   },
   [nir_op_fadd] = {
      .filter = (const uint16_t []) {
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
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         4,
         0,
         13,
         4,
         4,
         14,
         15,
         0,
         14,
         0,
         13,
         13,
         15,
         13,
         13,
      },
   },
   [nir_op_fmad] = {
      .filter = (const uint16_t []) {
         0,
         1,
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
         0,
         0,
         0,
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
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         16,
         16,
         16,
         16,
         16,
         16,
         17,
         17,
         17,
         17,
         17,
         17,
         18,
         18,
         18,
         18,
         18,
         18,
         19,
         19,
         19,
         19,
         19,
         19,
         0,
         0,
         0,
         0,
         0,
         0,
         16,
         16,
         16,
         16,
         16,
         16,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         17,
         17,
         17,
         17,
         17,
         17,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         18,
         18,
         18,
         18,
         18,
         18,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         19,
         19,
         19,
         19,
         19,
         19,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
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
   },
   [nir_op_seq] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         5,
      },
   },
   [nir_op_sne] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         6,
      },
   },
   [nir_op_slt] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         7,
      },
   },
   [nir_op_sge] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         8,
      },
   },
   [nir_op_fcsel_gt] = {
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
         1,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         0,
         0,
         0,
         23,
         23,
         23,
         23,
      },
   },
   [nir_op_fcsel_ge] = {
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
         2,
         0,
         0,
         3,
         3,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 4,
      .table = (const uint16_t []) {
      
         0,
         0,
         0,
         0,
         0,
         9,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         9,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         0,
         20,
         20,
         20,
         20,
         20,
         21,
         20,
         20,
         20,
         20,
         20,
         20,
         20,
         20,
         20,
         20,
         0,
         0,
         0,
         0,
         0,
         22,
         0,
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
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_opt_algebraic_late_transform_offsets[] = {
   0,
   0,
   0,
   0,
   1,
   0,
   0,
   0,
   0,
   4,
   6,
   0,
   8,
   10,
   12,
   15,
   19,
   21,
   23,
   25,
   27,
   30,
   34,
   36,
};

static const nir_algebraic_table r300_nir_opt_algebraic_late_table = {
   .transforms = r300_nir_opt_algebraic_late_transforms,
   .transform_offsets = r300_nir_opt_algebraic_late_transform_offsets,
   .pass_op_table = r300_nir_opt_algebraic_late_pass_op_table,
   .values = r300_nir_opt_algebraic_late_values,
   .expression_cond = r300_nir_opt_algebraic_late_expression_cond,
   .variable_cond = r300_nir_opt_algebraic_late_variable_cond,
};

bool
r300_nir_opt_algebraic_late(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(46 == ARRAY_SIZE(r300_nir_opt_algebraic_late_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_opt_algebraic_late_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 3
 * transforms:
 *    ('fadd(is_only_used_by_load_ubo_vec4)', 'a', ('fneg', ('ffract', 'a'))) => a
 *    ('fround_even(is_only_used_by_load_ubo_vec4)', ('fadd', 'a', ('fneg', ('ffract', 'a')))) => a
 *    ('ftrunc', 'a@32') => ('fcsel_ge', 'a', ('fadd', ('fabs', 'a'), ('fneg', ('ffract', ('fabs', 'a')))), ('fneg', ('fadd', ('fabs', 'a'), ('fneg', ('ffract', ('fabs', 'a'))))))
 */


static const nir_search_value_union r300_nir_post_integer_lowering_values[] = {
   /* ('fadd(is_only_used_by_load_ubo_vec4)', 'a', ('fneg', ('ffract', 'a'))) => a */
   { .variable = {
      { nir_search_value_variable, -1 },
      0, /* a */
      false,
      -1,
      {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
   } },
   /* search53_1_0_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ffract,
      -1, 0,
      { 0 },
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
      { 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 0, 2 },
      0,
   } },

   /* replace53 -> 0 in the cache */

   /* ('fround_even(is_only_used_by_load_ubo_vec4)', ('fadd', 'a', ('fneg', ('ffract', 'a')))) => a */
   /* search54_0_0 -> 0 in the cache */
   /* search54_0_1_0_0 -> 0 in the cache */
   /* search54_0_1_0 -> 1 in the cache */
   /* search54_0_1 -> 2 in the cache */
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 0, 2 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -1 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fround_even,
      -1, 1,
      { 4 },
      0,
   } },

   /* replace54 -> 0 in the cache */

   /* ('ftrunc', 'a@32') => ('fcsel_ge', 'a', ('fadd', ('fabs', 'a'), ('fneg', ('ffract', ('fabs', 'a')))), ('fneg', ('fadd', ('fabs', 'a'), ('fneg', ('ffract', ('fabs', 'a')))))) */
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
      nir_op_ftrunc,
      -1, 0,
      { 6 },
      -1,
   } },

   /* replace55_0 -> 6 in the cache */
   /* replace55_1_0_0 -> 6 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fabs,
      -1, 0,
      { 6 },
      -1,
   } },
   /* replace55_1_1_0_0_0 -> 6 in the cache */
   /* replace55_1_1_0_0 -> 8 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_ffract,
      -1, 0,
      { 8 },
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
      { 9 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 8, 10 },
      -1,
   } },
   /* replace55_2_0_0_0 -> 6 in the cache */
   /* replace55_2_0_0 -> 8 in the cache */
   /* replace55_2_0_1_0_0_0 -> 6 in the cache */
   /* replace55_2_0_1_0_0 -> 8 in the cache */
   /* replace55_2_0_1_0 -> 9 in the cache */
   /* replace55_2_0_1 -> 10 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      1, 1,
      { 8, 10 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 1,
      { 12 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fcsel_ge,
      -1, 2,
      { 6, 11, 13 },
      -1,
   } },

};

UNUSED static const nir_search_expression_cond r300_nir_post_integer_lowering_expression_cond[] = {
   is_only_used_by_load_ubo_vec4,
};


static const struct transform r300_nir_post_integer_lowering_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 7, 14, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 3, 0, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 5, 0, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_post_integer_lowering_pass_op_table[nir_num_search_ops] = {
   [nir_op_fadd] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         1,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         5,
         5,
         5,
      },
   },
   [nir_op_fneg] = {
      .filter = (const uint16_t []) {
         0,
         0,
         1,
         0,
         0,
         0,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         4,
      },
   },
   [nir_op_ffract] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_fround_even] = {
      .filter = (const uint16_t []) {
         0,
         0,
         0,
         0,
         0,
         1,
         0,
      },
      
      .num_filtered_states = 2,
      .table = (const uint16_t []) {
      
         0,
         6,
      },
   },
   [nir_op_ftrunc] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_post_integer_lowering_transform_offsets[] = {
   0,
   0,
   0,
   1,
   0,
   3,
   5,
};

static const nir_algebraic_table r300_nir_post_integer_lowering_table = {
   .transforms = r300_nir_post_integer_lowering_transforms,
   .transform_offsets = r300_nir_post_integer_lowering_transform_offsets,
   .pass_op_table = r300_nir_post_integer_lowering_pass_op_table,
   .values = r300_nir_post_integer_lowering_values,
   .expression_cond = r300_nir_post_integer_lowering_expression_cond,
   .variable_cond = NULL,
};

bool
r300_nir_post_integer_lowering(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(15 == ARRAY_SIZE(r300_nir_post_integer_lowering_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_post_integer_lowering_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 1
 * transforms:
 *    ('flrp', 'a', 'b', 'c') => ('fmad', 'b', 'c', ('fmad', ('fneg', 'a'), 'c', 'a'))
 */


static const nir_search_value_union r300_nir_lower_flrp_values[] = {
   /* ('flrp', 'a', 'b', 'c') => ('fmad', 'b', 'c', ('fmad', ('fneg', 'a'), 'c', 'a')) */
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
      nir_op_flrp,
      -1, 0,
      { 0, 1, 2 },
      -1,
   } },

   /* replace56_0 -> 1 in the cache */
   /* replace56_1 -> 2 in the cache */
   /* replace56_2_0_0 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 0 },
      -1,
   } },
   /* replace56_2_1 -> 2 in the cache */
   /* replace56_2_2 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      1, 1,
      { 4, 2, 0 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, -3 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmad,
      0, 2,
      { 1, 2, 5 },
      -1,
   } },

};



static const struct transform r300_nir_lower_flrp_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 3, 6, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_lower_flrp_pass_op_table[nir_num_search_ops] = {
   [nir_op_flrp] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_lower_flrp_transform_offsets[] = {
   0,
   0,
   1,
};

static const nir_algebraic_table r300_nir_lower_flrp_table = {
   .transforms = r300_nir_lower_flrp_transforms,
   .transform_offsets = r300_nir_lower_flrp_transform_offsets,
   .pass_op_table = r300_nir_lower_flrp_pass_op_table,
   .values = r300_nir_lower_flrp_values,
   .expression_cond = NULL,
   .variable_cond = NULL,
};

bool
r300_nir_lower_flrp(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(7 == ARRAY_SIZE(r300_nir_lower_flrp_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_lower_flrp_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 3
 * transforms:
 *    ('fcsel_ge', 'a', 'b', 'c') => ('flrp', 'c', 'b', ('sge', 'a', 0.0))
 *    ('seq', 'a@32', 'b@32') => ('fmul', ('sge', 'a', 'b'), ('sge', 'b', 'a'))
 *    ('sne', 'a@32', 'b@32') => ('fmax', ('slt', 'a', 'b'), ('slt', 'b', 'a'))
 */


static const nir_search_value_union r300_nir_lower_vs_alu_r300_values[] = {
   /* ('fcsel_ge', 'a', 'b', 'c') => ('flrp', 'c', 'b', ('sge', 'a', 0.0)) */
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
      nir_op_fcsel_ge,
      -1, 0,
      { 0, 1, 2 },
      -1,
   } },

   /* replace57_0 -> 2 in the cache */
   /* replace57_1 -> 1 in the cache */
   /* replace57_2_0 -> 0 in the cache */
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0x0ull /* 0.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_sge,
      -1, 0,
      { 0, 4 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_flrp,
      -1, 0,
      { 2, 1, 5 },
      -1,
   } },

   /* ('seq', 'a@32', 'b@32') => ('fmul', ('sge', 'a', 'b'), ('sge', 'b', 'a')) */
   /* search58_0 -> 0 in the cache */
   /* search58_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_seq,
      0, 1,
      { 0, 1 },
      -1,
   } },

   /* replace58_0_0 -> 0 in the cache */
   /* replace58_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sge,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* replace58_1_0 -> 1 in the cache */
   /* replace58_1_1 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sge,
      -1, 0,
      { 1, 0 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmul,
      0, 1,
      { 8, 9 },
      -1,
   } },

   /* ('sne', 'a@32', 'b@32') => ('fmax', ('slt', 'a', 'b'), ('slt', 'b', 'a')) */
   /* search59_0 -> 0 in the cache */
   /* search59_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sne,
      0, 1,
      { 0, 1 },
      -1,
   } },

   /* replace59_0_0 -> 0 in the cache */
   /* replace59_0_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_slt,
      -1, 0,
      { 0, 1 },
      -1,
   } },
   /* replace59_1_0 -> 1 in the cache */
   /* replace59_1_1 -> 0 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_slt,
      -1, 0,
      { 1, 0 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fmax,
      0, 1,
      { 12, 13 },
      -1,
   } },

};



static const struct transform r300_nir_lower_vs_alu_r300_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 3, 6, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 7, 10, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 11, 14, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_lower_vs_alu_r300_pass_op_table[nir_num_search_ops] = {
   [nir_op_fcsel_ge] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_seq] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
   [nir_op_sne] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         4,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_lower_vs_alu_r300_transform_offsets[] = {
   0,
   0,
   1,
   3,
   5,
};

static const nir_algebraic_table r300_nir_lower_vs_alu_r300_table = {
   .transforms = r300_nir_lower_vs_alu_r300_transforms,
   .transform_offsets = r300_nir_lower_vs_alu_r300_transform_offsets,
   .pass_op_table = r300_nir_lower_vs_alu_r300_pass_op_table,
   .values = r300_nir_lower_vs_alu_r300_values,
   .expression_cond = NULL,
   .variable_cond = NULL,
};

bool
r300_nir_lower_vs_alu_r300(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(15 == ARRAY_SIZE(r300_nir_lower_vs_alu_r300_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_lower_vs_alu_r300_table);
   }

   return progress;
}

#include "nir.h"
#include "nir_builder.h"
#include "nir_search.h"
#include "nir_search_helpers.h"

/* What follows is NIR algebraic transform code for the following 4
 * transforms:
 *    ('seq(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 1.0, 0.0)
 *    ('sne(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 0.0, 1.0)
 *    ('slt(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 0.0, 1.0)
 *    ('sge(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 1.0, 0.0)
 */


static const nir_search_value_union r300_nir_lower_comparison_fs_values[] = {
   /* ('seq(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 1.0, 0.0) */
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
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_seq,
      0, 1,
      { 0, 1 },
      0,
   } },

   /* replace60_0_0_0_0 -> 0 in the cache */
   /* replace60_0_0_0_1_0 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 0,
      { 1 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fadd,
      0, 1,
      { 0, 3 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fabs,
      -1, 1,
      { 4 },
      -1,
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_fneg,
      -1, 1,
      { 5 },
      -1,
   } },
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0x3ff0000000000000ull /* 1.0 */ },
   } },
   { .constant = {
      { nir_search_value_constant, 32 },
      nir_type_float, { 0x0ull /* 0.0 */ },
   } },
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 6, 7, 8 },
      -1,
   } },

   /* ('sne(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fneg', ('fabs', ('fadd', 'a', ('fneg', 'b')))), 0.0, 1.0) */
   /* search61_0 -> 0 in the cache */
   /* search61_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sne,
      0, 1,
      { 0, 1 },
      0,
   } },

   /* replace61_0_0_0_0 -> 0 in the cache */
   /* replace61_0_0_0_1_0 -> 1 in the cache */
   /* replace61_0_0_0_1 -> 3 in the cache */
   /* replace61_0_0_0 -> 4 in the cache */
   /* replace61_0_0 -> 5 in the cache */
   /* replace61_0 -> 6 in the cache */
   /* replace61_1 -> 8 in the cache */
   /* replace61_2 -> 7 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 6, 8, 7 },
      -1,
   } },

   /* ('slt(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 0.0, 1.0) */
   /* search62_0 -> 0 in the cache */
   /* search62_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_slt,
      -1, 0,
      { 0, 1 },
      0,
   } },

   /* replace62_0_0 -> 0 in the cache */
   /* replace62_0_1_0 -> 1 in the cache */
   /* replace62_0_1 -> 3 in the cache */
   /* replace62_0 -> 4 in the cache */
   /* replace62_1 -> 8 in the cache */
   /* replace62_2 -> 7 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 4, 8, 7 },
      -1,
   } },

   /* ('sge(is_not_used_in_single_if)', 'a@32', 'b@32') => ('fcsel_ge', ('fadd', 'a', ('fneg', 'b')), 1.0, 0.0) */
   /* search63_0 -> 0 in the cache */
   /* search63_1 -> 1 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      false,
      -1,
      nir_op_sge,
      -1, 0,
      { 0, 1 },
      0,
   } },

   /* replace63_0_0 -> 0 in the cache */
   /* replace63_0_1_0 -> 1 in the cache */
   /* replace63_0_1 -> 3 in the cache */
   /* replace63_0 -> 4 in the cache */
   /* replace63_1 -> 7 in the cache */
   /* replace63_2 -> 8 in the cache */
   { .expression = {
      { nir_search_value_expression, 32 },
      nir_fp_fast_math,
      nir_fp_fast_math,
      true,
      -1,
      nir_op_fcsel_ge,
      -1, 1,
      { 4, 7, 8 },
      -1,
   } },

};

UNUSED static const nir_search_expression_cond r300_nir_lower_comparison_fs_expression_cond[] = {
   is_not_used_in_single_if,
};


static const struct transform r300_nir_lower_comparison_fs_transforms[] = {
   { ~0, ~0, ~0 }, /* Sentinel */

   { 2, 9, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 10, 11, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 12, 13, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

   { 14, 15, 0 },
   { ~0, ~0, ~0 }, /* Sentinel */

};

static const struct per_op_table r300_nir_lower_comparison_fs_pass_op_table[nir_num_search_ops] = {
   [nir_op_seq] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         2,
      },
   },
   [nir_op_sne] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         3,
      },
   },
   [nir_op_slt] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         4,
      },
   },
   [nir_op_sge] = {
      .filter = NULL,
      
      .num_filtered_states = 1,
      .table = (const uint16_t []) {
      
         5,
      },
   },
};

/* Mapping from state index to offset in transforms (0 being no transforms) */
static const uint16_t r300_nir_lower_comparison_fs_transform_offsets[] = {
   0,
   0,
   1,
   3,
   5,
   7,
};

static const nir_algebraic_table r300_nir_lower_comparison_fs_table = {
   .transforms = r300_nir_lower_comparison_fs_transforms,
   .transform_offsets = r300_nir_lower_comparison_fs_transform_offsets,
   .pass_op_table = r300_nir_lower_comparison_fs_pass_op_table,
   .values = r300_nir_lower_comparison_fs_values,
   .expression_cond = r300_nir_lower_comparison_fs_expression_cond,
   .variable_cond = NULL,
};

bool
r300_nir_lower_comparison_fs(
   nir_shader *shader
) {
   bool progress = false;
   bool condition_flags[1];
   const nir_shader_compiler_options *options = shader->options;
   const shader_info *info = &shader->info;
   (void) options;
   (void) info;

   STATIC_ASSERT(16 == ARRAY_SIZE(r300_nir_lower_comparison_fs_values));
   condition_flags[0] = true;

   nir_foreach_function_impl(impl, shader) {
     progress |= nir_algebraic_impl(impl, condition_flags, &r300_nir_lower_comparison_fs_table);
   }

   return progress;
}
