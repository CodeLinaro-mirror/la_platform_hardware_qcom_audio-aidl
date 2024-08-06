/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include <vector>

#define LOG_TAG "AHAL_ModulePrimary"
#include <Utils.h>
#include <android-base/logging.h>

#include "core-impl/ModulePrimary.h"
#include "core-impl/StreamPrimary.h"
#include "core-impl/StreamLegacy.h"
#include "core-impl/Telephony.h"
#include "core-impl/ModuleStub.h"
#include <audio_hw.h>
#include <media/AidlConversionCppNdk.h>

#include "core-impl/Platform.h"

using aidl::android::hardware::audio::common::SinkMetadata;
using aidl::android::hardware::audio::common::SourceMetadata;
using aidl::android::media::audio::common::AudioOffloadInfo;
using aidl::android::media::audio::common::AudioPort;
using aidl::android::media::audio::common::AudioPortConfig;
using aidl::android::media::audio::common::MicrophoneInfo;
using aidl::android::media::audio::common::AudioIoFlags;

extern platform_elite_api_t platform_elite_apis;

namespace aidl::android::hardware::audio::core {

ndk::ScopedAStatus ModulePrimary::getTelephony(std::shared_ptr<ITelephony>* _aidl_return) {
    if (!mTelephony) {
        mTelephony = ndk::SharedRefBase::make<Telephony>();
    }
    *_aidl_return = mTelephony.getInstance();
    LOG(DEBUG) << __func__
               << ": returning instance of ITelephony: " << _aidl_return->get()->asBinder().get();
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus ModulePrimary::createInputStream(StreamContext&& context,
                                                    const SinkMetadata& sinkMetadata,
                                                    const std::vector<MicrophoneInfo>& microphones,
                                                    std::shared_ptr<StreamIn>* result) {

    if(platform_elite_configured == 0)
    {
        platform_elite_apis.platform_arch_init(1);
        platform_elite_configured = 1;
    }
    return createStreamInstance<StreamInLegacy>(result, std::move(context), sinkMetadata,
                                                 microphones);
}

ndk::ScopedAStatus ModulePrimary::createOutputStream(
        StreamContext&& context, const SourceMetadata& sourceMetadata,
        const std::optional<AudioOffloadInfo>& offloadInfo, std::shared_ptr<StreamOut>* result) {
    if(platform_elite_configured == 0)
    {
        platform_elite_apis.platform_arch_init(1);
        platform_elite_configured = 1;
    }

    auto result1 = createStreamInstance<StreamOutLegacy>(result, std::move(context), sourceMetadata,
                                                  offloadInfo);

    return result1;
}

int ModulePrimary::setPortConfig(const AudioPortConfig& ReqPortConfig)
{
    struct audio_port_config config;
    int result = 0;
    int32_t portId;
    bool isInput = ReqPortConfig.flags->getTag() == AudioIoFlags::Tag::input;
    ::aidl::android::aidl2legacy_AudioPortConfig_audio_port_config(
                    ReqPortConfig, isInput, &config, &portId /*portId*/);
    result = platform_elite_apis.platform_set_params(PARAM_ID_GAIN_CONFIG,&config);
    return result;
}

int32_t ModulePrimary::getNominalLatencyMs(const AudioPortConfig& mixPortConfig) {

    uint32_t latency = 0;
    auto mPlatform = Platform::getInstance();
    auto flags = mixPortConfig.flags;
    if (flags.value().getTag() == AudioIoFlags::Tag::output){
        const auto ch_mask =
                    mPlatform.getHalOutChannelLayout(mixPortConfig.channelMask.value());
        const auto sample_rate = mixPortConfig.sampleRate.value().value;
        const auto format = mPlatform.getHalFormatId(mixPortConfig.format.value());
        latency = platform_elite_apis.platform_out_get_latency(
                            mPlatform.opflagconverter(mixPortConfig),
                                format,ch_mask,sample_rate);
    }
    else{
        const auto ch_mask =
                    mPlatform.getHalInChannelLayout(mixPortConfig.channelMask.value());
        const auto sample_rate = mixPortConfig.sampleRate.value().value;
        const auto format = mPlatform.getHalFormatId(mixPortConfig.format.value());
        latency = platform_elite_apis.platform_in_get_latency(
                mPlatform.inpflagconverter(mixPortConfig), format, ch_mask, sample_rate, true);
    }

    LOG(DEBUG) << __func__  << __LINE__ << ": latency = " << latency;
    if(latency)
        return latency;
    static constexpr int32_t kLatencyMs = 85;
    return kLatencyMs;
}

}  // namespace aidl::android::hardware::audio::core
