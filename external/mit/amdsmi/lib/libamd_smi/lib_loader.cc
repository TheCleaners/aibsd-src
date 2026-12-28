/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * In place of upstream's amd_smi_lib_loader.cc, which asks with
 * dlopen(name, RTLD_NOLOAD) whether the library is there already and
 * then keeps no handle.  That works only where such a call, with neither
 * RTLD_LAZY nor RTLD_NOW, always fails.
 */

#include <cstdlib>

#include "amd_smi/impl/amd_smi_lib_loader.h"

namespace amd::smi {

AMDSmiLibraryLoader::AMDSmiLibraryLoader() : libHandler_(nullptr)
{
}

AMDSmiLibraryLoader::~AMDSmiLibraryLoader()
{

	unload();
}

amdsmi_status_t
AMDSmiLibraryLoader::load(const char *filename)
{

	if (filename == nullptr)
		return AMDSMI_STATUS_FAIL_LOAD_MODULE;
	unload();

	std::lock_guard<std::mutex> guard(library_mutex_);
	/* One that is there already gets another reference.  */
	libHandler_ = dlopen(filename, RTLD_LAZY);
	if (libHandler_ == nullptr) {
		std::cerr << dlerror() << std::endl;
		return AMDSMI_STATUS_FAIL_LOAD_MODULE;
	}
	library_loaded_ = true;
	return AMDSMI_STATUS_SUCCESS;
}

amdsmi_status_t
AMDSmiLibraryLoader::unload()
{
	std::lock_guard<std::mutex> guard(library_mutex_);

	if (libHandler_ != nullptr)
		dlclose(libHandler_);
	libHandler_ = nullptr;
	library_loaded_ = false;
	return AMDSMI_STATUS_SUCCESS;
}

}	/* namespace amd::smi */
