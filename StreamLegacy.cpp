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

namespace aidl::android::hardware::audio::core {

StreamLegacy::StreamLegacy(StreamContext* context, const Metadata& metadata,
                                 const std::vector<AudioDevice>& devices)
    : StreamCommonImpl(context, metadata),
      mBufferSizeFrames(getContext().getBufferSizeInFrames()),
      mFrameSizeBytes(getContext().getFrameSize()),
      mSampleRate(getContext().getSampleRate()),
      mIsAsynchronous(!!getContext().getAsyncCallback()),
      mIsInput(isInput(metadata)){

    if (!mIsInput)
        mPlatform.getUsecaseRender(
                            *(getContext().inAudioPortConfig),
                            devices, &mContext.HalUcHandle);
    else
        mPlatform.getUsecaseCapture(
                        *(getContext().inAudioPortConfig),
                        devices, metadata, &mContext.HalUcHandle);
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

::android::status_t StreamLegacy::refinePosition(StreamDescriptor::Position* position) {
    //TODO handle return here
    if (mIsInput)
        platform_elite_apis.platform_in_get_mmap_position(
                mContext.HalUcHandle,&position->frames,&position->timeNs);
    else
        platform_elite_apis.platform_out_get_mmap_position(
                mContext.HalUcHandle,&position->frames,&position->timeNs);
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
            << (void*)(mContext.HalUcHandle);
        if (mContext.mIsConfigured || (NULL !=mContext.HalUcHandle)) {
            platform_elite_apis.platform_in_standby(mContext.HalUcHandle);
           mContext.mIsConfigured = false;
        }
    }else{
        LOG(INFO) << __func__ << " Stream(PAUSE) platform_in_standby for handle : "
            << (void*)(mContext.HalUcHandle);
        if(mContext.mIsCapture == false) {
            LOG(INFO) << __func__ << " platform_out_standby for handle = "
                << (void*)(mContext.HalUcHandle);
            if (mContext.mIsConfigured || (NULL !=mContext.HalUcHandle)) {
                platform_elite_apis.platform_out_standby(mContext.HalUcHandle);
               mContext.mIsConfigured = false;
            }
        } else {
            LOG(INFO) << __func__ << " platform_in_standby for handle = "
                << (void*)(mContext.HalUcHandle);
            if (mContext.mIsConfigured || (NULL !=mContext.HalUcHandle)) {
                platform_elite_apis.platform_in_standby(mContext.HalUcHandle);
               mContext.mIsConfigured = false;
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
            << (void*)(mContext.HalUcHandle);
        if (mContext.mIsConfigured || (NULL !=mContext.HalUcHandle)) {
            platform_elite_apis.platform_in_standby(mContext.HalUcHandle);
           mContext.mIsConfigured = false;
        }
    }else{
        LOG(INFO) << __func__ << " platform_out_standby" << (void*)(mContext.HalUcHandle);
        if (mContext.mIsConfigured || (NULL !=mContext.HalUcHandle)) {
            platform_elite_apis.platform_out_standby(mContext.HalUcHandle);
           mContext.mIsConfigured = false;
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
    mStartTimeNs = ::android::uptimeNanos();
    mFramesSinceStart = 0;
    mSkipNextTransfer = false;
    mIsStandby = false;
    return ::android::OK;
}

::android::status_t StreamLegacy::transfer(void* buffer, size_t frameCount,
                                        size_t* actualFrameCount, int32_t*) {

    LOG(VERBOSE) << __func__ << ": transfer from StreamLegacy";

    if (!mIsInitialized) {
        LOG(FATAL) << __func__ << ": must not happen for an uninitialized driver";
    }
    if (mIsStandby) {
        LOG(FATAL) << __func__ << ": must not happen while in standby";
    }

    if (mIsInput) {
        const size_t frameSize = mFrameSizeBytes;
        uint8_t* byteBuffer = static_cast<uint8_t*>(buffer);
        struct pcm_config pcm_config_in;

        //for (size_t i = 0; i < byteCount; ++i) mDataBuffer[i] = 0;

        platform_elite_apis.platform_get_param(
               mContext.HalUcHandle, PARAM_ID_IN_PCM_CONFIG, (void*)(&pcm_config_in));

        if (!mContext.mIsConfigured ) {
            platform_elite_apis.platform_start_stream(mContext.HalUcHandle, true);
            LOG(INFO) << __func__ << " platform_start_stream " << (void*)(mContext.HalUcHandle)
                << " SampleRate = " << " frame_size = " << frameSize << " frameCount = "
                << frameCount;
           mContext.mIsConfigured = true;
           mContext.mIsCapture = true;
            LOG(DEBUG) << __func__ <<" frame_size = " << frameSize << " frameCount = "
                << frameCount<< " period_size = " << pcm_config_in.period_size
                << " period_count = " << pcm_config_in.period_count;

        }

        if((pcm_config_in.period_size > 0) && (pcm_config_in.period_count > 0)
                && (frameCount > pcm_config_in.period_size)) {
            uint32_t periodCount = frameCount/pcm_config_in.period_size;
            if(periodCount > (pcm_config_in.period_count/2)) {
                periodCount = pcm_config_in.period_count/2;
            }
            frameCount = periodCount * pcm_config_in.period_size;
        }

        int read_bytes = platform_elite_apis.platform_stream_read(
               mContext.HalUcHandle,byteBuffer, frameCount);
        if(read_bytes >= 0) {
            *actualFrameCount = read_bytes/frameSize;
        } else {
            *actualFrameCount = 0;
        }
        LOG(VERBOSE) << __func__ << " platform_stream_read " << (void*)(mContext.HalUcHandle)
            << " req bytes = " << frameCount << " read_bytes = " << read_bytes
            << " actualFrameCount " << actualFrameCount;

    }else{

        if (!mSkipNextTransfer) {
            if (!mContext.mIsConfigured) {
                LOG(INFO) << __func__ << " platform_start_stream for handle "
                    << (void*)(mContext.HalUcHandle);
                platform_elite_apis.platform_start_stream(mContext.HalUcHandle, false);
                mContext.mIsConfigured = true;
                mContext.mIsCapture = false;
                mFramesSinceStart = 0;
                mStartTimeNs = ::android::uptimeNanos();
            }
            platform_elite_apis.platform_stream_write(mContext.HalUcHandle, buffer, frameCount);
            *actualFrameCount = frameCount;
        } else {
            LOG(DEBUG) << __func__ << ": skipping transfer (" << frameCount << " frames)";
            *actualFrameCount = frameCount;
            if (mIsInput) memset(buffer, 0, frameCount * mFrameSizeBytes);
            mSkipNextTransfer = false;
        }
        const long bufferDurationUs = //40ms
                (*actualFrameCount) * MICROS_PER_SECOND / mContext.getSampleRate();
        const auto totalDurationUs = //40 ms --> 4096
                (::android::uptimeNanos() - mStartTimeNs) / NANOS_PER_MICROSECOND;
        mFramesSinceStart += *actualFrameCount; // 4096
        const long totalOffsetUs =
                mFramesSinceStart * MICROS_PER_SECOND / mContext.getSampleRate() - totalDurationUs;
        if (totalOffsetUs > 0) {
            const long sleepTimeUs = std::min(totalOffsetUs, bufferDurationUs);
            LOG(INFO) << __func__ << ": sleeping for " << sleepTimeUs << " us";
            usleep(sleepTimeUs);
        } else {
            mSkipNextTransfer = true;
        }
    }

    return ::android::OK;
}

void StreamLegacy::shutdown() {
    mIsInitialized = false;
    if (!mIsInput)
        platform_elite_apis.platform_close_output_stream(mContext.HalUcHandle);
	else
        platform_elite_apis.platform_close_input_stream(mContext.HalUcHandle);
}


StreamOutLegacy::StreamOutLegacy(StreamContext&& context, const SourceMetadata& sourceMetadata,
                                   const std::optional<AudioOffloadInfo>& offloadInfo)
    : StreamOut(std::move(context), offloadInfo),
      StreamSwitcher(&mContextInstance, sourceMetadata){

}

StreamSwitcher::DeviceSwitchBehavior StreamOutLegacy::switchCurrentStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices){
    LOG(DEBUG) << __func__;
    if (devices.empty())
        return DeviceSwitchBehavior::USE_CURRENT_STREAM;
    // This implementation effectively postpones stream creation until
    // receiving the first call to 'setConnectedDevices' with a non-empty list.
    if (devices.empty())
        return DeviceSwitchBehavior::SWITCH_TO_STUB_STREAM;

    return isStubStream() ? DeviceSwitchBehavior::CREATE_NEW_STREAM :
        DeviceSwitchBehavior::USE_CURRENT_STREAM;
}
std::unique_ptr<StreamCommonInterfaceEx> StreamOutLegacy::createNewStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices,
        StreamContext* context, const Metadata& metadata){
    return std::unique_ptr<StreamCommonInterfaceEx>(new InnerStreamWrapper<StreamLegacy>(
        context, metadata, devices));
}

ndk::ScopedAStatus StreamOutLegacy::configureMMapStream(int32_t* fd, int64_t* burstSizeFrames,
                                                    int32_t* flags, int32_t* bufferSizeFrames){

    int32_t _ret = platform_elite_apis.platform_configure_mmap_playback(getContext().HalUcHandle,fd,burstSizeFrames,flags,bufferSizeFrames);
    if(_ret<0){
        LOG(ERROR) << __func__ << " :something wrong with create_mmap_buffer, ret:"<<_ret;
    }
    return ndk::ScopedAStatus::ok();
}

StreamInLegacy::StreamInLegacy(StreamContext&& context, const SinkMetadata& sinkMetadata,
                                 const std::vector<MicrophoneInfo>& microphones)
    : StreamIn(std::move(context), microphones),
      StreamSwitcher(&mContextInstance, sinkMetadata){
}

StreamSwitcher::DeviceSwitchBehavior StreamInLegacy::switchCurrentStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices) {
    LOG(DEBUG) << __func__;
    if (devices.empty())
        return DeviceSwitchBehavior::USE_CURRENT_STREAM;
    // This implementation effectively postpones stream creation until
    // receiving the first call to 'setConnectedDevices' with a non-empty list.
    if (devices.empty())
        return DeviceSwitchBehavior::SWITCH_TO_STUB_STREAM;
        
    return isStubStream() ? DeviceSwitchBehavior::CREATE_NEW_STREAM :
        DeviceSwitchBehavior::USE_CURRENT_STREAM;
}

std::unique_ptr<StreamCommonInterfaceEx> StreamInLegacy::createNewStream(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices,
        StreamContext* context, const Metadata& metadata) {
    return std::unique_ptr<StreamCommonInterfaceEx>(new InnerStreamWrapper<StreamLegacy>(
        context, metadata, devices));
}

ndk::ScopedAStatus StreamInLegacy::configureMMapStream(int32_t* fd, int64_t* burstSizeFrames,
                                                    int32_t* flags, int32_t* bufferSizeFrames){

    int32_t _ret = platform_elite_apis.platform_configure_mmap_record(getContext().HalUcHandle,fd,burstSizeFrames,flags,bufferSizeFrames);
    if(_ret<0){
        LOG(ERROR) << __func__ << " : something wrong with create_mmap_buffer, ret:"<<_ret;
    }
    return ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::audio::core
