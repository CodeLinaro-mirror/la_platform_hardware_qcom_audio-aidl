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
 */

#include <cmath>

#define LOG_TAG "AHAL_StreamLegacy"
#include <android-base/logging.h>
#include <audio_utils/clock.h>

#include "core-impl/Module.h"
#include "core-impl/StreamLegacy.h"
#include <audio_hw.h>

using aidl::android::hardware::audio::common::SinkMetadata;
using aidl::android::hardware::audio::common::SourceMetadata;
using aidl::android::media::audio::common::AudioDevice;
using aidl::android::media::audio::common::AudioOffloadInfo;
using aidl::android::media::audio::common::MicrophoneInfo;
extern platform_elite_api_t platform_elite_apis;

namespace aidl::android::hardware::audio::core {

StreamLegacy::StreamLegacy(StreamContext* context, const Metadata& metadata)
    : StreamCommonImpl(context, metadata),
      mBufferSizeFrames(getContext().getBufferSizeInFrames()),
      mFrameSizeBytes(getContext().getFrameSize()),
      mSampleRate(getContext().getSampleRate()),
      mIsAsynchronous(!!getContext().getAsyncCallback()),
      mIsInput(isInput(metadata)){

    if (!mIsInput)
        mPlatform.getUsecaseRender(
                            *(getContext().inAudioPortConfig),
                            getContext().inAudioDevices,
                        &this->HalUcHandle);
    else
        mPlatform.getUsecaseCapture(
                        *(getContext().inAudioPortConfig),
                        getContext().inAudioDevices,
                        metadata,&this->HalUcHandle);
}

::android::status_t StreamLegacy::init() {
    mIsInitialized = true;
    return ::android::OK;
}

::android::status_t StreamLegacy::drain(StreamDescriptor::DrainMode) {
    if (!mIsInitialized) {
        LOG(FATAL) << __func__ << ": must not happen for an uninitialized driver";
    }
    if (!mIsInput) {
        if (!mIsAsynchronous) {
            static constexpr float kMicrosPerSecond = MICROS_PER_SECOND;
            const size_t delayUs = static_cast<size_t>(
                    std::roundf(mBufferSizeFrames * kMicrosPerSecond / mSampleRate));
            usleep(delayUs);
        } else {
            usleep(500);
        }
    }
    return ::android::OK;
}

::android::status_t StreamLegacy::flush() {
    if (!mIsInitialized) {
        LOG(FATAL) << __func__ << ": must not happen for an uninitialized driver";
    }
    return ::android::OK;
}

::android::status_t StreamLegacy::pause() {
    if (!mIsInitialized) {
        LOG(FATAL) << __func__ << ": must not happen for an uninitialized driver";
    }

    if(mIsInput){
        LOG(INFO) << __func__ << " Stream(PAUSE) platform_in_standby for handle : "
            << (void*)(this->HalUcHandle);
        if (this->mIsConfigured || (NULL != this->HalUcHandle)) {
            platform_elite_apis.platform_in_standby(this->HalUcHandle);
            this->mIsConfigured = false;
        }
    }else{
        LOG(INFO) << __func__ << " Stream(PAUSE) platform_in_standby for handle : "
            << (void*)(this->HalUcHandle);
        if(this->mIsCapture == false) {
            LOG(INFO) << __func__ << " platform_out_standby for handle = "
                << (void*)(this->HalUcHandle);
            if (this->mIsConfigured || (NULL != this->HalUcHandle)) {
                platform_elite_apis.platform_out_standby(this->HalUcHandle);
                this->mIsConfigured = false;
            }
        } else {
            LOG(INFO) << __func__ << " platform_in_standby for handle = "
                << (void*)(this->HalUcHandle);
            if (this->mIsConfigured || (NULL != this->HalUcHandle)) {
                platform_elite_apis.platform_in_standby(this->HalUcHandle);
                this->mIsConfigured = false;
            }
        }

    }
    return ::android::OK;
}

::android::status_t StreamLegacy::standby() {
    if (!mIsInitialized) {
        LOG(FATAL) << __func__ << ": must not happen for an uninitialized driver";
    }

    if (mIsInput) {
        LOG(INFO) << __func__ << " Stream(IDLE) platform_in_standby for handle : "
            << (void*)(this->HalUcHandle);
        if (this->mIsConfigured || (NULL != this->HalUcHandle)) {
            platform_elite_apis.platform_in_standby(this->HalUcHandle);
            this->mIsConfigured = false;
        }
    }else{
        LOG(INFO) << __func__ << " platform_out_standby" << (void*)(this->HalUcHandle);
        if (this->mIsConfigured || (NULL != this->HalUcHandle)) {
            platform_elite_apis.platform_out_standby(this->HalUcHandle);
            this->mIsConfigured = false;
        }
    }

    usleep(500);
    mIsStandby = true;
    return ::android::OK;
}

::android::status_t StreamLegacy::start() {
    if (!mIsInitialized) {
        LOG(FATAL) << __func__ << ": must not happen for an uninitialized driver";
    }
    usleep(500);

    mIsStandby = false;
    return ::android::OK;
}

::android::status_t StreamLegacy::transfer(void* buffer, size_t frameCount,
                                        size_t* actualFrameCount, int32_t*) {

    LOG(INFO) << __func__ << ": prasanna transfer from StreamLegacy";

    if (!mIsInitialized) {
        LOG(FATAL) << __func__ << ": must not happen for an uninitialized driver";
    }
    if (mIsStandby) {
        LOG(FATAL) << __func__ << ": must not happen while in standby";
    }
    static constexpr float kMicrosPerSecond = MICROS_PER_SECOND;
    static constexpr float kScaleFactor = .8f;
    if (mIsAsynchronous) {
        usleep(500);
    } else {
        const size_t delayUs = static_cast<size_t>(
                std::roundf(kScaleFactor * frameCount * kMicrosPerSecond / mSampleRate));
        usleep(delayUs);
    }


    if (mIsInput) {
        const size_t frameSize = mFrameSizeBytes;
        uint8_t* byteBuffer = static_cast<uint8_t*>(buffer);
        struct pcm_config pcm_config_in;

        //for (size_t i = 0; i < byteCount; ++i) mDataBuffer[i] = 0;

        platform_elite_apis.platform_get_param(
                this->HalUcHandle, PARAM_ID_IN_PCM_CONFIG, (void*)(&pcm_config_in));
        //frameCount = byteCount/frameSize;

        if (!this->mIsConfigured ) {
            platform_elite_apis.platform_start_stream(this->HalUcHandle, true);
            LOG(INFO) << __func__ << " platform_start_stream " << (void*)(this->HalUcHandle)
                << " SampleRate = " << " frame_size = " << frameSize << " frameCount = "
                << frameCount;
            this->mIsConfigured = true;
            this->mIsCapture = true;
            LOG(DEBUG) << __func__ <<" frame_size = " << frameSize << " frameCount = "
                << frameCount<< " period_size = " << pcm_config_in.period_size
                << " period_count = " << pcm_config_in.period_count;
        }

        if((pcm_config_in.period_size > 0) && (pcm_config_in.period_count > 0)
                && (frameCount > pcm_config_in.period_size)) {
            frameCount = frameCount/pcm_config_in.period_size;
            if(frameCount > (pcm_config_in.period_count/2)) {
                frameCount = pcm_config_in.period_count/2;
            }
            frameCount *= pcm_config_in.period_size * frameSize;
        }

        int read_bytes = platform_elite_apis.platform_stream_read(
                this->HalUcHandle,byteBuffer, frameCount);
        if(read_bytes >= 0) {
            *actualFrameCount = read_bytes/frameSize;
        } else {
            *actualFrameCount = 0;
        }
        LOG(VERBOSE) << __func__ << " platform_stream_read " << (void*)(this->HalUcHandle)
            << " req bytes = " << frameCount << " read_bytes = " << read_bytes
            << " actualFrameCount " << actualFrameCount;

    }else{
        if (!this->mIsConfigured) {
            LOG(INFO) << __func__ << " platform_start_stream for handle "
                << (void*)(this->HalUcHandle);
            platform_elite_apis.platform_start_stream(this->HalUcHandle, false);
            this->mIsConfigured = true;
            this->mIsCapture = false;
        }
        platform_elite_apis.platform_stream_write(this->HalUcHandle, buffer, frameCount);
        *actualFrameCount = frameCount;
    }

    return ::android::OK;
}

void StreamLegacy::shutdown() {
    mIsInitialized = false;
}


StreamOutLegacy::StreamOutLegacy(StreamContext&& context, const SourceMetadata& sourceMetadata,
                                   const std::optional<AudioOffloadInfo>& offloadInfo)
    : StreamOut(std::move(context), offloadInfo),
      StreamSwitcher(&mContextInstance, sourceMetadata){

}

StreamSwitcher::DeviceSwitchBehavior StreamOutLegacy::switchCurrentStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices){
    // This implementation effectively postpones stream creation until
    // receiving the first call to 'setConnectedDevices' with a non-empty list.
    return isStubStream() ? DeviceSwitchBehavior::CREATE_NEW_STREAM :
        DeviceSwitchBehavior::USE_CURRENT_STREAM;
}
std::unique_ptr<StreamCommonInterfaceEx> StreamOutLegacy::createNewStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices,
        StreamContext* context, const Metadata& metadata){
    return std::unique_ptr<StreamCommonInterfaceEx>(new InnerStreamWrapper<StreamLegacy>(
        context, metadata));
}

StreamInLegacy::StreamInLegacy(StreamContext&& context, const SinkMetadata& sinkMetadata,
                                 const std::vector<MicrophoneInfo>& microphones)
    : StreamIn(std::move(context), microphones),
      StreamSwitcher(&mContextInstance, sinkMetadata){

    // LOG(INFO) << __func__ << " ConnectedDevices = " << getContext().inAudioDevices.size()
    //       << " context " << &context;
    // mContextInstance.getUsecaseCapture(
    //                 *(getContext().inAudioPortConfig),
    //                 getContext().inAudioDevices,
    //                 sinkMetadata
    //                 );
}

StreamSwitcher::DeviceSwitchBehavior StreamInLegacy::switchCurrentStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices) {
    LOG(DEBUG) << __func__;
    // This implementation effectively postpones stream creation until
    // receiving the first call to 'setConnectedDevices' with a non-empty list.
    return isStubStream() ? DeviceSwitchBehavior::CREATE_NEW_STREAM :
        DeviceSwitchBehavior::USE_CURRENT_STREAM;
}

std::unique_ptr<StreamCommonInterfaceEx> StreamInLegacy::createNewStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices,
        StreamContext* context, const Metadata& metadata) {
    return std::unique_ptr<StreamCommonInterfaceEx>(new InnerStreamWrapper<StreamLegacy>(
        context, metadata));
}


}  // namespace aidl::android::hardware::audio::core
