/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * nv_sensors.c's questions to the resource manager.  Apart, because the
 * headers of its interface do not mix with those of kernel-open.
 */

#include <linux/kernel.h>
#include <linux/slab.h>

#include "nv-kernel-rmapi-ops.h"
#include <nvstatus.h>
#include <class/cl0080.h>
#include <class/cl2080.h>
#include <ctrl/ctrl0000/ctrl0000gpu.h>
#include <ctrl/ctrl2080/ctrl2080thermal.h>

/* As in nv.h. */
typedef struct nvidia_stack_s nvidia_stack_t;
void rm_kernel_rmapi_op(nvidia_stack_t *, void *);
NV_STATUS nv_temperature(nvidia_stack_t *, NvU32, long *);

#define	OUR_DEVICE	0x5e000001	/* any number; ours alone */
#define	OUR_SUBDEVICE	0x5e000002

static NV_STATUS
rm_alloc(nvidia_stack_t *sp, NvHandle client, NvHandle parent, NvHandle *obj,
    NvU32 class, void *params, NvU32 size)
{
	nvidia_kernel_rmapi_ops_t op = { .op = NV04_ALLOC };

	op.params.alloc.hRoot = client;
	op.params.alloc.hObjectParent = parent;
	op.params.alloc.hObjectNew = *obj;
	op.params.alloc.hClass = class;
	op.params.alloc.pAllocParms = NV_PTR_TO_NvP64(params);
	op.params.alloc.paramsSize = size;
	op.params.alloc.status = NV_ERR_GENERIC;
	rm_kernel_rmapi_op(sp, &op);
	*obj = op.params.alloc.hObjectNew;
	return op.params.alloc.status;
}

static NV_STATUS
rm_control(nvidia_stack_t *sp, NvHandle client, NvHandle obj, NvU32 cmd,
    void *params, NvU32 size)
{
	nvidia_kernel_rmapi_ops_t op = { .op = NV04_CONTROL };

	op.params.control.hClient = client;
	op.params.control.hObject = obj;
	op.params.control.cmd = cmd;
	op.params.control.params = NV_PTR_TO_NvP64(params);
	op.params.control.paramsSize = size;
	op.params.control.status = NV_ERR_GENERIC;
	rm_kernel_rmapi_op(sp, &op);
	return op.params.control.status;
}

/* Frees what is below it as well. */
static void
rm_free_client(nvidia_stack_t *sp, NvHandle client)
{
	nvidia_kernel_rmapi_ops_t op = { .op = NV01_FREE };

	op.params.free.hRoot = client;
	op.params.free.hObjectParent = client;
	op.params.free.hObjectOld = client;
	rm_kernel_rmapi_op(sp, &op);
}

/*
 * Each reading makes a client of its own, asks and frees it: nothing of
 * ours is left that would keep a card in use, or be stale when it was
 * closed meanwhile.
 */
NV_STATUS
nv_temperature(nvidia_stack_t *sp, NvU32 gpu_id, long *milli)
{
	NV0000_CTRL_GPU_GET_ID_INFO_V2_PARAMS id = { .gpuId = gpu_id };
	NV0080_ALLOC_PARAMETERS dev = { 0 };
	NV2080_ALLOC_PARAMETERS sub = { 0 };
	NV2080_CTRL_THERMAL_SYSTEM_EXECUTE_V2_PARAMS *t;
	NV2080_CTRL_THERMAL_SYSTEM_INSTRUCTION *in;
	NvHandle client = 0, hdev = OUR_DEVICE, hsub = OUR_SUBDEVICE;
	NV_STATUS s;

	t = kzalloc(sizeof(*t), GFP_KERNEL);
	if (t == NULL)
		return NV_ERR_NO_MEMORY;
	s = rm_alloc(sp, 0, 0, &client, NV01_ROOT, NULL, 0);
	if (s != NV_OK)
		goto out;
	s = rm_control(sp, client, client, NV0000_CTRL_CMD_GPU_GET_ID_INFO_V2,
	    &id, sizeof(id));
	if (s != NV_OK)
		goto done;
	dev.deviceId = id.deviceInstance;
	s = rm_alloc(sp, client, client, &hdev, NV01_DEVICE_0, &dev,
	    sizeof(dev));
	if (s != NV_OK)
		goto done;
	sub.subDeviceId = id.subDeviceInstance;
	s = rm_alloc(sp, client, hdev, &hsub, NV20_SUBDEVICE_0, &sub,
	    sizeof(sub));
	if (s != NV_OK)
		goto done;

	t->clientAPIVersion = THERMAL_SYSTEM_API_VER;
	t->clientAPIRevision = THERMAL_SYSTEM_API_REV;
	t->clientInstructionSizeOf = sizeof(t->instructionList[0]);
	t->instructionListSize = 1;
	in = &t->instructionList[0];
	in->opcode = NV2080_CTRL_THERMAL_SYSTEM_GET_STATUS_SENSOR_READING_OPCODE;
	in->operands.getStatusSensorReading.sensorIndex = 0;	/* the GPU's */
	s = rm_control(sp, client, hsub,
	    NV2080_CTRL_CMD_THERMAL_SYSTEM_EXECUTE_V2, t, sizeof(*t));
	if (s == NV_OK)
		s = in->executed ? in->result : NV_ERR_NOT_SUPPORTED;
	if (s == NV_OK)
		*milli = in->operands.getStatusSensorReading.value * 1000L;
done:	rm_free_client(sp, client);
out:	kfree(t);
	return s;
}
