/*
 * Copyright (C) 2022 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * Changes from Qualcomm Innovation Center, Inc. are provided under the following license:
 *
 * Copyright (c) 2024, Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 *
 */

#include <cstdlib>
#include <ctime>
#include <utility>
#include <vector>

#include <dlfcn.h>

#define LOG_TAG "AHAL_Main"
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android/binder_ibinder_platform.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

#include "core-impl/AudioPolicyConfigXmlConverter.h"
#include "core-impl/ChildInterface.h"
#include "core-impl/Config.h"
#include "core-impl/Module.h"

#include <audio_hw.h>

using aidl::android::hardware::audio::core::ChildInterface;
using aidl::android::hardware::audio::core::Config;
using aidl::android::hardware::audio::core::Module;
using aidl::android::hardware::audio::core::internal::AudioPolicyConfigXmlConverter;

extern int platform_elite_configured;

namespace {

ChildInterface<Module> createModule(const std::string& name,
                                    std::unique_ptr<Module::Configuration>&& config) {
    ChildInterface<Module> result;
    {
        auto moduleType = Module::typeFromString(name);
        if (!moduleType.has_value()) {
            LOG(ERROR) << __func__ << ": module type \"" << name << "\" is not supported";
            return result;
        }
        auto module = Module::createInstance(*moduleType, std::move(config));
        if (module == nullptr) return result;
        result = std::move(module);
    }
    const std::string moduleFqn = std::string().append(Module::descriptor).append("/").append(name);
    binder_status_t status = AServiceManager_addService(result.getBinder(), moduleFqn.c_str());
    if (status != STATUS_OK) {
        LOG(ERROR) << __func__ << ": failed to register service for \"" << moduleFqn << "\"";
        return ChildInterface<Module>();
    }
    return result;
};

}  // namespace

platform_elite_api_t platform_elite_apis = {0};
void *libEliteHandle;

#ifdef __LP64__
#define PLATFORM_ELITE_LIB "/vendor/lib64/hw/libaudioarch-elite.so"
#else
#define PLATFORM_ELITE_LIB "/vendor/lib/hw/libaudioarch-elite.so"
#endif

int load_platform_elite_library(void)
{
    int rc = 0;
    libEliteHandle = dlopen(PLATFORM_ELITE_LIB, RTLD_LAZY);

    if(libEliteHandle == nullptr) {
        const char *e_error = dlerror();
        LOG(ERROR) << __func__ << "Fatal: Unable to open shared object : " 
          << PLATFORM_ELITE_LIB << " error = " << e_error;
        rc = -1;
        goto RET_FAILURE;
    }

    LOG(ERROR) << __func__ << "Loaded successfully : " << PLATFORM_ELITE_LIB;


    if(rc = !(platform_elite_apis.platform_arch_init =
                (void (*)(int))dlsym(libEliteHandle, "platform_arch_init"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_arch_init";
        goto RET_FAILURE;
    }

    if(rc = !(platform_elite_apis.platform_get_usecase =
        (int (*)(platform_stream_t , void **, bool ,int32_t))
              dlsym(libEliteHandle, "platform_get_usecase"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_get_usecase";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_start_stream =
        (int (*)(void *, bool ))dlsym(libEliteHandle, "platform_start_stream"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_start_stream";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_stream_write =
        (int (*)(void *, void* , size_t ))dlsym(libEliteHandle, "platform_stream_write"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_stream_write";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_stream_read =
        (int (*)(void *, void* , size_t ))dlsym(libEliteHandle, "platform_stream_read"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_stream_read";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_out_standby =
        (int (*)(void *))dlsym(libEliteHandle, "platform_out_standby"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_out_standby";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_in_standby =
        (int (*)(void *))dlsym(libEliteHandle, "platform_in_standby"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_in_standby";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_in_framesize =
        (size_t (*)(audio_format_t , uint32_t ,uint32_t ))
              dlsym(libEliteHandle, "platform_in_framesize"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_in_framesize";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_get_param =
        (int (*)(void*, platform_param_id_t, void*))dlsym(libEliteHandle, "platform_get_param"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_get_param";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_configure_mmap_playback =
        (int (*)(void *, int32_t*, int64_t*, int32_t* , int32_t*))
            dlsym(libEliteHandle, "platform_configure_mmap_playback"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_configure_mmap_playback";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_out_get_mmap_position =
        (int (*)(void*,int64_t*, int64_t*))dlsym(libEliteHandle, "platform_out_get_mmap_position"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_out_get_mmap_position";
        goto RET_FAILURE;
    }

    if(rc = !(platform_elite_apis.platform_configure_mmap_record =
        (int (*)(void *, int32_t*, int64_t*, int32_t* , int32_t*))
            dlsym(libEliteHandle, "platform_configure_mmap_record"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_configure_mmap_record";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_in_get_mmap_position =
        (int (*)(void*,int64_t*, int64_t*))
            dlsym(libEliteHandle, "platform_in_get_mmap_position"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_in_get_mmap_position";
        goto RET_FAILURE;
    }


    if(rc = !(platform_elite_apis.platform_close_output_stream =
        (void (*)(void *))dlsym(libEliteHandle, "platform_close_output_stream"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_close_output_stream";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_close_input_stream =
        (void (*)(void *))dlsym(libEliteHandle, "platform_close_input_stream"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_close_input_stream";
        goto RET_FAILURE;
    }

    if(rc = !(platform_elite_apis.platform_set_params =
        (int (*)(platform_param_id_t, void*))dlsym(libEliteHandle, "platform_set_params"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_set_params";
        goto RET_FAILURE;
    }

    if(rc = !(platform_elite_apis.platform_out_get_latency =
        (int (*)(int,audio_format_t,uint,uint))dlsym(libEliteHandle, "platform_out_get_latency"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_out_get_latency";
        goto RET_FAILURE;
    }
    if(rc = !(platform_elite_apis.platform_in_get_latency =
        (int (*)(int,audio_format_t,uint,uint,bool))
            dlsym(libEliteHandle, "platform_in_get_latency"))) {
        LOG(ERROR) << __func__ << "Failed to find : " << "platform_in_get_latency";
        goto RET_FAILURE;
    }

    LOG(ERROR) << __func__ << "Loaded all APIs : " << PLATFORM_ELITE_LIB;

RET_FAILURE:
    return rc;
}

int main() {
    // Random values are used in the implementation.
    std::srand(std::time(nullptr));

    // This is a debug implementation, always enable debug logging.
    android::base::SetMinimumLogSeverity(::android::base::DEBUG);
    // For more logs, use VERBOSE, however this may hinder performance.
    // android::base::SetMinimumLogSeverity(::android::base::VERBOSE);
    ABinderProcess_setThreadPoolMaxThreadCount(16);

    if(load_platform_elite_library()) {
        LOG(ERROR) << __func__ << "Platform_Elite loading failure - exit service";
        return -1;
    }

    // Guaranteed log for b/210919187 and logd_integration_test
    LOG(INFO) << "Init for Audio AIDL HAL";

    AudioPolicyConfigXmlConverter audioPolicyConverter{
            ::android::audio_get_audio_policy_config_file()};

    // Make the default config service
    auto config = ndk::SharedRefBase::make<Config>(audioPolicyConverter);
    const std::string configFqn = std::string().append(Config::descriptor).append("/default");
    binder_status_t status =
            AServiceManager_addService(config->asBinder().get(), configFqn.c_str());
    if (status != STATUS_OK) {
        LOG(ERROR) << "failed to register service for \"" << configFqn << "\"";
    }

    // Make modules
    std::vector<ChildInterface<Module>> moduleInstances;
    auto configs(audioPolicyConverter.releaseModuleConfigs());
    for (std::pair<std::string, std::unique_ptr<Module::Configuration>>& configPair : *configs) {
        std::string name = configPair.first;
        if (auto instance = createModule(name, std::move(configPair.second)); instance) {
            moduleInstances.push_back(std::move(instance));
        }
    }

    if(platform_elite_configured == 0)
    {
        platform_elite_apis.platform_arch_init(1);
        platform_elite_configured = 1;
    }

    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;  // should not reach
}
