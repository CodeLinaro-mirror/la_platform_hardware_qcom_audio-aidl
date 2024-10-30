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

#pragma once

#include "core-impl/Stream.h"
#include "core-impl/Platform.h"
#include "StreamSwitcher.h"
namespace aidl::android::hardware::audio::core {

class StreamLegacy : public StreamCommonImpl {
  public:
    StreamLegacy(StreamContext* context, const Metadata& metadata,
         const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices);

    // Methods of 'DriverInterface'.
    ::android::status_t init() override;
    ::android::status_t drain(StreamDescriptor::DrainMode) override;
    ::android::status_t flush() override;
    ::android::status_t pause() override;
    ::android::status_t standby() override;
    ::android::status_t start() override;
    ::android::status_t transfer(void* buffer, size_t frameCount, size_t* actualFrameCount,
                                 int32_t* latencyMs) override;
    ::android::status_t refinePosition(StreamDescriptor::Position* position) override;
    void shutdown() override;

  private:
    const size_t mBufferSizeFrames;
    const size_t mFrameSizeBytes;
    const int mSampleRate;
    const bool mIsAsynchronous;
    const bool mIsInput;
    bool mIsInitialized = false;  // Used for validating the state machine logic.
    bool mIsStandby = true;       // Used for validating the state machine logic.
    Platform mPlatform{Platform::getInstance()};

    int64_t mStartTimeNs = 0;
    long mFramesSinceStart = 0;
    bool mSkipNextTransfer = false;
};

class StreamOutLegacy final : public StreamOut, public StreamSwitcher{
    public:
        StreamOutLegacy(StreamContext&& context,
            const ::aidl::android::hardware::audio::common::SourceMetadata& sourceMetadata,
            const std::optional<::aidl::android::media::audio::common::AudioOffloadInfo>&
                     offloadInfo);
        ndk::ScopedAStatus configureMMapStream(int32_t* fd, int64_t* burstSizeFrames,
                                                            int32_t* flags,
                                                            int32_t* bufferSizeFrames) override;
    private:
        DeviceSwitchBehavior switchCurrentStream(
            const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices
            ) override;
        std::unique_ptr<StreamCommonInterfaceEx> createNewStream(
            const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices,
        StreamContext* context, const Metadata& metadata) override;

        void onClose(StreamDescriptor::State) override { defaultOnClose(); }
        //Platform* platform{new Platform()};

};

class StreamInLegacy final : public StreamIn, public StreamSwitcher{
    public:
        StreamInLegacy(StreamContext&& context,
            const ::aidl::android::hardware::audio::common::SinkMetadata& sinkMetadata,
            const std::vector<::aidl::android::media::audio::common::MicrophoneInfo>& microphones);
        ndk::ScopedAStatus configureMMapStream(int32_t* fd, int64_t* burstSizeFrames,
                                                            int32_t* flags,
                                                            int32_t* bufferSizeFrames) override;
    private:
        DeviceSwitchBehavior switchCurrentStream(
            const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices
            ) override;
        std::unique_ptr<StreamCommonInterfaceEx> createNewStream(
            const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices,
        StreamContext* context, const Metadata& metadata) override;

        void onClose(StreamDescriptor::State) override { defaultOnClose(); }
        //Platform* platform{new Platform()};

};

}