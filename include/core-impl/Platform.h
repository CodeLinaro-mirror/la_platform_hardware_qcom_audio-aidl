/*
 * Copyright (c) 2024, Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */
#pragma once
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <variant>
#include <StreamWorker.h>
#include <Utils.h>
#include <aidl/android/hardware/audio/common/SinkMetadata.h>
#include <aidl/android/hardware/audio/common/SourceMetadata.h>
#include <aidl/android/hardware/audio/core/BnStreamCommon.h>
#include <aidl/android/hardware/audio/core/BnStreamIn.h>
#include <aidl/android/hardware/audio/core/BnStreamOut.h>
#include <aidl/android/hardware/audio/core/IStreamCallback.h>
#include <aidl/android/hardware/audio/core/IStreamOutEventCallback.h>
#include <aidl/android/hardware/audio/core/StreamDescriptor.h>
#include <aidl/android/media/audio/common/AudioDevice.h>
#include <aidl/android/media/audio/common/AudioIoFlags.h>
#include <aidl/android/media/audio/common/AudioOffloadInfo.h>
#include <aidl/android/media/audio/common/AudioPortConfig.h>
#include <aidl/android/media/audio/common/MicrophoneInfo.h>
#include <aidl/android/media/audio/common/AudioChannelLayout.h>
#include <aidl/android/media/audio/common/AudioDeviceAddress.h>
#include <aidl/android/media/audio/common/AudioDeviceDescription.h>
#include <aidl/android/media/audio/common/AudioDeviceType.h>
#include <aidl/android/media/audio/common/AudioFormatDescription.h>
#include <aidl/android/media/audio/common/AudioFormatType.h>
#include <aidl/android/media/audio/common/PcmType.h>
#include <media/stagefright/foundation/MediaDefs.h>
#include <error/expected_utils.h>
#include <fmq/AidlMessageQueue.h>
#include <system/thread_defs.h>
#include <utils/Errors.h>
#include "core-impl/ChildInterface.h"
#include "core-impl/SoundDose.h"
#include "core-impl/utils.h"

class Platform{
  public:
    Platform();
    ~Platform();
    using Metadata =
        std::variant<::aidl::android::hardware::audio::common::SinkMetadata /*IStreamIn*/,
                        ::aidl::android::hardware::audio::common::SourceMetadata /*IStreamOut*/>;
    void initializeMaps();
    void getUsecaseRender(
        const ::aidl::android::media::audio::common::AudioPortConfig& mixPortConfig,
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& audioDevice,
        void **HalUcHandle
    );
    void getUsecaseCapture(
        const ::aidl::android::media::audio::common::AudioPortConfig& mixPortConfig,
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& audioDevice,
        const Metadata& sinkMetadata,
        void **HalUcHandle
    );
    audio_channel_mask_t getHalInChannelLayout(
        const ::aidl::android::media::audio::common::AudioChannelLayout&
            aidlChannelLayout) const;
    audio_source_t getHalInputSourceId(
        const ::aidl::android::media::audio::common::AudioSource&
            aidlSource) const;
    audio_format_t getHalFormatId(
        const ::aidl::android::media::audio::common::AudioFormatDescription&
            formatDescription) const;
    audio_channel_mask_t getHalOutChannelLayout(
        const ::aidl::android::media::audio::common::AudioChannelLayout&
            aidlChannelLayout) const;
    audio_output_flags_t opflagconverter(
        const ::aidl::android::media::audio::common::AudioPortConfig&
            mPortConfig);
    audio_input_flags_t inpflagconverter(
        const ::aidl::android::media::audio::common::AudioPortConfig&
            mPortConfig);
    Usecase mapTaginPlatform(int legacy_uc_id);
    static Platform& getInstance();
};