/*
 * Kernel-side test entry points in the private rump library.  Each
 * returns NULL on success or a message describing the first failure.
 * Called from the ATF programs as rumpns_<name>.
 */
#ifndef	DRM_LINUX_TESTS_H
#define	DRM_LINUX_TESTS_H

#define	DRM_LINUX_TESTS(X)						      \
	X(drm_linux_test_xa_basic)					      \
	X(drm_linux_test_xa_load_under_lock)				      \
	X(drm_linux_test_xa_alloc_limits)				      \
	X(drm_linux_test_xa_iterate)					      \
	X(drm_linux_test_xa_static)					      \
	X(drm_linux_test_xa_ops)					      \
	X(drm_linux_test_xa_reserve)					      \
	X(drm_linux_test_xa_destroy_reuse)				      \
	X(drm_linux_test_fence_callbacks)				      \
	X(drm_linux_test_fence_by_hand)  				      \
	X(drm_linux_test_fence_status)					      \
	X(drm_linux_test_fence_seqno)					      \
	X(drm_linux_test_fence_stubs)					      \
	X(drm_linux_test_fence_wait)					      \
	X(drm_linux_test_fence_wait_any)				      \
	X(drm_linux_test_fence_stress)					      \
	X(drm_linux_test_fence_unwrap)					      \
	X(drm_linux_test_fence_chain_wait)				      \
	X(drm_linux_test_resv_basic)					      \
	X(drm_linux_test_fence_array)					      \
	X(drm_linux_test_resv_reuse)					      \
	X(drm_linux_test_resv_stress)					      \
	X(drm_linux_test_task_current)					      \
	X(drm_linux_test_task_kthread)					      \
	X(drm_linux_test_task_pid)					      \
	X(drm_linux_test_task_sleep)					      \
	X(drm_linux_test_task_exit_pending)				      \
	X(drm_linux_test_task_wait_active)				      \
	X(drm_linux_test_task_wait_walk)				      \
	X(drm_linux_test_task_kthread_create)				      \
	X(drm_linux_test_task_completion)				      \
	X(drm_linux_test_task_bit_lock)					      \
	X(drm_linux_test_task_rwsem)					      \
	X(drm_linux_test_task_mmu_notifier)				      \
	X(drm_linux_test_task_mmu_notifier_race)			      \
	X(drm_linux_test_misc_strings)					      \
	X(drm_linux_test_misc_lists)					      \
	X(drm_linux_test_misc_static)					      \
	X(drm_linux_test_misc_small)					      \
	X(drm_linux_test_misc_kfifo)					      \
	X(drm_linux_test_misc_parse)					      \
	X(drm_linux_test_misc_printk)					      \
	X(drm_linux_test_misc_idr)					      \
	X(drm_linux_test_misc_idr_null)				      \
	X(drm_linux_test_misc_div)					      \
	X(drm_linux_test_misc_maple)					      \
	X(drm_linux_test_misc_hrtimer)					      \
	X(drm_linux_test_misc_hrtimer_cancel)				      \
	X(drm_linux_test_misc_timer_delete)				      \
	X(drm_linux_test_misc_tasklet_disabled)				      \
	X(drm_linux_test_misc_tasklet_again)				      \
	X(drm_linux_test_misc_radix_walk)				      \
	X(drm_linux_test_misc_sg_iter)					      \
	X(drm_linux_test_misc_work_disable)				      \
	X(drm_linux_test_misc_ww_mutex)					      \
	X(drm_linux_test_misc_initcalls)				      \
	X(drm_linux_test_device_lifetime)				      \
	X(drm_linux_test_device_devres)					      \
	X(drm_linux_test_device_sysfs)					      \
	X(drm_linux_test_sysfs_device)				      \
	X(drm_linux_test_sysfs_kobject)				      \
	X(drm_linux_test_sysfs_claim)			      \
	X(drm_linux_test_sysfs_hwmon)					      \
	X(drm_linux_test_sysfs_race)					      \
	X(drm_linux_test_sysfs_race_claimed)			      \
	X(drm_linux_test_sysfs_race_broken)				      \
	X(drm_linux_test_file_basic)					      \
	X(drm_linux_test_file_chrdev)					      \
	X(drm_linux_test_pci_bridge)					      \
	X(drm_linux_test_platform_bus)					      \
	X(drm_linux_test_platform_defer_nested)				      \
	X(drm_linux_test_platform_handover)				      \
	X(drm_linux_test_platform_runtime_pm)				      \
	X(drm_linux_test_component_aggregate)				      \
	X(drm_linux_test_shrinker_list_lru)				      \
	X(drm_linux_test_shrinker_reclaim)				      \
	X(drm_linux_test_dmabuf_basic)					      \
	X(drm_linux_test_backlight_brightness)				      \
	X(drm_linux_test_hwmon_groups)					      \
	X(drm_linux_test_hwmon_info)					      \
	X(drm_linux_test_hwmon_churn)					      \
	X(drm_linux_test_hwmon_timer)					      \
	X(drm_linux_test_node_numbers)					      \
	X(drm_linux_test_node_zero_size)				      \
	X(drm_linux_test_node_schedule)					      \
	X(drm_linux_test_node_sysctl_names)				      \
	X(drm_linux_test_node_sysctl_text)			      \
	X(drm_linux_test_work_depend) \
	X(drm_linux_test_work_limit) \
	X(drm_linux_test_work_flush) \
	X(drm_linux_test_work_once) \
	X(drm_linux_test_work_idle)

/* Kernel side: the functions; ATF side: their rump names.  */
#ifdef _KERNEL
#define	DRM_LINUX_TEST_DECL(name)	const char *name(void);
#else
#define	DRM_LINUX_TEST_DECL(name)	const char *rumpns_##name(void);
#endif
DRM_LINUX_TESTS(DRM_LINUX_TEST_DECL)
#undef	DRM_LINUX_TEST_DECL

#ifdef _KERNEL
void	drm_linux_test_setup(void);
#endif

#endif	/* DRM_LINUX_TESTS_H */
