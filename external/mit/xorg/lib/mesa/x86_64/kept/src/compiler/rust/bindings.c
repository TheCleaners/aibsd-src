#include "src/compiler/rust/bindings.h"

// Static wrappers

uint16_t _mesa_float_to_half_compiler_rs_extern(float val) { return _mesa_float_to_half(val); }
float _mesa_half_to_float_compiler_rs_extern(uint16_t val) { return _mesa_half_to_float(val); }
uint16_t _mesa_float_to_float16_rtz_compiler_rs_extern(float val) { return _mesa_float_to_float16_rtz(val); }
uint16_t _mesa_float_to_float16_rtne_compiler_rs_extern(float val) { return _mesa_float_to_float16_rtne(val); }
bool _mesa_half_is_negative_compiler_rs_extern(uint16_t h) { return _mesa_half_is_negative(h); }
bool _mesa_float_is_half_compiler_rs_extern(double val) { return _mesa_float_is_half(val); }
uint16_t _mesa_double_to_float16_rtne_compiler_rs_extern(double val) { return _mesa_double_to_float16_rtne(val); }
uint16_t _mesa_double_to_float16_rtz_compiler_rs_extern(double val) { return _mesa_double_to_float16_rtz(val); }
uint16_t _mesa_double_to_float16_ru_compiler_rs_extern(double val) { return _mesa_double_to_float16_ru(val); }
uint16_t _mesa_double_to_float16_rd_compiler_rs_extern(double val) { return _mesa_double_to_float16_rd(val); }
FILE * u_memstream_get_compiler_rs_extern(const struct u_memstream *mem) { return u_memstream_get(mem); }
unsigned int glsl_base_type_bit_size_compiler_rs_extern(enum glsl_base_type type) { return glsl_base_type_bit_size(type); }
bool glsl_base_type_is_16bit_compiler_rs_extern(enum glsl_base_type type) { return glsl_base_type_is_16bit(type); }
bool glsl_base_type_is_64bit_compiler_rs_extern(enum glsl_base_type type) { return glsl_base_type_is_64bit(type); }
bool glsl_base_type_is_integer_compiler_rs_extern(enum glsl_base_type type) { return glsl_base_type_is_integer(type); }
bool glsl_base_type_is_float_compiler_rs_extern(enum glsl_base_type type) { return glsl_base_type_is_float(type); }
unsigned int glsl_base_type_get_bit_size_compiler_rs_extern(const enum glsl_base_type base_type) { return glsl_base_type_get_bit_size(base_type); }
enum glsl_base_type glsl_unsigned_base_type_of_compiler_rs_extern(enum glsl_base_type type) { return glsl_unsigned_base_type_of(type); }
enum glsl_base_type glsl_signed_base_type_of_compiler_rs_extern(enum glsl_base_type type) { return glsl_signed_base_type_of(type); }
enum glsl_base_type glsl_get_base_type_compiler_rs_extern(const glsl_type *t) { return glsl_get_base_type(t); }
unsigned int glsl_get_bit_size_compiler_rs_extern(const glsl_type *t) { return glsl_get_bit_size(t); }
bool glsl_type_is_boolean_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_boolean(t); }
bool glsl_type_is_yuv_csc_standard_ext_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_yuv_csc_standard_ext(t); }
bool glsl_type_is_sampler_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_sampler(t); }
bool glsl_type_is_texture_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_texture(t); }
bool glsl_type_is_image_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_image(t); }
bool glsl_type_is_atomic_uint_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_atomic_uint(t); }
bool glsl_type_is_struct_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_struct(t); }
bool glsl_type_is_interface_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_interface(t); }
bool glsl_type_is_array_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_array(t); }
bool glsl_type_is_cmat_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_cmat(t); }
bool glsl_type_is_void_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_void(t); }
bool glsl_type_is_subroutine_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_subroutine(t); }
bool glsl_type_is_error_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_error(t); }
bool glsl_type_is_double_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_double(t); }
bool glsl_type_is_float_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_float(t); }
bool glsl_type_is_numeric_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_numeric(t); }
bool glsl_type_is_integer_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_integer(t); }
bool glsl_type_is_struct_or_ifc_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_struct_or_ifc(t); }
bool glsl_type_is_packed_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_packed(t); }
bool glsl_type_is_16bit_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_16bit(t); }
bool glsl_type_is_32bit_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_32bit(t); }
bool glsl_type_is_64bit_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_64bit(t); }
bool glsl_type_is_integer_16_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_integer_16(t); }
bool glsl_type_is_integer_32_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_integer_32(t); }
bool glsl_type_is_integer_64_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_integer_64(t); }
bool glsl_type_is_integer_32_64_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_integer_32_64(t); }
bool glsl_type_is_integer_16_32_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_integer_16_32(t); }
bool glsl_type_is_integer_16_32_64_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_integer_16_32_64(t); }
bool glsl_type_is_float_16_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_float_16(t); }
bool glsl_type_is_float_16_32_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_float_16_32(t); }
bool glsl_type_is_float_16_32_64_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_float_16_32_64(t); }
bool glsl_type_is_bfloat_16_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_bfloat_16(t); }
bool glsl_type_is_e4m3fn_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_e4m3fn(t); }
bool glsl_type_is_e5m2_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_e5m2(t); }
bool glsl_type_is_nonnative_float_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_nonnative_float(t); }
bool glsl_type_is_int_16_32_64_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_int_16_32_64(t); }
bool glsl_type_is_uint_16_32_64_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_uint_16_32_64(t); }
bool glsl_type_is_int_16_32_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_int_16_32(t); }
bool glsl_type_is_uint_16_32_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_uint_16_32(t); }
bool glsl_type_is_unsized_array_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_unsized_array(t); }
bool glsl_type_is_array_of_arrays_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_array_of_arrays(t); }
bool glsl_type_is_bare_sampler_compiler_rs_extern(const glsl_type *t) { return glsl_type_is_bare_sampler(t); }
bool glsl_matrix_type_is_row_major_compiler_rs_extern(const glsl_type *t) { return glsl_matrix_type_is_row_major(t); }
bool glsl_sampler_type_is_shadow_compiler_rs_extern(const glsl_type *t) { return glsl_sampler_type_is_shadow(t); }
bool glsl_sampler_type_is_array_compiler_rs_extern(const glsl_type *t) { return glsl_sampler_type_is_array(t); }
bool glsl_struct_type_is_packed_compiler_rs_extern(const glsl_type *t) { return glsl_struct_type_is_packed(t); }
unsigned int glsl_get_vector_elements_compiler_rs_extern(const glsl_type *t) { return glsl_get_vector_elements(t); }
unsigned int glsl_get_components_compiler_rs_extern(const glsl_type *t) { return glsl_get_components(t); }
unsigned int glsl_get_matrix_columns_compiler_rs_extern(const glsl_type *t) { return glsl_get_matrix_columns(t); }
int glsl_array_size_compiler_rs_extern(const glsl_type *t) { return glsl_array_size(t); }
enum glsl_sampler_dim glsl_get_sampler_dim_compiler_rs_extern(const glsl_type *t) { return glsl_get_sampler_dim(t); }
enum glsl_base_type glsl_get_sampler_result_type_compiler_rs_extern(const glsl_type *t) { return glsl_get_sampler_result_type(t); }
int glsl_get_struct_field_offset_compiler_rs_extern(const glsl_type *t, unsigned int index) { return glsl_get_struct_field_offset(t, index); }
const char * glsl_get_struct_elem_name_compiler_rs_extern(const glsl_type *t, unsigned int index) { return glsl_get_struct_elem_name(t, index); }
const glsl_type * glsl_void_type_compiler_rs_extern(void) { return glsl_void_type(); }
const glsl_type * glsl_float_type_compiler_rs_extern(void) { return glsl_float_type(); }
const glsl_type * glsl_float16_t_type_compiler_rs_extern(void) { return glsl_float16_t_type(); }
const glsl_type * glsl_double_type_compiler_rs_extern(void) { return glsl_double_type(); }
const glsl_type * glsl_vec2_type_compiler_rs_extern(void) { return glsl_vec2_type(); }
const glsl_type * glsl_dvec2_type_compiler_rs_extern(void) { return glsl_dvec2_type(); }
const glsl_type * glsl_uvec2_type_compiler_rs_extern(void) { return glsl_uvec2_type(); }
const glsl_type * glsl_ivec2_type_compiler_rs_extern(void) { return glsl_ivec2_type(); }
const glsl_type * glsl_bvec2_type_compiler_rs_extern(void) { return glsl_bvec2_type(); }
const glsl_type * glsl_vec4_type_compiler_rs_extern(void) { return glsl_vec4_type(); }
const glsl_type * glsl_dvec4_type_compiler_rs_extern(void) { return glsl_dvec4_type(); }
const glsl_type * glsl_uvec4_type_compiler_rs_extern(void) { return glsl_uvec4_type(); }
const glsl_type * glsl_ivec4_type_compiler_rs_extern(void) { return glsl_ivec4_type(); }
const glsl_type * glsl_bvec4_type_compiler_rs_extern(void) { return glsl_bvec4_type(); }
const glsl_type * glsl_int_type_compiler_rs_extern(void) { return glsl_int_type(); }
const glsl_type * glsl_uint_type_compiler_rs_extern(void) { return glsl_uint_type(); }
const glsl_type * glsl_int64_t_type_compiler_rs_extern(void) { return glsl_int64_t_type(); }
const glsl_type * glsl_uint64_t_type_compiler_rs_extern(void) { return glsl_uint64_t_type(); }
const glsl_type * glsl_int16_t_type_compiler_rs_extern(void) { return glsl_int16_t_type(); }
const glsl_type * glsl_uint16_t_type_compiler_rs_extern(void) { return glsl_uint16_t_type(); }
const glsl_type * glsl_int8_t_type_compiler_rs_extern(void) { return glsl_int8_t_type(); }
const glsl_type * glsl_uint8_t_type_compiler_rs_extern(void) { return glsl_uint8_t_type(); }
const glsl_type * glsl_bool_type_compiler_rs_extern(void) { return glsl_bool_type(); }
const glsl_type * glsl_atomic_uint_type_compiler_rs_extern(void) { return glsl_atomic_uint_type(); }
const glsl_type * glsl_bfloat16_t_type_compiler_rs_extern(void) { return glsl_bfloat16_t_type(); }
const glsl_type * glsl_e4m3fn_t_type_compiler_rs_extern(void) { return glsl_e4m3fn_t_type(); }
const glsl_type * glsl_e5m2_t_type_compiler_rs_extern(void) { return glsl_e5m2_t_type(); }
const glsl_type * glsl_floatN_t_type_compiler_rs_extern(unsigned int bit_size) { return glsl_floatN_t_type(bit_size); }
const glsl_type * glsl_bfloatN_t_type_compiler_rs_extern(unsigned int bit_size) { return glsl_bfloatN_t_type(bit_size); }
const glsl_type * glsl_intN_t_type_compiler_rs_extern(unsigned int bit_size) { return glsl_intN_t_type(bit_size); }
const glsl_type * glsl_uintN_t_type_compiler_rs_extern(unsigned int bit_size) { return glsl_uintN_t_type(bit_size); }
const glsl_type * glsl_simple_type_compiler_rs_extern(unsigned int base_type, unsigned int rows, unsigned int columns) { return glsl_simple_type(base_type, rows, columns); }
const glsl_type * glsl_struct_type_compiler_rs_extern(const glsl_struct_field *fields, unsigned int num_fields, const char *name, bool packed) { return glsl_struct_type(fields, num_fields, name, packed); }
const glsl_type * glsl_scalar_type_compiler_rs_extern(enum glsl_base_type base_type) { return glsl_scalar_type(base_type); }
const glsl_type * glsl_vector_type_compiler_rs_extern(enum glsl_base_type base_type, unsigned int components) { return glsl_vector_type(base_type, components); }
const glsl_type * glsl_matrix_type_compiler_rs_extern(enum glsl_base_type base_type, unsigned int rows, unsigned int columns) { return glsl_matrix_type(base_type, rows, columns); }
const glsl_type * glsl_explicit_matrix_type_compiler_rs_extern(const glsl_type *mat, unsigned int stride, bool row_major) { return glsl_explicit_matrix_type(mat, stride, row_major); }
const glsl_type * glsl_transposed_type_compiler_rs_extern(const glsl_type *t) { return glsl_transposed_type(t); }
const glsl_type * glsl_texture_type_to_sampler_compiler_rs_extern(const glsl_type *t, bool is_shadow) { return glsl_texture_type_to_sampler(t, is_shadow); }
const glsl_type * glsl_sampler_type_to_texture_compiler_rs_extern(const glsl_type *t) { return glsl_sampler_type_to_texture(t); }
unsigned int glsl_count_attribute_slots_compiler_rs_extern(const glsl_type *t, bool is_gl_vertex_input) { return glsl_count_attribute_slots(t, is_gl_vertex_input); }
enum glsl_interface_packing glsl_get_ifc_packing_compiler_rs_extern(const glsl_type *t) { return glsl_get_ifc_packing(t); }
unsigned int glsl_get_explicit_stride_compiler_rs_extern(const glsl_type *t) { return glsl_get_explicit_stride(t); }
unsigned int glsl_get_explicit_alignment_compiler_rs_extern(const glsl_type *t) { return glsl_get_explicit_alignment(t); }
const glsl_type * glsl_get_explicit_interface_type_compiler_rs_extern(const glsl_type *t, bool supports_std430) { return glsl_get_explicit_interface_type(t, supports_std430); }
void util_dynarray_init_compiler_rs_extern(struct util_dynarray *buf, void *mem_ctx) { util_dynarray_init(buf, mem_ctx); }
void util_dynarray_init_from_stack_compiler_rs_extern(struct util_dynarray *buf, void *data, unsigned int capacity) { util_dynarray_init_from_stack(buf, data, capacity); }
void util_dynarray_fini_compiler_rs_extern(struct util_dynarray *buf) { util_dynarray_fini(buf); }
void util_dynarray_clear_compiler_rs_extern(struct util_dynarray *buf) { util_dynarray_clear(buf); }
void * util_dynarray_ensure_cap_compiler_rs_extern(struct util_dynarray *buf, unsigned int newcap) { return util_dynarray_ensure_cap(buf, newcap); }
void * util_dynarray_resize_bytes_compiler_rs_extern(struct util_dynarray *buf, unsigned int nelts, size_t eltsize) { return util_dynarray_resize_bytes(buf, nelts, eltsize); }
void * util_dynarray_resize_bytes_zero_compiler_rs_extern(struct util_dynarray *buf, unsigned int nelts, size_t eltsize) { return util_dynarray_resize_bytes_zero(buf, nelts, eltsize); }
void util_dynarray_clone_compiler_rs_extern(struct util_dynarray *buf, void *mem_ctx, struct util_dynarray *from_buf) { util_dynarray_clone(buf, mem_ctx, from_buf); }
void * util_dynarray_grow_bytes_compiler_rs_extern(struct util_dynarray *buf, unsigned int ngrow, size_t eltsize) { return util_dynarray_grow_bytes(buf, ngrow, eltsize); }
void util_dynarray_trim_compiler_rs_extern(struct util_dynarray *buf) { util_dynarray_trim(buf); }
void util_dynarray_append_dynarray_compiler_rs_extern(struct util_dynarray *buf, const struct util_dynarray *other) { util_dynarray_append_dynarray(buf, other); }
bool nir_num_components_valid_compiler_rs_extern(unsigned int num_components) { return nir_num_components_valid(num_components); }
unsigned int nir_alu_type_get_type_size_compiler_rs_extern(nir_alu_type type) { return nir_alu_type_get_type_size(type); }
nir_alu_type nir_alu_type_get_base_type_compiler_rs_extern(nir_alu_type type) { return nir_alu_type_get_base_type(type); }
unsigned int nir_round_up_components_compiler_rs_extern(unsigned int n) { return nir_round_up_components(n); }
unsigned int nir_round_down_components_compiler_rs_extern(unsigned int n) { return nir_round_down_components(n); }
nir_component_mask_t nir_component_mask_compiler_rs_extern(unsigned int num_components) { return nir_component_mask(num_components); }
nir_const_value nir_const_value_for_raw_uint_compiler_rs_extern(uint64_t x, unsigned int bit_size) { return nir_const_value_for_raw_uint(x, bit_size); }
nir_const_value nir_const_value_for_int_compiler_rs_extern(int64_t i, unsigned int bit_size) { return nir_const_value_for_int(i, bit_size); }
nir_const_value nir_const_value_for_uint_compiler_rs_extern(uint64_t u, unsigned int bit_size) { return nir_const_value_for_uint(u, bit_size); }
nir_const_value nir_const_value_for_bool_compiler_rs_extern(bool b, unsigned int bit_size) { return nir_const_value_for_bool(b, bit_size); }
int64_t nir_const_value_as_int_compiler_rs_extern(nir_const_value value, unsigned int bit_size) { return nir_const_value_as_int(value, bit_size); }
uint64_t nir_const_value_as_uint_compiler_rs_extern(nir_const_value value, unsigned int bit_size) { return nir_const_value_as_uint(value, bit_size); }
bool nir_const_value_as_bool_compiler_rs_extern(nir_const_value value, unsigned int bit_size) { return nir_const_value_as_bool(value, bit_size); }
bool nir_variable_is_global_compiler_rs_extern(const nir_variable *var) { return nir_variable_is_global(var); }
nir_instr * nir_instr_next_compiler_rs_extern(nir_instr *instr) { return nir_instr_next(instr); }
nir_instr * nir_instr_prev_compiler_rs_extern(nir_instr *instr) { return nir_instr_prev(instr); }
bool nir_instr_is_first_compiler_rs_extern(const nir_instr *instr) { return nir_instr_is_first(instr); }
bool nir_instr_is_last_compiler_rs_extern(const nir_instr *instr) { return nir_instr_is_last(instr); }
bool nir_src_is_if_compiler_rs_extern(const nir_src *src) { return nir_src_is_if(src); }
nir_instr * nir_src_use_instr_compiler_rs_extern(const nir_src *src) { return nir_src_use_instr(src); }
nir_if * nir_src_use_if_compiler_rs_extern(const nir_src *src) { return nir_src_use_if(src); }
void nir_src_set_use_instr_compiler_rs_extern(nir_src *src, nir_instr *parent_instr) { nir_src_set_use_instr(src, parent_instr); }
void nir_src_set_use_if_compiler_rs_extern(nir_src *src, nir_if *parent_if) { nir_src_set_use_if(src, parent_if); }
nir_src nir_src_init_compiler_rs_extern(void) { return nir_src_init(); }
bool nir_def_used_by_if_compiler_rs_extern(const nir_def *def) { return nir_def_used_by_if(def); }
bool nir_def_only_used_by_if_compiler_rs_extern(const nir_def *def) { return nir_def_only_used_by_if(def); }
nir_src nir_src_for_ssa_compiler_rs_extern(nir_def *def) { return nir_src_for_ssa(def); }
unsigned int nir_src_bit_size_compiler_rs_extern(nir_src src) { return nir_src_bit_size(src); }
unsigned int nir_src_num_components_compiler_rs_extern(nir_src src) { return nir_src_num_components(src); }
bool nir_src_is_divergent_compiler_rs_extern(nir_src *src) { return nir_src_is_divergent(src); }
bool nir_is_same_comp_swizzle_compiler_rs_extern(uint8_t *swiz, unsigned int nr_comp) { return nir_is_same_comp_swizzle(swiz, nr_comp); }
bool nir_is_sequential_comp_swizzle_compiler_rs_extern(uint8_t *swiz, unsigned int nr_comp) { return nir_is_sequential_comp_swizzle(swiz, nr_comp); }
nir_alu_type nir_get_nir_type_for_glsl_type_compiler_rs_extern(const struct glsl_type *type) { return nir_get_nir_type_for_glsl_type(type); }
nir_alu_type nir_atomic_op_type_compiler_rs_extern(nir_atomic_op op) { return nir_atomic_op_type(op); }
bool nir_op_is_vec_or_mov_compiler_rs_extern(nir_op op) { return nir_op_is_vec_or_mov(op); }
bool nir_is_denorm_flush_to_zero_compiler_rs_extern(unsigned int execution_mode, unsigned int bit_size) { return nir_is_denorm_flush_to_zero(execution_mode, bit_size); }
bool nir_is_denorm_preserve_compiler_rs_extern(unsigned int execution_mode, unsigned int bit_size) { return nir_is_denorm_preserve(execution_mode, bit_size); }
bool nir_is_rounding_mode_rtne_compiler_rs_extern(unsigned int execution_mode, unsigned int bit_size) { return nir_is_rounding_mode_rtne(execution_mode, bit_size); }
bool nir_is_rounding_mode_rtz_compiler_rs_extern(unsigned int execution_mode, unsigned int bit_size) { return nir_is_rounding_mode_rtz(execution_mode, bit_size); }
bool nir_has_any_rounding_mode_rtz_compiler_rs_extern(unsigned int execution_mode) { return nir_has_any_rounding_mode_rtz(execution_mode); }
bool nir_has_any_rounding_mode_rtne_compiler_rs_extern(unsigned int execution_mode) { return nir_has_any_rounding_mode_rtne(execution_mode); }
nir_rounding_mode nir_get_rounding_mode_from_float_controls_compiler_rs_extern(unsigned int execution_mode, nir_alu_type type) { return nir_get_rounding_mode_from_float_controls(execution_mode, type); }
bool nir_has_any_rounding_mode_enabled_compiler_rs_extern(unsigned int execution_mode) { return nir_has_any_rounding_mode_enabled(execution_mode); }
bool nir_op_is_selection_compiler_rs_extern(nir_op op) { return nir_op_is_selection(op); }
bool nir_alu_instr_is_signed_zero_preserve_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_is_signed_zero_preserve(alu); }
bool nir_alu_instr_is_inf_preserve_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_is_inf_preserve(alu); }
bool nir_alu_instr_is_nan_preserve_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_is_nan_preserve(alu); }
bool nir_alu_instr_is_signed_zero_inf_nan_preserve_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_is_signed_zero_inf_nan_preserve(alu); }
bool nir_alu_instr_is_exact_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_is_exact(alu); }
bool nir_alu_instr_no_contract_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_no_contract(alu); }
bool nir_alu_instr_no_reassoc_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_no_reassoc(alu); }
bool nir_alu_instr_no_transform_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_no_transform(alu); }
unsigned int nir_op_valid_fp_math_ctrl_compiler_rs_extern(nir_op op, unsigned int fp_math_ctrl) { return nir_op_valid_fp_math_ctrl(op, fp_math_ctrl); }
bool nir_alu_instr_channel_used_compiler_rs_extern(const nir_alu_instr *instr, unsigned int src, unsigned int channel) { return nir_alu_instr_channel_used(instr, src, channel); }
bool nir_alu_instr_is_mul_add_compiler_rs_extern(const nir_alu_instr *instr) { return nir_alu_instr_is_mul_add(instr); }
bool nir_alu_instr_is_mul_add_z_compiler_rs_extern(const nir_alu_instr *instr) { return nir_alu_instr_is_mul_add_z(instr); }
bool nir_alu_instr_is_any_mul_add_compiler_rs_extern(const nir_alu_instr *alu) { return nir_alu_instr_is_any_mul_add(alu); }
bool nir_deref_mode_may_be_compiler_rs_extern(const nir_deref_instr *deref, nir_variable_mode modes) { return nir_deref_mode_may_be(deref, modes); }
bool nir_deref_mode_must_be_compiler_rs_extern(const nir_deref_instr *deref, nir_variable_mode modes) { return nir_deref_mode_must_be(deref, modes); }
bool nir_deref_mode_is_compiler_rs_extern(const nir_deref_instr *deref, nir_variable_mode mode) { return nir_deref_mode_is(deref, mode); }
bool nir_deref_mode_is_one_of_compiler_rs_extern(const nir_deref_instr *deref, nir_variable_mode modes) { return nir_deref_mode_is_one_of(deref, modes); }
bool nir_deref_mode_is_in_set_compiler_rs_extern(const nir_deref_instr *deref, nir_variable_mode modes) { return nir_deref_mode_is_in_set(deref, modes); }
nir_deref_instr * nir_src_as_deref_compiler_rs_extern(nir_src src) { return nir_src_as_deref(src); }
bool nir_deref_instr_is_arr_compiler_rs_extern(const nir_deref_instr *deref) { return nir_deref_instr_is_arr(deref); }
nir_deref_instr * nir_deref_instr_parent_compiler_rs_extern(const nir_deref_instr *instr) { return nir_deref_instr_parent(instr); }
nir_cmat_reduce nir_cmat_call_reduce_flags_compiler_rs_extern(nir_cmat_call_instr *call) { return nir_cmat_call_reduce_flags(call); }
struct nir_cmat_tensor_load nir_cmat_call_tensor_load_info_compiler_rs_extern(nir_cmat_call_instr *call) { return nir_cmat_call_tensor_load_info(call); }
void nir_cmat_call_set_tensor_load_info_compiler_rs_extern(nir_cmat_call_instr *call, struct nir_cmat_tensor_load tl) { nir_cmat_call_set_tensor_load_info(call, tl); }
struct glsl_cmat_description nir_cmat_call_cmat_desc_compiler_rs_extern(nir_cmat_call_instr *call) { return nir_cmat_call_cmat_desc(call); }
void nir_cmat_call_set_cmat_desc_compiler_rs_extern(nir_cmat_call_instr *call, struct glsl_cmat_description desc) { nir_cmat_call_set_cmat_desc(call, desc); }
void nir_cmat_call_dup_cmat_desc_compiler_rs_extern(nir_cmat_call_instr *dest, nir_cmat_call_instr *src) { nir_cmat_call_dup_cmat_desc(dest, src); }
int nir_intrinsic_base_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_base(instr); }
void nir_intrinsic_set_base_compiler_rs_extern(nir_intrinsic_instr *instr, int val) { nir_intrinsic_set_base(instr, val); }
bool nir_intrinsic_has_base_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_base(instr); }
unsigned int nir_intrinsic_write_mask_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_write_mask(instr); }
void nir_intrinsic_set_write_mask_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_write_mask(instr, val); }
bool nir_intrinsic_has_write_mask_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_write_mask(instr); }
unsigned int nir_intrinsic_enabled_channels_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_enabled_channels(instr); }
void nir_intrinsic_set_enabled_channels_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_enabled_channels(instr, val); }
bool nir_intrinsic_has_enabled_channels_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_enabled_channels(instr); }
unsigned int nir_intrinsic_target_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_target(instr); }
void nir_intrinsic_set_target_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_target(instr, val); }
bool nir_intrinsic_has_target_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_target(instr); }
unsigned int nir_intrinsic_stream_id_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_stream_id(instr); }
void nir_intrinsic_set_stream_id_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_stream_id(instr, val); }
bool nir_intrinsic_has_stream_id_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_stream_id(instr); }
unsigned int nir_intrinsic_ucp_id_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_ucp_id(instr); }
void nir_intrinsic_set_ucp_id_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_ucp_id(instr, val); }
bool nir_intrinsic_has_ucp_id_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_ucp_id(instr); }
unsigned int nir_intrinsic_range_base_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_range_base(instr); }
void nir_intrinsic_set_range_base_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_range_base(instr, val); }
bool nir_intrinsic_has_range_base_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_range_base(instr); }
unsigned int nir_intrinsic_range_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_range(instr); }
void nir_intrinsic_set_range_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_range(instr, val); }
bool nir_intrinsic_has_range_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_range(instr); }
unsigned int nir_intrinsic_desc_set_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_desc_set(instr); }
void nir_intrinsic_set_desc_set_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_desc_set(instr, val); }
bool nir_intrinsic_has_desc_set_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_desc_set(instr); }
unsigned int nir_intrinsic_binding_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_binding(instr); }
void nir_intrinsic_set_binding_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_binding(instr, val); }
bool nir_intrinsic_has_binding_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_binding(instr); }
unsigned int nir_intrinsic_component_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_component(instr); }
void nir_intrinsic_set_component_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_component(instr, val); }
bool nir_intrinsic_has_component_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_component(instr); }
unsigned int nir_intrinsic_column_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_column(instr); }
void nir_intrinsic_set_column_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_column(instr, val); }
bool nir_intrinsic_has_column_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_column(instr); }
unsigned int nir_intrinsic_interp_mode_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_interp_mode(instr); }
void nir_intrinsic_set_interp_mode_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_interp_mode(instr, val); }
bool nir_intrinsic_has_interp_mode_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_interp_mode(instr); }
unsigned int nir_intrinsic_reduction_op_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_reduction_op(instr); }
void nir_intrinsic_set_reduction_op_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_reduction_op(instr, val); }
bool nir_intrinsic_has_reduction_op_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_reduction_op(instr); }
unsigned int nir_intrinsic_cluster_size_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_cluster_size(instr); }
void nir_intrinsic_set_cluster_size_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_cluster_size(instr, val); }
bool nir_intrinsic_has_cluster_size_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_cluster_size(instr); }
unsigned int nir_intrinsic_param_idx_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_param_idx(instr); }
void nir_intrinsic_set_param_idx_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_param_idx(instr, val); }
bool nir_intrinsic_has_param_idx_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_param_idx(instr); }
enum glsl_sampler_dim nir_intrinsic_image_dim_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_image_dim(instr); }
void nir_intrinsic_set_image_dim_compiler_rs_extern(nir_intrinsic_instr *instr, enum glsl_sampler_dim val) { nir_intrinsic_set_image_dim(instr, val); }
bool nir_intrinsic_has_image_dim_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_image_dim(instr); }
bool nir_intrinsic_image_array_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_image_array(instr); }
void nir_intrinsic_set_image_array_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_image_array(instr, val); }
bool nir_intrinsic_has_image_array_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_image_array(instr); }
enum pipe_format nir_intrinsic_format_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_format(instr); }
void nir_intrinsic_set_format_compiler_rs_extern(nir_intrinsic_instr *instr, enum pipe_format val) { nir_intrinsic_set_format(instr, val); }
bool nir_intrinsic_has_format_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_format(instr); }
enum gl_access_qualifier nir_intrinsic_access_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_access(instr); }
void nir_intrinsic_set_access_compiler_rs_extern(nir_intrinsic_instr *instr, enum gl_access_qualifier val) { nir_intrinsic_set_access(instr, val); }
bool nir_intrinsic_has_access_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_access(instr); }
unsigned int nir_intrinsic_call_idx_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_call_idx(instr); }
void nir_intrinsic_set_call_idx_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_call_idx(instr, val); }
bool nir_intrinsic_has_call_idx_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_call_idx(instr); }
unsigned int nir_intrinsic_stack_size_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_stack_size(instr); }
void nir_intrinsic_set_stack_size_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_stack_size(instr, val); }
bool nir_intrinsic_has_stack_size_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_stack_size(instr); }
unsigned int nir_intrinsic_align_mul_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_align_mul(instr); }
void nir_intrinsic_set_align_mul_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_align_mul(instr, val); }
bool nir_intrinsic_has_align_mul_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_align_mul(instr); }
unsigned int nir_intrinsic_align_offset_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_align_offset(instr); }
void nir_intrinsic_set_align_offset_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_align_offset(instr, val); }
bool nir_intrinsic_has_align_offset_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_align_offset(instr); }
unsigned int nir_intrinsic_offset_shift_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_offset_shift(instr); }
void nir_intrinsic_set_offset_shift_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_offset_shift(instr, val); }
bool nir_intrinsic_has_offset_shift_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_offset_shift(instr); }
unsigned int nir_intrinsic_offset_shift_nv_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_offset_shift_nv(instr); }
void nir_intrinsic_set_offset_shift_nv_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_offset_shift_nv(instr, val); }
bool nir_intrinsic_has_offset_shift_nv_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_offset_shift_nv(instr); }
nir_descriptor_type nir_intrinsic_desc_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_desc_type(instr); }
void nir_intrinsic_set_desc_type_compiler_rs_extern(nir_intrinsic_instr *instr, nir_descriptor_type val) { nir_intrinsic_set_desc_type(instr, val); }
bool nir_intrinsic_has_desc_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_desc_type(instr); }
nir_resource_type nir_intrinsic_resource_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_resource_type(instr); }
void nir_intrinsic_set_resource_type_compiler_rs_extern(nir_intrinsic_instr *instr, nir_resource_type val) { nir_intrinsic_set_resource_type(instr, val); }
bool nir_intrinsic_has_resource_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_resource_type(instr); }
nir_alu_type nir_intrinsic_src_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_src_type(instr); }
void nir_intrinsic_set_src_type_compiler_rs_extern(nir_intrinsic_instr *instr, nir_alu_type val) { nir_intrinsic_set_src_type(instr, val); }
bool nir_intrinsic_has_src_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_src_type(instr); }
nir_alu_type nir_intrinsic_dest_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_dest_type(instr); }
void nir_intrinsic_set_dest_type_compiler_rs_extern(nir_intrinsic_instr *instr, nir_alu_type val) { nir_intrinsic_set_dest_type(instr, val); }
bool nir_intrinsic_has_dest_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_dest_type(instr); }
enum glsl_base_type nir_intrinsic_src_base_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_src_base_type(instr); }
void nir_intrinsic_set_src_base_type_compiler_rs_extern(nir_intrinsic_instr *instr, enum glsl_base_type val) { nir_intrinsic_set_src_base_type(instr, val); }
bool nir_intrinsic_has_src_base_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_src_base_type(instr); }
enum glsl_base_type nir_intrinsic_src_base_type2_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_src_base_type2(instr); }
void nir_intrinsic_set_src_base_type2_compiler_rs_extern(nir_intrinsic_instr *instr, enum glsl_base_type val) { nir_intrinsic_set_src_base_type2(instr, val); }
bool nir_intrinsic_has_src_base_type2_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_src_base_type2(instr); }
enum glsl_base_type nir_intrinsic_dest_base_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_dest_base_type(instr); }
void nir_intrinsic_set_dest_base_type_compiler_rs_extern(nir_intrinsic_instr *instr, enum glsl_base_type val) { nir_intrinsic_set_dest_base_type(instr, val); }
bool nir_intrinsic_has_dest_base_type_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_dest_base_type(instr); }
unsigned int nir_intrinsic_swizzle_mask_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_swizzle_mask(instr); }
void nir_intrinsic_set_swizzle_mask_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_swizzle_mask(instr, val); }
bool nir_intrinsic_has_swizzle_mask_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_swizzle_mask(instr); }
bool nir_intrinsic_fetch_inactive_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_fetch_inactive(instr); }
void nir_intrinsic_set_fetch_inactive_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_fetch_inactive(instr, val); }
bool nir_intrinsic_has_fetch_inactive_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_fetch_inactive(instr); }
uint8_t nir_intrinsic_offset0_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_offset0(instr); }
void nir_intrinsic_set_offset0_compiler_rs_extern(nir_intrinsic_instr *instr, uint8_t val) { nir_intrinsic_set_offset0(instr, val); }
bool nir_intrinsic_has_offset0_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_offset0(instr); }
uint8_t nir_intrinsic_offset1_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_offset1(instr); }
void nir_intrinsic_set_offset1_compiler_rs_extern(nir_intrinsic_instr *instr, uint8_t val) { nir_intrinsic_set_offset1(instr, val); }
bool nir_intrinsic_has_offset1_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_offset1(instr); }
bool nir_intrinsic_st64_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_st64(instr); }
void nir_intrinsic_set_st64_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_st64(instr, val); }
bool nir_intrinsic_has_st64_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_st64(instr); }
unsigned int nir_intrinsic_arg_upper_bound_u32_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_arg_upper_bound_u32_amd(instr); }
void nir_intrinsic_set_arg_upper_bound_u32_amd_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_arg_upper_bound_u32_amd(instr, val); }
bool nir_intrinsic_has_arg_upper_bound_u32_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_arg_upper_bound_u32_amd(instr); }
unsigned int nir_intrinsic_arg_num_lsb_zero_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_arg_num_lsb_zero(instr); }
void nir_intrinsic_set_arg_num_lsb_zero_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_arg_num_lsb_zero(instr, val); }
bool nir_intrinsic_has_arg_num_lsb_zero_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_arg_num_lsb_zero(instr); }
enum gl_access_qualifier nir_intrinsic_dst_access_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_dst_access(instr); }
void nir_intrinsic_set_dst_access_compiler_rs_extern(nir_intrinsic_instr *instr, enum gl_access_qualifier val) { nir_intrinsic_set_dst_access(instr, val); }
bool nir_intrinsic_has_dst_access_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_dst_access(instr); }
enum gl_access_qualifier nir_intrinsic_src_access_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_src_access(instr); }
void nir_intrinsic_set_src_access_compiler_rs_extern(nir_intrinsic_instr *instr, enum gl_access_qualifier val) { nir_intrinsic_set_src_access(instr, val); }
bool nir_intrinsic_has_src_access_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_src_access(instr); }
unsigned int nir_intrinsic_driver_location_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_driver_location(instr); }
void nir_intrinsic_set_driver_location_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_driver_location(instr, val); }
bool nir_intrinsic_has_driver_location_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_driver_location(instr); }
nir_memory_semantics nir_intrinsic_memory_semantics_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_memory_semantics(instr); }
void nir_intrinsic_set_memory_semantics_compiler_rs_extern(nir_intrinsic_instr *instr, nir_memory_semantics val) { nir_intrinsic_set_memory_semantics(instr, val); }
bool nir_intrinsic_has_memory_semantics_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_memory_semantics(instr); }
nir_variable_mode nir_intrinsic_memory_modes_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_memory_modes(instr); }
void nir_intrinsic_set_memory_modes_compiler_rs_extern(nir_intrinsic_instr *instr, nir_variable_mode val) { nir_intrinsic_set_memory_modes(instr, val); }
bool nir_intrinsic_has_memory_modes_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_memory_modes(instr); }
mesa_scope nir_intrinsic_memory_scope_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_memory_scope(instr); }
void nir_intrinsic_set_memory_scope_compiler_rs_extern(nir_intrinsic_instr *instr, mesa_scope val) { nir_intrinsic_set_memory_scope(instr, val); }
bool nir_intrinsic_has_memory_scope_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_memory_scope(instr); }
mesa_scope nir_intrinsic_execution_scope_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_execution_scope(instr); }
void nir_intrinsic_set_execution_scope_compiler_rs_extern(nir_intrinsic_instr *instr, mesa_scope val) { nir_intrinsic_set_execution_scope(instr, val); }
bool nir_intrinsic_has_execution_scope_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_execution_scope(instr); }
struct nir_io_semantics nir_intrinsic_io_semantics_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_io_semantics(instr); }
void nir_intrinsic_set_io_semantics_compiler_rs_extern(nir_intrinsic_instr *instr, struct nir_io_semantics val) { nir_intrinsic_set_io_semantics(instr, val); }
bool nir_intrinsic_has_io_semantics_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_io_semantics(instr); }
struct nir_ps_input_info_amd nir_intrinsic_ps_input_info_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_ps_input_info_amd(instr); }
void nir_intrinsic_set_ps_input_info_amd_compiler_rs_extern(nir_intrinsic_instr *instr, struct nir_ps_input_info_amd val) { nir_intrinsic_set_ps_input_info_amd(instr, val); }
bool nir_intrinsic_has_ps_input_info_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_ps_input_info_amd(instr); }
struct nir_io_xfb nir_intrinsic_io_xfb_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_io_xfb(instr); }
void nir_intrinsic_set_io_xfb_compiler_rs_extern(nir_intrinsic_instr *instr, struct nir_io_xfb val) { nir_intrinsic_set_io_xfb(instr, val); }
bool nir_intrinsic_has_io_xfb_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_io_xfb(instr); }
nir_ray_query_value nir_intrinsic_ray_query_value_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_ray_query_value(instr); }
void nir_intrinsic_set_ray_query_value_compiler_rs_extern(nir_intrinsic_instr *instr, nir_ray_query_value val) { nir_intrinsic_set_ray_query_value(instr, val); }
bool nir_intrinsic_has_ray_query_value_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_ray_query_value(instr); }
bool nir_intrinsic_committed_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_committed(instr); }
void nir_intrinsic_set_committed_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_committed(instr, val); }
bool nir_intrinsic_has_committed_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_committed(instr); }
nir_rounding_mode nir_intrinsic_rounding_mode_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_rounding_mode(instr); }
void nir_intrinsic_set_rounding_mode_compiler_rs_extern(nir_intrinsic_instr *instr, nir_rounding_mode val) { nir_intrinsic_set_rounding_mode(instr, val); }
bool nir_intrinsic_has_rounding_mode_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_rounding_mode(instr); }
unsigned int nir_intrinsic_saturate_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_saturate(instr); }
void nir_intrinsic_set_saturate_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_saturate(instr, val); }
bool nir_intrinsic_has_saturate_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_saturate(instr); }
bool nir_intrinsic_synchronous_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_synchronous(instr); }
void nir_intrinsic_set_synchronous_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_synchronous(instr, val); }
bool nir_intrinsic_has_synchronous_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_synchronous(instr); }
unsigned int nir_intrinsic_value_id_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_value_id(instr); }
void nir_intrinsic_set_value_id_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_value_id(instr, val); }
bool nir_intrinsic_has_value_id_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_value_id(instr); }
bool nir_intrinsic_sign_extend_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_sign_extend(instr); }
void nir_intrinsic_set_sign_extend_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_sign_extend(instr, val); }
bool nir_intrinsic_has_sign_extend_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_sign_extend(instr); }
unsigned int nir_intrinsic_flags_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_flags(instr); }
void nir_intrinsic_set_flags_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_flags(instr, val); }
bool nir_intrinsic_has_flags_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_flags(instr); }
nir_atomic_op nir_intrinsic_atomic_op_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_atomic_op(instr); }
void nir_intrinsic_set_atomic_op_compiler_rs_extern(nir_intrinsic_instr *instr, nir_atomic_op val) { nir_intrinsic_set_atomic_op(instr, val); }
bool nir_intrinsic_has_atomic_op_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_atomic_op(instr); }
unsigned int nir_intrinsic_resource_block_intel_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_resource_block_intel(instr); }
void nir_intrinsic_set_resource_block_intel_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_resource_block_intel(instr, val); }
bool nir_intrinsic_has_resource_block_intel_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_resource_block_intel(instr); }
nir_resource_data_intel nir_intrinsic_resource_access_intel_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_resource_access_intel(instr); }
void nir_intrinsic_set_resource_access_intel_compiler_rs_extern(nir_intrinsic_instr *instr, nir_resource_data_intel val) { nir_intrinsic_set_resource_access_intel(instr, val); }
bool nir_intrinsic_has_resource_access_intel_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_resource_access_intel(instr); }
uint64_t nir_intrinsic_inactive_value_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_inactive_value(instr); }
void nir_intrinsic_set_inactive_value_compiler_rs_extern(nir_intrinsic_instr *instr, uint64_t val) { nir_intrinsic_set_inactive_value(instr, val); }
bool nir_intrinsic_has_inactive_value_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_inactive_value(instr); }
unsigned int nir_intrinsic_num_components_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_num_components(instr); }
void nir_intrinsic_set_num_components_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_num_components(instr, val); }
bool nir_intrinsic_has_num_components_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_num_components(instr); }
unsigned int nir_intrinsic_num_array_elems_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_num_array_elems(instr); }
void nir_intrinsic_set_num_array_elems_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_num_array_elems(instr, val); }
bool nir_intrinsic_has_num_array_elems_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_num_array_elems(instr); }
unsigned int nir_intrinsic_bit_size_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_bit_size(instr); }
void nir_intrinsic_set_bit_size_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_bit_size(instr, val); }
bool nir_intrinsic_has_bit_size_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_bit_size(instr); }
bool nir_intrinsic_divergent_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_divergent(instr); }
void nir_intrinsic_set_divergent_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_divergent(instr, val); }
bool nir_intrinsic_has_divergent_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_divergent(instr); }
bool nir_intrinsic_legacy_fabs_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_legacy_fabs(instr); }
void nir_intrinsic_set_legacy_fabs_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_legacy_fabs(instr, val); }
bool nir_intrinsic_has_legacy_fabs_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_legacy_fabs(instr); }
bool nir_intrinsic_legacy_fneg_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_legacy_fneg(instr); }
void nir_intrinsic_set_legacy_fneg_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_legacy_fneg(instr, val); }
bool nir_intrinsic_has_legacy_fneg_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_legacy_fneg(instr); }
bool nir_intrinsic_legacy_fsat_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_legacy_fsat(instr); }
void nir_intrinsic_set_legacy_fsat_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_legacy_fsat(instr, val); }
bool nir_intrinsic_has_legacy_fsat_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_legacy_fsat(instr); }
struct glsl_cmat_description nir_intrinsic_cmat_desc_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_cmat_desc(instr); }
void nir_intrinsic_set_cmat_desc_compiler_rs_extern(nir_intrinsic_instr *instr, struct glsl_cmat_description val) { nir_intrinsic_set_cmat_desc(instr, val); }
bool nir_intrinsic_has_cmat_desc_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_cmat_desc(instr); }
enum glsl_matrix_layout nir_intrinsic_matrix_layout_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_matrix_layout(instr); }
void nir_intrinsic_set_matrix_layout_compiler_rs_extern(nir_intrinsic_instr *instr, enum glsl_matrix_layout val) { nir_intrinsic_set_matrix_layout(instr, val); }
bool nir_intrinsic_has_matrix_layout_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_matrix_layout(instr); }
nir_cmat_signed nir_intrinsic_cmat_signed_mask_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_cmat_signed_mask(instr); }
void nir_intrinsic_set_cmat_signed_mask_compiler_rs_extern(nir_intrinsic_instr *instr, nir_cmat_signed val) { nir_intrinsic_set_cmat_signed_mask(instr, val); }
bool nir_intrinsic_has_cmat_signed_mask_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_cmat_signed_mask(instr); }
nir_op nir_intrinsic_alu_op_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_alu_op(instr); }
void nir_intrinsic_set_alu_op_compiler_rs_extern(nir_intrinsic_instr *instr, nir_op val) { nir_intrinsic_set_alu_op(instr, val); }
bool nir_intrinsic_has_alu_op_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_alu_op(instr); }
unsigned int nir_intrinsic_neg_lo_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_neg_lo_amd(instr); }
void nir_intrinsic_set_neg_lo_amd_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_neg_lo_amd(instr, val); }
bool nir_intrinsic_has_neg_lo_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_neg_lo_amd(instr); }
unsigned int nir_intrinsic_neg_hi_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_neg_hi_amd(instr); }
void nir_intrinsic_set_neg_hi_amd_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_neg_hi_amd(instr, val); }
bool nir_intrinsic_has_neg_hi_amd_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_neg_hi_amd(instr); }
unsigned int nir_intrinsic_systolic_depth_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_systolic_depth(instr); }
void nir_intrinsic_set_systolic_depth_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_systolic_depth(instr, val); }
bool nir_intrinsic_has_systolic_depth_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_systolic_depth(instr); }
unsigned int nir_intrinsic_repeat_count_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_repeat_count(instr); }
void nir_intrinsic_set_repeat_count_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_repeat_count(instr, val); }
bool nir_intrinsic_has_repeat_count_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_repeat_count(instr); }
struct glsl_cmat_description nir_intrinsic_dst_cmat_desc_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_dst_cmat_desc(instr); }
void nir_intrinsic_set_dst_cmat_desc_compiler_rs_extern(nir_intrinsic_instr *instr, struct glsl_cmat_description val) { nir_intrinsic_set_dst_cmat_desc(instr, val); }
bool nir_intrinsic_has_dst_cmat_desc_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_dst_cmat_desc(instr); }
struct glsl_cmat_description nir_intrinsic_src_cmat_desc_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_src_cmat_desc(instr); }
void nir_intrinsic_set_src_cmat_desc_compiler_rs_extern(nir_intrinsic_instr *instr, struct glsl_cmat_description val) { nir_intrinsic_set_src_cmat_desc(instr, val); }
bool nir_intrinsic_has_src_cmat_desc_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_src_cmat_desc(instr); }
bool nir_intrinsic_explicit_coord_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_explicit_coord(instr); }
void nir_intrinsic_set_explicit_coord_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_explicit_coord(instr, val); }
bool nir_intrinsic_has_explicit_coord_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_explicit_coord(instr); }
bool nir_intrinsic_src_is_reg_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_src_is_reg(instr); }
void nir_intrinsic_set_src_is_reg_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_src_is_reg(instr, val); }
bool nir_intrinsic_has_src_is_reg_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_src_is_reg(instr); }
bool nir_intrinsic_dst_is_reg_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_dst_is_reg(instr); }
void nir_intrinsic_set_dst_is_reg_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_dst_is_reg(instr, val); }
bool nir_intrinsic_has_dst_is_reg_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_dst_is_reg(instr); }
unsigned int nir_intrinsic_fmt_idx_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_fmt_idx(instr); }
void nir_intrinsic_set_fmt_idx_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_fmt_idx(instr, val); }
bool nir_intrinsic_has_fmt_idx_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_fmt_idx(instr); }
unsigned int nir_intrinsic_num_matrices_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_num_matrices(instr); }
void nir_intrinsic_set_num_matrices_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_num_matrices(instr, val); }
bool nir_intrinsic_has_num_matrices_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_num_matrices(instr); }
nir_preamble_class nir_intrinsic_preamble_class_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_preamble_class(instr); }
void nir_intrinsic_set_preamble_class_compiler_rs_extern(nir_intrinsic_instr *instr, nir_preamble_class val) { nir_intrinsic_set_preamble_class(instr, val); }
bool nir_intrinsic_has_preamble_class_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_preamble_class(instr); }
unsigned int nir_intrinsic_fp_math_ctrl_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_fp_math_ctrl(instr); }
void nir_intrinsic_set_fp_math_ctrl_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_fp_math_ctrl(instr, val); }
bool nir_intrinsic_has_fp_math_ctrl_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_fp_math_ctrl(instr); }
bool nir_intrinsic_vector_payload_intel_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_vector_payload_intel(instr); }
void nir_intrinsic_set_vector_payload_intel_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_vector_payload_intel(instr, val); }
bool nir_intrinsic_has_vector_payload_intel_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_vector_payload_intel(instr); }
uint16_t nir_intrinsic_smp_flags_pco_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_smp_flags_pco(instr); }
void nir_intrinsic_set_smp_flags_pco_compiler_rs_extern(nir_intrinsic_instr *instr, uint16_t val) { nir_intrinsic_set_smp_flags_pco(instr, val); }
bool nir_intrinsic_has_smp_flags_pco_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_smp_flags_pco(instr); }
unsigned int nir_intrinsic_mutex_id_pco_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_mutex_id_pco(instr); }
void nir_intrinsic_set_mutex_id_pco_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_mutex_id_pco(instr, val); }
bool nir_intrinsic_has_mutex_id_pco_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_mutex_id_pco(instr); }
unsigned int nir_intrinsic_mutex_op_pco_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_mutex_op_pco(instr); }
void nir_intrinsic_set_mutex_op_pco_compiler_rs_extern(nir_intrinsic_instr *instr, unsigned int val) { nir_intrinsic_set_mutex_op_pco(instr, val); }
bool nir_intrinsic_has_mutex_op_pco_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_mutex_op_pco(instr); }
bool nir_intrinsic_freep_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_freep(instr); }
void nir_intrinsic_set_freep_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_freep(instr, val); }
bool nir_intrinsic_has_freep_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_freep(instr); }
bool nir_intrinsic_scale_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_scale(instr); }
void nir_intrinsic_set_scale_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_scale(instr, val); }
bool nir_intrinsic_has_scale_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_scale(instr); }
bool nir_intrinsic_roundzero_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_roundzero(instr); }
void nir_intrinsic_set_roundzero_compiler_rs_extern(nir_intrinsic_instr *instr, bool val) { nir_intrinsic_set_roundzero(instr, val); }
bool nir_intrinsic_has_roundzero_compiler_rs_extern(const nir_intrinsic_instr *instr) { return nir_intrinsic_has_roundzero(instr); }
unsigned int nir_intrinsic_index_size_compiler_rs_extern(nir_intrinsic_index_flag index) { return nir_intrinsic_index_size(index); }
void nir_intrinsic_set_align_compiler_rs_extern(nir_intrinsic_instr *intrin, unsigned int align_mul, unsigned int align_offset) { nir_intrinsic_set_align(intrin, align_mul, align_offset); }
uint32_t nir_combined_align_compiler_rs_extern(uint32_t align_mul, uint32_t align_offset) { return nir_combined_align(align_mul, align_offset); }
unsigned int nir_intrinsic_align_compiler_rs_extern(const nir_intrinsic_instr *intrin) { return nir_intrinsic_align(intrin); }
bool nir_intrinsic_has_align_compiler_rs_extern(const nir_intrinsic_instr *intrin) { return nir_intrinsic_has_align(intrin); }
bool nir_intrinsic_has_semantic_compiler_rs_extern(const nir_intrinsic_instr *intr, nir_intrinsic_semantic_flag flag) { return nir_intrinsic_has_semantic(intr, flag); }
bool nir_intrinsic_is_ray_query_compiler_rs_extern(nir_intrinsic_op intrinsic) { return nir_intrinsic_is_ray_query(intrinsic); }
unsigned int nir_tex_instr_dest_size_compiler_rs_extern(const nir_tex_instr *instr) { return nir_tex_instr_dest_size(instr); }
int nir_tex_instr_src_index_compiler_rs_extern(const nir_tex_instr *instr, nir_tex_src_type type) { return nir_tex_instr_src_index(instr, type); }
nir_def * nir_get_tex_src_compiler_rs_extern(nir_tex_instr *tex, nir_tex_src_type type_) { return nir_get_tex_src(tex, type_); }
nir_deref_instr * nir_get_tex_deref_compiler_rs_extern(nir_tex_instr *tex, nir_tex_src_type type_) { return nir_get_tex_deref(tex, type_); }
nir_def * nir_steal_tex_src_compiler_rs_extern(nir_tex_instr *tex, nir_tex_src_type type_) { return nir_steal_tex_src(tex, type_); }
nir_deref_instr * nir_steal_tex_deref_compiler_rs_extern(nir_tex_instr *tex, nir_tex_src_type type_) { return nir_steal_tex_deref(tex, type_); }
nir_phi_src * nir_phi_get_src_from_block_compiler_rs_extern(nir_phi_instr *phi, nir_block *block) { return nir_phi_get_src_from_block(phi, block); }
nir_instr * nir_def_instr_nonconst_compiler_rs_extern(nir_def *def) { return nir_def_instr_nonconst(def); }
const nir_instr * nir_def_instr_const_compiler_rs_extern(const nir_def *def) { return nir_def_instr_const(def); }
nir_block * nir_def_block_compiler_rs_extern(nir_def *def) { return nir_def_block(def); }
nir_instr_type nir_def_instr_type_compiler_rs_extern(const nir_def *def) { return nir_def_instr_type(def); }
nir_alu_instr * nir_instr_as_alu_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_alu(parent); }
nir_deref_instr * nir_instr_as_deref_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_deref(parent); }
nir_call_instr * nir_instr_as_call_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_call(parent); }
nir_jump_instr * nir_instr_as_jump_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_jump(parent); }
nir_tex_instr * nir_instr_as_tex_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_tex(parent); }
nir_intrinsic_instr * nir_instr_as_intrinsic_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_intrinsic(parent); }
nir_load_const_instr * nir_instr_as_load_const_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_load_const(parent); }
nir_undef_instr * nir_instr_as_undef_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_undef(parent); }
nir_phi_instr * nir_instr_as_phi_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_phi(parent); }
nir_cmat_call_instr * nir_instr_as_cmat_call_compiler_rs_extern(const nir_instr *parent) { return nir_instr_as_cmat_call(parent); }
nir_alu_instr * nir_def_as_alu_compiler_rs_extern(const nir_def *def) { return nir_def_as_alu(def); }
bool nir_def_is_alu_compiler_rs_extern(const nir_def *def) { return nir_def_is_alu(def); }
nir_alu_instr * nir_def_as_alu_or_null_compiler_rs_extern(const nir_def *def) { return nir_def_as_alu_or_null(def); }
bool nir_src_is_alu_compiler_rs_extern(nir_src src) { return nir_src_is_alu(src); }
bool nir_scalar_is_alu_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_alu(s); }
nir_alu_instr * nir_src_as_alu_compiler_rs_extern(nir_src src) { return nir_src_as_alu(src); }
nir_alu_instr * nir_scalar_as_alu_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_alu(s); }
nir_intrinsic_instr * nir_def_as_intrinsic_compiler_rs_extern(const nir_def *def) { return nir_def_as_intrinsic(def); }
bool nir_def_is_intrinsic_compiler_rs_extern(const nir_def *def) { return nir_def_is_intrinsic(def); }
nir_intrinsic_instr * nir_def_as_intrinsic_or_null_compiler_rs_extern(const nir_def *def) { return nir_def_as_intrinsic_or_null(def); }
bool nir_src_is_intrinsic_compiler_rs_extern(nir_src src) { return nir_src_is_intrinsic(src); }
bool nir_scalar_is_intrinsic_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_intrinsic(s); }
nir_intrinsic_instr * nir_src_as_intrinsic_compiler_rs_extern(nir_src src) { return nir_src_as_intrinsic(src); }
nir_intrinsic_instr * nir_scalar_as_intrinsic_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_intrinsic(s); }
nir_tex_instr * nir_def_as_tex_compiler_rs_extern(const nir_def *def) { return nir_def_as_tex(def); }
bool nir_def_is_tex_compiler_rs_extern(const nir_def *def) { return nir_def_is_tex(def); }
nir_tex_instr * nir_def_as_tex_or_null_compiler_rs_extern(const nir_def *def) { return nir_def_as_tex_or_null(def); }
bool nir_src_is_tex_compiler_rs_extern(nir_src src) { return nir_src_is_tex(src); }
bool nir_scalar_is_tex_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_tex(s); }
nir_tex_instr * nir_src_as_tex_compiler_rs_extern(nir_src src) { return nir_src_as_tex(src); }
nir_tex_instr * nir_scalar_as_tex_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_tex(s); }
nir_phi_instr * nir_def_as_phi_compiler_rs_extern(const nir_def *def) { return nir_def_as_phi(def); }
bool nir_def_is_phi_compiler_rs_extern(const nir_def *def) { return nir_def_is_phi(def); }
nir_phi_instr * nir_def_as_phi_or_null_compiler_rs_extern(const nir_def *def) { return nir_def_as_phi_or_null(def); }
bool nir_src_is_phi_compiler_rs_extern(nir_src src) { return nir_src_is_phi(src); }
bool nir_scalar_is_phi_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_phi(s); }
nir_phi_instr * nir_src_as_phi_compiler_rs_extern(nir_src src) { return nir_src_as_phi(src); }
nir_phi_instr * nir_scalar_as_phi_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_phi(s); }
nir_deref_instr * nir_def_as_deref_compiler_rs_extern(const nir_def *def) { return nir_def_as_deref(def); }
bool nir_def_is_deref_compiler_rs_extern(const nir_def *def) { return nir_def_is_deref(def); }
nir_deref_instr * nir_def_as_deref_or_null_compiler_rs_extern(const nir_def *def) { return nir_def_as_deref_or_null(def); }
bool nir_src_is_deref_compiler_rs_extern(nir_src src) { return nir_src_is_deref(src); }
bool nir_scalar_is_deref_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_deref(s); }
nir_deref_instr * nir_scalar_as_deref_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_deref(s); }
nir_load_const_instr * nir_def_as_load_const_compiler_rs_extern(const nir_def *def) { return nir_def_as_load_const(def); }
bool nir_def_is_const_compiler_rs_extern(const nir_def *def) { return nir_def_is_const(def); }
nir_load_const_instr * nir_def_as_load_const_or_null_compiler_rs_extern(const nir_def *def) { return nir_def_as_load_const_or_null(def); }
bool nir_src_is_const_compiler_rs_extern(nir_src src) { return nir_src_is_const(src); }
bool nir_scalar_is_const_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_const(s); }
nir_load_const_instr * nir_src_as_load_const_compiler_rs_extern(nir_src src) { return nir_src_as_load_const(src); }
nir_load_const_instr * nir_scalar_as_load_const_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_load_const(s); }
nir_undef_instr * nir_def_as_undef_compiler_rs_extern(const nir_def *def) { return nir_def_as_undef(def); }
bool nir_def_is_undef_compiler_rs_extern(const nir_def *def) { return nir_def_is_undef(def); }
nir_undef_instr * nir_def_as_undef_or_null_compiler_rs_extern(const nir_def *def) { return nir_def_as_undef_or_null(def); }
bool nir_src_is_undef_compiler_rs_extern(nir_src src) { return nir_src_is_undef(src); }
bool nir_scalar_is_undef_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_undef(s); }
nir_undef_instr * nir_src_as_undef_compiler_rs_extern(nir_src src) { return nir_src_as_undef(src); }
nir_undef_instr * nir_scalar_as_undef_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_undef(s); }
int64_t nir_src_comp_as_int_compiler_rs_extern(nir_src src, unsigned int comp) { return nir_src_comp_as_int(src, comp); }
int64_t nir_src_as_int_compiler_rs_extern(nir_src src) { return nir_src_as_int(src); }
uint64_t nir_src_comp_as_uint_compiler_rs_extern(nir_src src, unsigned int comp) { return nir_src_comp_as_uint(src, comp); }
uint64_t nir_src_as_uint_compiler_rs_extern(nir_src src) { return nir_src_as_uint(src); }
bool nir_src_comp_as_bool_compiler_rs_extern(nir_src src, unsigned int comp) { return nir_src_comp_as_bool(src, comp); }
bool nir_src_as_bool_compiler_rs_extern(nir_src src) { return nir_src_as_bool(src); }
double nir_src_comp_as_float_compiler_rs_extern(nir_src src, unsigned int comp) { return nir_src_comp_as_float(src, comp); }
double nir_src_as_float_compiler_rs_extern(nir_src src) { return nir_src_as_float(src); }
bool nir_src_is_zero_compiler_rs_extern(nir_src src) { return nir_src_is_zero(src); }
nir_const_value nir_scalar_as_const_value_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_const_value(s); }
int64_t nir_scalar_as_int_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_int(s); }
uint64_t nir_scalar_as_uint_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_uint(s); }
bool nir_scalar_as_bool_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_bool(s); }
double nir_scalar_as_float_compiler_rs_extern(nir_scalar s) { return nir_scalar_as_float(s); }
bool nir_scalar_is_zero_compiler_rs_extern(nir_scalar s) { return nir_scalar_is_zero(s); }
nir_op nir_scalar_alu_op_compiler_rs_extern(nir_scalar s) { return nir_scalar_alu_op(s); }
nir_intrinsic_op nir_scalar_intrinsic_op_compiler_rs_extern(nir_scalar s) { return nir_scalar_intrinsic_op(s); }
nir_scalar nir_scalar_chase_alu_src_compiler_rs_extern(nir_scalar s, unsigned int alu_src_idx) { return nir_scalar_chase_alu_src(s, alu_src_idx); }
nir_scalar nir_get_scalar_compiler_rs_extern(nir_def *def, unsigned int channel) { return nir_get_scalar(def, channel); }
nir_scalar nir_scalar_resolved_compiler_rs_extern(nir_def *def, unsigned int channel) { return nir_scalar_resolved(def, channel); }
bool nir_scalar_equal_compiler_rs_extern(nir_scalar s1, nir_scalar s2) { return nir_scalar_equal(s1, s2); }
uint64_t nir_alu_src_as_uint_compiler_rs_extern(nir_alu_src src) { return nir_alu_src_as_uint(src); }
uint64_t nir_alu_src_comp_as_uint_compiler_rs_extern(nir_alu_src src, unsigned int comp) { return nir_alu_src_comp_as_uint(src, comp); }
bool nir_alu_src_comp_get_uint_compiler_rs_extern(nir_alu_src src, unsigned int comp, uint64_t *value) { return nir_alu_src_comp_get_uint(src, comp, value); }
size_t nir_block_num_preds_compiler_rs_extern(const nir_block *block) { return nir_block_num_preds(block); }
bool nir_block_has_pred_compiler_rs_extern(const nir_block *block, const nir_block *pred) { return nir_block_has_pred(block, pred); }
void nir_block_add_pred_compiler_rs_extern(nir_block *block, nir_block *pred) { nir_block_add_pred(block, pred); }
void nir_block_remove_pred_compiler_rs_extern(nir_block *block, nir_block *pred) { nir_block_remove_pred(block, pred); }
bool nir_block_is_reachable_compiler_rs_extern(nir_block *b) { return nir_block_is_reachable(b); }
nir_instr * nir_block_first_instr_compiler_rs_extern(nir_block *block) { return nir_block_first_instr(block); }
nir_instr * nir_block_last_instr_compiler_rs_extern(nir_block *block) { return nir_block_last_instr(block); }
bool nir_block_ends_in_jump_compiler_rs_extern(nir_block *block) { return nir_block_ends_in_jump(block); }
bool nir_block_ends_in_return_or_halt_compiler_rs_extern(nir_block *block) { return nir_block_ends_in_return_or_halt(block); }
bool nir_block_ends_in_break_compiler_rs_extern(nir_block *block) { return nir_block_ends_in_break(block); }
nir_phi_instr * nir_first_phi_in_block_compiler_rs_extern(nir_block *block) { return nir_first_phi_in_block(block); }
nir_phi_instr * nir_next_phi_compiler_rs_extern(nir_phi_instr *phi) { return nir_next_phi(phi); }
nir_phi_instr * nir_block_last_phi_instr_compiler_rs_extern(nir_block *block) { return nir_block_last_phi_instr(block); }
bool nir_loop_is_divergent_compiler_rs_extern(nir_loop *loop) { return nir_loop_is_divergent(loop); }
nir_block * nir_start_block_compiler_rs_extern(nir_function_impl *impl) { return nir_start_block(impl); }
nir_block * nir_impl_last_block_compiler_rs_extern(nir_function_impl *impl) { return nir_impl_last_block(impl); }
nir_cf_node * nir_cf_node_next_compiler_rs_extern(nir_cf_node *node) { return nir_cf_node_next(node); }
nir_cf_node * nir_cf_node_prev_compiler_rs_extern(nir_cf_node *node) { return nir_cf_node_prev(node); }
bool nir_cf_node_is_first_compiler_rs_extern(const nir_cf_node *node) { return nir_cf_node_is_first(node); }
bool nir_cf_node_is_last_compiler_rs_extern(const nir_cf_node *node) { return nir_cf_node_is_last(node); }
nir_block * nir_cf_node_as_block_compiler_rs_extern(const nir_cf_node *parent) { return nir_cf_node_as_block(parent); }
nir_if * nir_cf_node_as_if_compiler_rs_extern(const nir_cf_node *parent) { return nir_cf_node_as_if(parent); }
nir_loop * nir_cf_node_as_loop_compiler_rs_extern(const nir_cf_node *parent) { return nir_cf_node_as_loop(parent); }
nir_function_impl * nir_cf_node_as_function_compiler_rs_extern(const nir_cf_node *parent) { return nir_cf_node_as_function(parent); }
nir_block * nir_if_first_then_block_compiler_rs_extern(nir_if *if_stmt) { return nir_if_first_then_block(if_stmt); }
nir_block * nir_if_last_then_block_compiler_rs_extern(nir_if *if_stmt) { return nir_if_last_then_block(if_stmt); }
nir_block * nir_if_first_else_block_compiler_rs_extern(nir_if *if_stmt) { return nir_if_first_else_block(if_stmt); }
nir_block * nir_if_last_else_block_compiler_rs_extern(nir_if *if_stmt) { return nir_if_last_else_block(if_stmt); }
nir_block * nir_loop_first_block_compiler_rs_extern(nir_loop *loop) { return nir_loop_first_block(loop); }
nir_block * nir_loop_last_block_compiler_rs_extern(nir_loop *loop) { return nir_loop_last_block(loop); }
bool nir_loop_has_continue_construct_compiler_rs_extern(const nir_loop *loop) { return nir_loop_has_continue_construct(loop); }
nir_block * nir_loop_first_continue_block_compiler_rs_extern(nir_loop *loop) { return nir_loop_first_continue_block(loop); }
nir_block * nir_loop_last_continue_block_compiler_rs_extern(nir_loop *loop) { return nir_loop_last_continue_block(loop); }
bool nir_cf_list_is_empty_block_compiler_rs_extern(struct exec_list *cf_list) { return nir_cf_list_is_empty_block(cf_list); }
nir_function * nir_foreach_function_with_impl_first_compiler_rs_extern(const nir_shader *shader) { return nir_foreach_function_with_impl_first(shader); }
nir_function_impl * nir_foreach_function_with_impl_next_compiler_rs_extern(nir_function **it) { return nir_foreach_function_with_impl_next(it); }
nir_function_impl * nir_shader_get_entrypoint_compiler_rs_extern(const nir_shader *shader) { return nir_shader_get_entrypoint(shader); }
nir_function * nir_shader_get_function_for_name_compiler_rs_extern(const nir_shader *shader, const char *name) { return nir_shader_get_function_for_name(shader, name); }
nir_variable * nir_deref_instr_get_variable_compiler_rs_extern(const nir_deref_instr *instr) { return nir_deref_instr_get_variable(instr); }
nir_variable * nir_intrinsic_get_var_compiler_rs_extern(const nir_intrinsic_instr *intrin, unsigned int i) { return nir_intrinsic_get_var(intrin, i); }
nir_variable * nir_cmat_call_get_var_compiler_rs_extern(const nir_cmat_call_instr *call, unsigned int i) { return nir_cmat_call_get_var(call, i); }
void nir_function_impl_add_variable_compiler_rs_extern(nir_function_impl *impl, nir_variable *var) { nir_function_impl_add_variable(impl, var); }
void nir_function_set_impl_compiler_rs_extern(nir_function *func, nir_function_impl *impl) { nir_function_set_impl(func, impl); }
bool nir_no_progress_compiler_rs_extern(nir_function_impl *impl) { return nir_no_progress(impl); }
nir_block * nir_cursor_current_block_compiler_rs_extern(nir_cursor cursor) { return nir_cursor_current_block(cursor); }
nir_cursor nir_before_block_compiler_rs_extern(nir_block *block) { return nir_before_block(block); }
nir_cursor nir_after_block_compiler_rs_extern(nir_block *block) { return nir_after_block(block); }
nir_cursor nir_before_instr_compiler_rs_extern(nir_instr *instr) { return nir_before_instr(instr); }
nir_cursor nir_after_instr_compiler_rs_extern(nir_instr *instr) { return nir_after_instr(instr); }
nir_cursor nir_before_block_after_phis_compiler_rs_extern(nir_block *block) { return nir_before_block_after_phis(block); }
nir_cursor nir_after_block_before_jump_compiler_rs_extern(nir_block *block) { return nir_after_block_before_jump(block); }
nir_cursor nir_before_src_compiler_rs_extern(nir_src *src) { return nir_before_src(src); }
nir_cursor nir_before_cf_node_compiler_rs_extern(nir_cf_node *node) { return nir_before_cf_node(node); }
nir_cursor nir_after_cf_node_compiler_rs_extern(nir_cf_node *node) { return nir_after_cf_node(node); }
nir_cursor nir_after_phis_compiler_rs_extern(nir_block *block) { return nir_after_phis(block); }
nir_cursor nir_after_instr_and_phis_compiler_rs_extern(nir_instr *instr) { return nir_after_instr_and_phis(instr); }
nir_cursor nir_after_cf_node_and_phis_compiler_rs_extern(nir_cf_node *node) { return nir_after_cf_node_and_phis(node); }
nir_cursor nir_before_cf_list_compiler_rs_extern(struct exec_list *cf_list) { return nir_before_cf_list(cf_list); }
nir_cursor nir_after_cf_list_compiler_rs_extern(struct exec_list *cf_list) { return nir_after_cf_list(cf_list); }
nir_cursor nir_before_impl_compiler_rs_extern(nir_function_impl *impl) { return nir_before_impl(impl); }
nir_cursor nir_after_impl_compiler_rs_extern(nir_function_impl *impl) { return nir_after_impl(impl); }
nir_cursor nir_before_def_compiler_rs_extern(nir_def *def) { return nir_before_def(def); }
nir_cursor nir_after_def_compiler_rs_extern(nir_def *def) { return nir_after_def(def); }
void nir_instr_insert_before_compiler_rs_extern(nir_instr *instr, nir_instr *before) { nir_instr_insert_before(instr, before); }
void nir_instr_insert_after_compiler_rs_extern(nir_instr *instr, nir_instr *after) { nir_instr_insert_after(instr, after); }
void nir_instr_insert_before_block_compiler_rs_extern(nir_block *block, nir_instr *before) { nir_instr_insert_before_block(block, before); }
void nir_instr_insert_after_block_compiler_rs_extern(nir_block *block, nir_instr *after) { nir_instr_insert_after_block(block, after); }
void nir_instr_insert_before_cf_compiler_rs_extern(nir_cf_node *node, nir_instr *before) { nir_instr_insert_before_cf(node, before); }
void nir_instr_insert_after_cf_compiler_rs_extern(nir_cf_node *node, nir_instr *after) { nir_instr_insert_after_cf(node, after); }
void nir_instr_insert_before_cf_list_compiler_rs_extern(struct exec_list *list, nir_instr *before) { nir_instr_insert_before_cf_list(list, before); }
void nir_instr_insert_after_cf_list_compiler_rs_extern(struct exec_list *list, nir_instr *after) { nir_instr_insert_after_cf_list(list, after); }
nir_cursor nir_instr_remove_compiler_rs_extern(nir_instr *instr) { return nir_instr_remove(instr); }
nir_instr_debug_info * nir_instr_get_debug_info_compiler_rs_extern(nir_instr *instr) { return nir_instr_get_debug_info(instr); }
void * nir_instr_get_gc_pointer_compiler_rs_extern(nir_instr *instr) { return nir_instr_get_gc_pointer(instr); }
bool nir_foreach_src_compiler_rs_extern(nir_instr *instr, nir_foreach_src_cb cb, void *state) { return nir_foreach_src(instr, cb, state); }
nir_alu_src * nir_src_as_alu_src_compiler_rs_extern(nir_src *src) { return nir_src_as_alu_src(src); }
nir_phi_src * nir_src_as_phi_src_compiler_rs_extern(nir_src *src) { return nir_src_as_phi_src(src); }
nir_tex_src * nir_src_as_tex_src_compiler_rs_extern(nir_src *src) { return nir_src_as_tex_src(src); }
void nir_src_rewrite_compiler_rs_extern(nir_src *src, nir_def *new_ssa) { nir_src_rewrite(src, new_ssa); }
void nir_alu_src_rewrite_scalar_compiler_rs_extern(nir_alu_src *alu, nir_scalar s) { nir_alu_src_rewrite_scalar(alu, s); }
void nir_def_init_for_type_compiler_rs_extern(nir_instr *instr, nir_def *def, const struct glsl_type *type) { nir_def_init_for_type(instr, def, type); }
void nir_def_rewrite_uses_after_compiler_rs_extern(nir_def *def, nir_def *new_ssa) { nir_def_rewrite_uses_after(def, new_ssa); }
void nir_def_replace_compiler_rs_extern(nir_def *def, nir_def *new_ssa) { nir_def_replace(def, new_ssa); }
int nir_def_first_component_read_compiler_rs_extern(nir_def *def) { return nir_def_first_component_read(def); }
int nir_def_last_component_read_compiler_rs_extern(nir_def *def) { return nir_def_last_component_read(def); }
bool nir_def_is_unused_compiler_rs_extern(nir_def *ssa) { return nir_def_is_unused(ssa); }
nir_block * nir_loop_predecessor_block_compiler_rs_extern(nir_loop *loop) { return nir_loop_predecessor_block(loop); }
nir_block * nir_loop_successor_block_compiler_rs_extern(nir_loop *loop) { return nir_loop_successor_block(loop); }
void nir_validate_shader_compiler_rs_extern(nir_shader *shader, const char *when) { nir_validate_shader(shader, when); }
void nir_validate_ssa_dominance_compiler_rs_extern(nir_shader *shader, const char *when) { nir_validate_ssa_dominance(shader, when); }
void nir_metadata_set_validation_flag_compiler_rs_extern(nir_shader *shader) { nir_metadata_set_validation_flag(shader); }
void nir_metadata_check_validation_flag_compiler_rs_extern(nir_shader *shader) { nir_metadata_check_validation_flag(shader); }
void nir_metadata_require_most_compiler_rs_extern(nir_shader *shader) { nir_metadata_require_most(shader); }
struct blob nir_validate_progress_setup_compiler_rs_extern(nir_shader *shader) { return nir_validate_progress_setup(shader); }
void nir_validate_progress_finish_compiler_rs_extern(nir_shader *shader, struct blob *setup_blob, bool progress, const char *when) { nir_validate_progress_finish(shader, setup_blob, progress, when); }
const struct glsl_type * nir_address_format_to_glsl_type_compiler_rs_extern(nir_address_format addr_format) { return nir_address_format_to_glsl_type(addr_format); }
unsigned int nir_get_io_base_size_nv_compiler_rs_extern(const nir_intrinsic_instr *intr) { return nir_get_io_base_size_nv(intr); }
bool nir_variable_is_in_ubo_compiler_rs_extern(const nir_variable *var) { return nir_variable_is_in_ubo(var); }
bool nir_variable_is_in_ssbo_compiler_rs_extern(const nir_variable *var) { return nir_variable_is_in_ssbo(var); }
bool nir_variable_is_in_block_compiler_rs_extern(const nir_variable *var) { return nir_variable_is_in_block(var); }
unsigned int nir_variable_count_slots_compiler_rs_extern(const nir_variable *var, const struct glsl_type *type) { return nir_variable_count_slots(var, type); }
unsigned int nir_deref_count_slots_compiler_rs_extern(nir_deref_instr *deref, nir_variable *var) { return nir_deref_count_slots(deref, var); }
nir_intrinsic_instr * nir_reg_get_decl_compiler_rs_extern(nir_def *reg) { return nir_reg_get_decl(reg); }
nir_intrinsic_instr * nir_next_decl_reg_compiler_rs_extern(nir_intrinsic_instr *prev, nir_function_impl *impl) { return nir_next_decl_reg(prev, impl); }
nir_cursor nir_after_reg_decls_compiler_rs_extern(nir_function_impl *impl) { return nir_after_reg_decls(impl); }
bool nir_is_load_reg_compiler_rs_extern(nir_intrinsic_instr *intr) { return nir_is_load_reg(intr); }
bool nir_is_store_reg_compiler_rs_extern(nir_intrinsic_instr *intr) { return nir_is_store_reg(intr); }
nir_intrinsic_instr * nir_load_reg_for_def_compiler_rs_extern(const nir_def *def) { return nir_load_reg_for_def(def); }
nir_intrinsic_instr * nir_store_reg_for_def_compiler_rs_extern(const nir_def *def) { return nir_store_reg_for_def(def); }
unsigned int nir_verts_in_output_prim_compiler_rs_extern(nir_shader *gs) { return nir_verts_in_output_prim(gs); }
bool nir_foreach_def_compiler_rs_extern(nir_instr *instr, nir_foreach_def_cb cb, void *state) { return nir_foreach_def(instr, cb, state); }
bool nir_is_io_compact_compiler_rs_extern(nir_shader *nir, bool is_output, unsigned int location) { return nir_is_io_compact(nir, is_output, location); }
nir_float_muladd_support nir_float_muladd_for_bitsize_compiler_rs_extern(const nir_shader *nir, unsigned int bit_size) { return nir_float_muladd_for_bitsize(nir, bit_size); }
bool nir_has_ffma_compiler_rs_extern(const nir_shader *nir, unsigned int bit_size) { return nir_has_ffma(nir, bit_size); }
bool nir_prefers_fmad_compiler_rs_extern(const nir_shader *nir, unsigned int bit_size) { return nir_prefers_fmad(nir, bit_size); }
