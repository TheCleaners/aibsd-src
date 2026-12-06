/*
 * Copyright © 2024 Intel Corporation
 * SPDX-License-Identifier: MIT
 */


/* DO NOT EDIT - This file generated automatically by intel_device_serialize_c.py script */

#include "dev/intel_device_info.h"
#include "brw_compiler.h"
#define SHA_UPDATE_FIELD(field)     _mesa_blake3_update(ctx, &devinfo->field, sizeof(devinfo->field))

void
brw_device_blake3_update(blake3_hasher *ctx,
                       const struct intel_device_info *devinfo) {
   SHA_UPDATE_FIELD(ver);
   SHA_UPDATE_FIELD(verx10);
   SHA_UPDATE_FIELD(gfx_ip_ver);
   SHA_UPDATE_FIELD(platform);
   SHA_UPDATE_FIELD(has_pln);
   SHA_UPDATE_FIELD(has_64bit_float);
   SHA_UPDATE_FIELD(has_64bit_float_via_math_pipe);
   SHA_UPDATE_FIELD(has_64bit_int);
   SHA_UPDATE_FIELD(has_bfloat16);
   SHA_UPDATE_FIELD(has_fp8);
   SHA_UPDATE_FIELD(has_integer_dword_mul);
   SHA_UPDATE_FIELD(has_systolic);
   SHA_UPDATE_FIELD(supports_simd16_3src);
   SHA_UPDATE_FIELD(has_ray_tracing);
   SHA_UPDATE_FIELD(has_lsc);
   SHA_UPDATE_FIELD(has_coarse_pixel_primitive_and_cb);
   SHA_UPDATE_FIELD(max_slices);
   SHA_UPDATE_FIELD(max_subslices_per_slice);
   SHA_UPDATE_FIELD(max_eus_per_subslice);
   SHA_UPDATE_FIELD(num_thread_per_eu);
   if (devinfo->has_ray_tracing)
      SHA_UPDATE_FIELD(subslice_masks);
   SHA_UPDATE_FIELD(subslice_slice_stride);
   SHA_UPDATE_FIELD(max_cs_workgroup_threads);
   SHA_UPDATE_FIELD(max_scratch_ids);
   SHA_UPDATE_FIELD(max_scratch_size_per_thread);
}

#undef SHA_UPDATE_FIELD

