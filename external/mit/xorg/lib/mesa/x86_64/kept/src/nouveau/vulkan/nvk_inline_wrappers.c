#include "src/nouveau/vulkan/rust/bindings.h"

// Static wrappers

struct vk_video_session * vk_video_session_from_handle__extern(VkVideoSessionKHR _handle) { return vk_video_session_from_handle(_handle); }
VkVideoSessionKHR vk_video_session_to_handle__extern(struct vk_video_session *_obj) { return vk_video_session_to_handle(_obj); }
struct vk_video_session_parameters * vk_video_session_parameters_from_handle__extern(VkVideoSessionParametersKHR _handle) { return vk_video_session_parameters_from_handle(_handle); }
VkVideoSessionParametersKHR vk_video_session_parameters_to_handle__extern(struct vk_video_session_parameters *_obj) { return vk_video_session_parameters_to_handle(_obj); }
void * __vk_find_struct__extern(void *start, VkStructureType sType) { return __vk_find_struct(start, sType); }
struct nvk_device_memory * nvk_device_memory_from_handle__extern(VkDeviceMemory _handle) { return nvk_device_memory_from_handle(_handle); }
VkDeviceMemory nvk_device_memory_to_handle__extern(struct nvk_device_memory *_obj) { return nvk_device_memory_to_handle(_obj); }
VkDeviceAddress vk_buffer_address__extern(const struct vk_buffer *buffer, VkDeviceSize offset) { return vk_buffer_address(buffer, offset); }
struct nvk_buffer * nvk_buffer_from_handle__extern(VkBuffer _handle) { return nvk_buffer_from_handle(_handle); }
VkBuffer nvk_buffer_to_handle__extern(struct nvk_buffer *_obj) { return nvk_buffer_to_handle(_obj); }
struct nvk_instance * nvk_instance_from_handle__extern(VkInstance _handle) { return nvk_instance_from_handle(_handle); }
VkInstance nvk_instance_to_handle__extern(struct nvk_instance *_obj) { return nvk_instance_to_handle(_obj); }
uint32_t nvk_min_ssbo_alignment__extern(const struct nvk_instance *instance) { return nvk_min_ssbo_alignment(instance); }
uint32_t nvk_min_cbuf_alignment__extern(const struct nv_device_info *info) { return nvk_min_cbuf_alignment(info); }
struct nvk_physical_device * nvk_physical_device_from_handle__extern(VkPhysicalDevice _handle) { return nvk_physical_device_from_handle(_handle); }
VkPhysicalDevice nvk_physical_device_to_handle__extern(struct nvk_physical_device *_obj) { return nvk_physical_device_to_handle(_obj); }
uint32_t nvk_use_edb_buffer_views__extern(const struct nvk_physical_device *pdev) { return nvk_use_edb_buffer_views(pdev); }
const struct nvk_instance * nvk_physical_device_instance__extern(const struct nvk_physical_device *pdev) { return nvk_physical_device_instance(pdev); }
bool nvk_video_enabled__extern(const struct nvk_instance *instance, const struct nv_device_info *info) { return nvk_video_enabled(instance, info); }
bool nvk_use_bindless_cbuf__extern(const struct nv_device_info *info) { return nvk_use_bindless_cbuf(info); }
bool nvk_use_bindless_cbuf_2__extern(const struct nv_device_info *info) { return nvk_use_bindless_cbuf_2(info); }
union nvk_buffer_descriptor nvk_ubo_descriptor__extern(const struct nvk_physical_device *pdev, VkDeviceAddressRangeEXT addr_range) { return nvk_ubo_descriptor(pdev, addr_range); }
struct nvk_buffer_address nvk_ubo_descriptor_addr__extern(const struct nvk_physical_device *pdev, union nvk_buffer_descriptor desc) { return nvk_ubo_descriptor_addr(pdev, desc); }
union nvk_buffer_descriptor nvk_ssbo_descriptor__extern(const struct nvk_physical_device *pdev, VkDeviceAddressRangeEXT addr_range) { return nvk_ssbo_descriptor(pdev, addr_range); }
struct nvk_image_view * nvk_image_view_from_handle__extern(VkImageView _handle) { return nvk_image_view_from_handle(_handle); }
VkImageView nvk_image_view_to_handle__extern(struct nvk_image_view *_obj) { return nvk_image_view_to_handle(_obj); }
struct nvk_image * nvk_image_from_handle__extern(VkImage _handle) { return nvk_image_from_handle(_handle); }
VkImage nvk_image_to_handle__extern(struct nvk_image *_obj) { return nvk_image_to_handle(_obj); }
uint64_t nvk_image_plane_base_address__extern(const struct nvk_image_plane *plane) { return nvk_image_plane_base_address(plane); }
uint64_t nvk_image_base_address__extern(const struct nvk_image *image, uint8_t plane) { return nvk_image_base_address(image, plane); }
uint64_t nvk_image_size_B__extern(const struct nvk_image *image, uint8_t plane) { return nvk_image_size_B(image, plane); }
uint8_t nvk_image_aspects_to_plane__extern(const struct nvk_image *image, VkImageAspectFlags aspectMask) { return nvk_image_aspects_to_plane(image, aspectMask); }
uint8_t nvk_image_memory_aspects_to_plane__extern(const struct nvk_image *image, VkImageAspectFlags aspectMask) { return nvk_image_memory_aspects_to_plane(image, aspectMask); }
struct nvk_cmd_pool * nvk_cmd_pool_from_handle__extern(VkCommandPool _handle) { return nvk_cmd_pool_from_handle(_handle); }
VkCommandPool nvk_cmd_pool_to_handle__extern(struct nvk_cmd_pool *_obj) { return nvk_cmd_pool_to_handle(_obj); }
struct nvk_device * nvk_cmd_pool_device__extern(struct nvk_cmd_pool *pool) { return nvk_cmd_pool_device(pool); }
void nvkmd_pdev_destroy__extern(struct nvkmd_pdev *pdev) { nvkmd_pdev_destroy(pdev); }
uint64_t nvkmd_pdev_get_vram_used__extern(struct nvkmd_pdev *pdev) { return nvkmd_pdev_get_vram_used(pdev); }
int nvkmd_pdev_get_drm_primary_fd__extern(struct nvkmd_pdev *pdev) { return nvkmd_pdev_get_drm_primary_fd(pdev); }
VkResult nvkmd_pdev_create_dev__extern(struct nvkmd_pdev *pdev, struct vk_object_base *log_obj, struct nvkmd_dev **dev_out) { return nvkmd_pdev_create_dev(pdev, log_obj, dev_out); }
void nvkmd_dev_destroy__extern(struct nvkmd_dev *dev) { nvkmd_dev_destroy(dev); }
uint64_t nvkmd_dev_get_gpu_timestamp__extern(struct nvkmd_dev *dev) { return nvkmd_dev_get_gpu_timestamp(dev); }
int nvkmd_dev_get_drm_fd__extern(struct nvkmd_dev *dev) { return nvkmd_dev_get_drm_fd(dev); }
VkResult nvkmd_dev_create_ctx__extern(struct nvkmd_dev *dev, struct vk_object_base *log_obj, enum nvkmd_engines engines, struct nvkmd_ctx **ctx_out) { return nvkmd_dev_create_ctx(dev, log_obj, engines, ctx_out); }
struct nvkmd_mem * nvkmd_mem_ref__extern(struct nvkmd_mem *mem) { return nvkmd_mem_ref(mem); }
VkResult nvkmd_mem_overmap__extern(struct nvkmd_mem *mem, struct vk_object_base *log_obj, enum nvkmd_mem_map_flags flags) { return nvkmd_mem_overmap(mem, log_obj, flags); }
void nvkmd_mem_sync_map_to_gpu__extern(struct nvkmd_mem *mem, uint64_t offset_B, uint64_t range_B) { nvkmd_mem_sync_map_to_gpu(mem, offset_B, range_B); }
void nvkmd_mem_sync_client_map_to_gpu__extern(struct nvkmd_mem *mem, uint64_t offset_B, uint64_t range_B) { nvkmd_mem_sync_client_map_to_gpu(mem, offset_B, range_B); }
void nvkmd_mem_sync_map_from_gpu__extern(struct nvkmd_mem *mem, uint64_t offset_B, uint64_t range_B) { nvkmd_mem_sync_map_from_gpu(mem, offset_B, range_B); }
void nvkmd_mem_sync_client_map_from_gpu__extern(struct nvkmd_mem *mem, uint64_t offset_B, uint64_t range_B) { nvkmd_mem_sync_client_map_from_gpu(mem, offset_B, range_B); }
VkResult nvkmd_mem_export_dma_buf__extern(struct nvkmd_mem *mem, struct vk_object_base *log_obj, int *fd_out) { return nvkmd_mem_export_dma_buf(mem, log_obj, fd_out); }
void nvkmd_ctx_destroy__extern(struct nvkmd_ctx *ctx) { nvkmd_ctx_destroy(ctx); }
VkResult nvkmd_ctx_wait__extern(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj, uint32_t wait_count, const struct vk_sync_wait *waits) { return nvkmd_ctx_wait(ctx, log_obj, wait_count, waits); }
VkResult nvkmd_ctx_signal__extern(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj, uint32_t signal_count, const struct vk_sync_signal *signals) { return nvkmd_ctx_signal(ctx, log_obj, signal_count, signals); }
VkResult nvkmd_ctx_flush__extern(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj) { return nvkmd_ctx_flush(ctx, log_obj); }
VkResult nvkmd_ctx_sync__extern(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj) { return nvkmd_ctx_sync(ctx, log_obj); }
uint64_t nvk_mem_arena_mem_size_B__extern(uint32_t mem_idx) { return nvk_mem_arena_mem_size_B(mem_idx); }
uint64_t nvk_contiguous_mem_arena_mem_offset_B__extern(uint32_t mem_idx) { return nvk_contiguous_mem_arena_mem_offset_B(mem_idx); }
uint64_t nvk_mem_arena_is_contiguous__extern(const struct nvk_mem_arena *arena) { return nvk_mem_arena_is_contiguous(arena); }
uint64_t nvk_mem_arena_is_mapped__extern(const struct nvk_mem_arena *arena) { return nvk_mem_arena_is_mapped(arena); }
uint32_t nvk_mem_arena_mem_count__extern(const struct nvk_mem_arena *arena) { return nvk_mem_arena_mem_count(arena); }
uint64_t nvk_mem_arena_size_B__extern(const struct nvk_mem_arena *arena) { return nvk_mem_arena_size_B(arena); }
uint64_t nvk_contiguous_mem_arena_base_address__extern(const struct nvk_mem_arena *arena) { return nvk_contiguous_mem_arena_base_address(arena); }
uint32_t nvk_contiguous_mem_arena_find_mem_by_offset__extern(const struct nvk_mem_arena *arena, uint64_t arena_offset_B) { return nvk_contiguous_mem_arena_find_mem_by_offset(arena, arena_offset_B); }
void * nvk_contiguous_mem_arena_map_offset__extern(const struct nvk_mem_arena *arena, uint64_t arena_offset_B, size_t map_range_B) { return nvk_contiguous_mem_arena_map_offset(arena, arena_offset_B, map_range_B); }
void nvk_mem_arena_set_map_dirty__extern(struct nvk_mem_arena *arena) { nvk_mem_arena_set_map_dirty(arena); }
void nvk_descriptor_table_flush_map__extern(struct nvk_device *dev, struct nvk_descriptor_table *table) { nvk_descriptor_table_flush_map(dev, table); }
uint64_t nvk_descriptor_table_base_address__extern(struct nvk_descriptor_table *table) { return nvk_descriptor_table_base_address(table); }
uint64_t nvk_descriptor_table_alloc_count__extern(struct nvk_descriptor_table *table) { return nvk_descriptor_table_alloc_count(table); }
void nvk_heap_flush_maps__extern(struct nvk_device *dev, struct nvk_heap *heap) { nvk_heap_flush_maps(dev, heap); }
uint64_t nvk_heap_contiguous_base_address__extern(struct nvk_heap *heap) { return nvk_heap_contiguous_base_address(heap); }
struct nvk_device * nvk_queue_device__extern(struct nvk_queue *queue) { return nvk_queue_device(queue); }
enum nvkmd_engines nvk_queue_engines_from_queue_flags__extern(VkQueueFlags queue_flags) { return nvk_queue_engines_from_queue_flags(queue_flags); }
uint8_t nvk_queue_subchannels_from_engines__extern(enum nvkmd_engines engines) { return nvk_queue_subchannels_from_engines(engines); }
struct nvk_device * nvk_device_from_handle__extern(VkDevice _handle) { return nvk_device_from_handle(_handle); }
VkDevice nvk_device_to_handle__extern(struct nvk_device *_obj) { return nvk_device_to_handle(_obj); }
const struct nvk_physical_device * nvk_device_physical__extern(const struct nvk_device *dev) { return nvk_device_physical(dev); }
struct nvk_physical_device * nvk_device_physical_mut__extern(struct nvk_device *dev) { return nvk_device_physical_mut(dev); }
struct nvk_descriptor_pool * nvk_descriptor_pool_from_handle__extern(VkDescriptorPool _handle) { return nvk_descriptor_pool_from_handle(_handle); }
VkDescriptorPool nvk_descriptor_pool_to_handle__extern(struct nvk_descriptor_pool *_obj) { return nvk_descriptor_pool_to_handle(_obj); }
struct nvk_descriptor_set * nvk_descriptor_set_from_handle__extern(VkDescriptorSet _handle) { return nvk_descriptor_set_from_handle(_handle); }
VkDescriptorSet nvk_descriptor_set_to_handle__extern(struct nvk_descriptor_set *_obj) { return nvk_descriptor_set_to_handle(_obj); }
struct nvk_buffer_address nvk_descriptor_set_addr__extern(const struct nvk_descriptor_set *set) { return nvk_descriptor_set_addr(set); }
mesa_shader_stage nvk_last_vtgm_shader_stage__extern(VkShaderStageFlags stages) { return nvk_last_vtgm_shader_stage(stages); }
uint32_t nvk_cbuf_binding_for_stage__extern(mesa_shader_stage stage, bool has_task_shader) { return nvk_cbuf_binding_for_stage(stage, has_task_shader); }
struct nvk_shader * nvk_shader_from_handle__extern(VkShaderEXT _handle) { return nvk_shader_from_handle(_handle); }
VkShaderEXT nvk_shader_to_handle__extern(struct nvk_shader *_obj) { return nvk_shader_to_handle(_obj); }
bool nvk_use_hw_root_table__extern(const struct nv_device_info *info, bool is_gfx) { return nvk_use_hw_root_table(info, is_gfx); }
struct nvk_cmd_buffer * nvk_cmd_buffer_from_handle__extern(VkCommandBuffer _handle) { return nvk_cmd_buffer_from_handle(_handle); }
VkCommandBuffer nvk_cmd_buffer_to_handle__extern(struct nvk_cmd_buffer *_obj) { return nvk_cmd_buffer_to_handle(_obj); }
struct nvk_device * nvk_cmd_buffer_device__extern(struct nvk_cmd_buffer *cmd) { return nvk_cmd_buffer_device(cmd); }
struct nvk_cmd_pool * nvk_cmd_buffer_pool__extern(struct nvk_cmd_buffer *cmd) { return nvk_cmd_buffer_pool(cmd); }
struct nv_push * nvk_cmd_buffer_push__extern(struct nvk_cmd_buffer *cmd, uint32_t dw_count) { return nvk_cmd_buffer_push(cmd, dw_count); }
struct nvk_descriptor_state * nvk_get_descriptors_state__extern(struct nvk_cmd_buffer *cmd, VkPipelineBindPoint bind_point) { return nvk_get_descriptors_state(cmd, bind_point); }
struct nvk_descriptor_state * nvk_get_descriptor_state_for_stages__extern(struct nvk_cmd_buffer *cmd, VkShaderStageFlags stages) { return nvk_get_descriptor_state_for_stages(cmd, stages); }
uint8_t nvk_cmd_buffer_last_subchannel__extern(const struct nvk_cmd_buffer *cmd) { return nvk_cmd_buffer_last_subchannel(cmd); }
struct nvk_video_session * nvk_video_session_from_handle__extern(VkVideoSessionKHR _handle) { return nvk_video_session_from_handle(_handle); }
VkVideoSessionKHR nvk_video_session_to_handle__extern(struct nvk_video_session *_obj) { return nvk_video_session_to_handle(_obj); }
