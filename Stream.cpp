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

#include <pthread.h>

#define ATRACE_TAG ATRACE_TAG_AUDIO
#define LOG_TAG "AHAL_Stream"
#include <Utils.h>
#include <android-base/logging.h>
#include <android/binder_ibinder_platform.h>
#include <cutils/properties.h>
#include <utils/SystemClock.h>
#include <utils/Trace.h>

#include "core-impl/Stream.h"

#include <audio_hw.h>

#include <media/stagefright/foundation/MediaDefs.h>

using aidl::android::hardware::audio::common::AudioOffloadMetadata;
using aidl::android::hardware::audio::common::getChannelCount;
using aidl::android::hardware::audio::common::getFrameSizeInBytes;
using aidl::android::hardware::audio::common::isBitPositionFlagSet;
using aidl::android::hardware::audio::common::SinkMetadata;
using aidl::android::hardware::audio::common::SourceMetadata;
using aidl::android::media::audio::common::AudioDevice;
using aidl::android::media::audio::common::AudioDualMonoMode;
using aidl::android::media::audio::common::AudioInputFlags;
using aidl::android::media::audio::common::AudioIoFlags;
using aidl::android::media::audio::common::AudioLatencyMode;
using aidl::android::media::audio::common::AudioOffloadInfo;
using aidl::android::media::audio::common::AudioOutputFlags;
using aidl::android::media::audio::common::AudioPlaybackRate;
using aidl::android::media::audio::common::MicrophoneDynamicInfo;
using aidl::android::media::audio::common::MicrophoneInfo;

using aidl::android::media::audio::common::AudioPortExt;
using aidl::android::media::audio::common::AudioDeviceAddress;

using ::aidl::android::media::audio::common::AudioChannelLayout;
using ::aidl::android::media::audio::common::AudioDeviceAddress;
using ::aidl::android::media::audio::common::AudioDeviceDescription;
using ::aidl::android::media::audio::common::AudioDeviceType;
using ::aidl::android::media::audio::common::AudioFormatDescription;
using ::aidl::android::media::audio::common::AudioFormatType;
using ::aidl::android::media::audio::common::PcmType;
using ::aidl::android::media::audio::common::AudioSource;

extern platform_elite_api_t platform_elite_apis;

audio_output_flags_t opflagconverter(
  const ::aidl::android::media::audio::common::AudioPortConfig& mPortConfig){
    const auto &flagsTag = mPortConfig.flags.value().getTag();
    constexpr auto flagCastToint = [](auto flag)
    {
        return static_cast<int32_t>(flag);
    };

    constexpr auto PrimaryPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::PRIMARY));
    constexpr auto DirectPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::DIRECT));
    constexpr auto FastPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::FAST));
    constexpr auto DeepbufferPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::DEEP_BUFFER));
    constexpr auto compressPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::COMPRESS_OFFLOAD));
    constexpr auto NonblockingPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::NON_BLOCKING));
    constexpr auto AV_SyncPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::HW_AV_SYNC));
    constexpr auto TtsPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::TTS));
    constexpr auto RawPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::RAW));
    constexpr auto SyncPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::SYNC));
    constexpr auto NonAudioPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::IEC958_NONAUDIO));
    constexpr auto DirectPcmPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::DIRECT_PCM));
    constexpr auto NoirqPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::MMAP_NOIRQ));
    constexpr auto RXPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::VOIP_RX));
    constexpr auto MusicPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::INCALL_MUSIC));

    if (flagsTag == AudioIoFlags::Tag::output)
    {
        auto &outFlags =
            mPortConfig.flags.value().get<AudioIoFlags::Tag::output>();
        if (outFlags == PrimaryPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_PRIMARY;
        }
        else if (outFlags == DeepbufferPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_DEEP_BUFFER;
        }
        else if (outFlags == DirectPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_DIRECT;
        }
        else if (outFlags == FastPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_FAST;
        }
        else if (outFlags == compressPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_COMPRESS_OFFLOAD;
        }
        else if (outFlags == NonblockingPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_NON_BLOCKING;
        }
        else if (outFlags == AV_SyncPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_HW_AV_SYNC;
        }
        else if (outFlags == TtsPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_TTS;
        }
        else if (outFlags == RawPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_RAW;
        }
        else if (outFlags == SyncPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_SYNC;
        }
        else if (outFlags == NonAudioPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_IEC958_NONAUDIO;
        }
        else if (outFlags == DirectPcmPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_DIRECT_PCM;
        }
        else if (outFlags == NoirqPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_MMAP_NOIRQ;
        }
        else if (outFlags == RXPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_VOIP_RX;
        }
        else if (outFlags == MusicPlaybackFlags)
        {
            return AUDIO_OUTPUT_FLAG_INCALL_MUSIC;
        }
        else
        {
            return AUDIO_OUTPUT_FLAG_NONE;
        }
    }
    else
    {
        return AUDIO_OUTPUT_FLAG_NONE;
    }
}

audio_input_flags_t inpflagconverter(
  const ::aidl::android::media::audio::common::AudioPortConfig& mPortConfig){
    const auto &flagsTag = mPortConfig.flags.value().getTag();
    constexpr auto flagCastToint = [](auto flag)
    {
        return static_cast<int32_t>(flag);
    };

    constexpr auto FastInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::FAST));
    constexpr auto HwHotwordInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::HW_HOTWORD));
    constexpr auto RawInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::RAW));
    constexpr auto SyncInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::SYNC));
    constexpr auto MmapNoirqInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::MMAP_NOIRQ));
    constexpr auto VoipTxInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::VOIP_TX));
    constexpr auto HwAvSyncInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::HW_AV_SYNC));
    constexpr auto DirectInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::DIRECT));
    constexpr auto UltraSoundInputFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::ULTRASOUND));

    if (flagsTag == AudioIoFlags::Tag::input)
    {
        auto &inFlags =
            mPortConfig.flags.value().get<AudioIoFlags::Tag::input>();
        if (inFlags == FastInputFlags)
        {
            return AUDIO_INPUT_FLAG_FAST;
        }
        else if (inFlags == HwHotwordInputFlags)
        {
            return AUDIO_INPUT_FLAG_HW_HOTWORD;
        }
        else if (inFlags == RawInputFlags)
        {
            return AUDIO_INPUT_FLAG_RAW;
        }
        else if (inFlags == SyncInputFlags)
        {
            return AUDIO_INPUT_FLAG_SYNC;
        }
        else if (inFlags == MmapNoirqInputFlags)
        {
            return AUDIO_INPUT_FLAG_MMAP_NOIRQ;
        }
        else if (inFlags == VoipTxInputFlags)
        {
            return AUDIO_INPUT_FLAG_VOIP_TX;
        }
        else if (inFlags == HwAvSyncInputFlags)
        {
            return AUDIO_INPUT_FLAG_HW_AV_SYNC;
        }
        else if (inFlags == DirectInputFlags)
        {
            return AUDIO_INPUT_FLAG_DIRECT;
        }
        else if (inFlags == UltraSoundInputFlags)
        {
            return AUDIO_INPUT_FLAG_ULTRASOUND;
        }
    }
    return AUDIO_INPUT_FLAG_NONE;
}


Usecase mapTaginPlatform(int legacy_uc_id){
    switch(legacy_uc_id){
        case USECASE_AUDIO_PLAYBACK_MEDIA:
            return Usecase::PRIMARY_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_MEDIA_LL:
            return Usecase::LOW_LATENCY_PRIMARY_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_SYS_NOTIFICATION:
            return Usecase::SYS_NOTIFICATION_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_NAV_GUIDANCE:
            return Usecase::NAV_GUIDANCE_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_NAV_GUIDANCE_LL:
            return Usecase::LOW_LATENCY_NAV_GUIDANCE_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_PHONE:
            return Usecase::PHONE_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_PHONE_LL:
            return Usecase::LOW_LATENCY_PHONE_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_ALERTS:
            return Usecase::ALERTS_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_ALERTS_LL:
            return Usecase::LOW_LATENCY_ALERTS_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_FRONT_PASSENGER:
            return Usecase::FRONT_PASSENGER_PLAYBACK;
        case USECASE_AUDIO_PLAYBACK_REAR_SEAT:
            return Usecase::REAR_SEAT_PLAYBACK;
        case USECASE_AUDIO_RECORD_BUS:
            return Usecase::BUS_CAPTURE;
        case USECASE_AUDIO_RECORD_BUS_FRONT_PASSENGER:
            return Usecase::FRONT_PASSENGER_CAPTURE;
        case USECASE_AUDIO_RECORD_BUS_REAR_SEAT:
            return Usecase::REAR_SEAT_CAPTURE;
        case USECASE_AUDIO_PLAYBACK_SYNTHESIZER:
            return Usecase::SYNTHESIZER_PLAYBACK;
        case USECASE_AUDIO_RECORD:
            return Usecase::COMPRESS_CAPTURE;
        case USECASE_AUDIO_RECORD_COMPRESS3:
            return Usecase::COMPRESS_CAPTURE;
        default:
            return Usecase::INVALID;
    }
}

template <typename S, typename T>
std::map<S, T> make_DirectMap(const std::vector<std::pair<S, T>>& v) {
    std::map<S, T> result(v.begin(), v.end());
    if (result.size() != v.size()) {
        LOG(FATAL) << __func__ << "Duplicate key elements detected";
    }
    return result;
}

template <typename S, typename T>
std::map<T, S> make_ReverseMap(const std::vector<std::pair<S, T>>& v) {
    std::map<T, S> result;
    std::transform(v.begin(), v.end(), std::inserter(result, result.begin()),
                   [](const std::pair<S, T>& p) {
                       return std::make_pair(p.second, p.first);
                   });
    if (result.size() != v.size()) {
        LOG(FATAL) << __func__ << "Duplicate key elements detected";
    }
    return result;
}

// AudioFormat Conversions
AudioFormatDescription make_AudioFormatDescription(AudioFormatType type) {
    AudioFormatDescription result;
    result.type = type;
    return result;
}

AudioFormatDescription make_AudioFormatDescription(PcmType pcm) {
    auto result = make_AudioFormatDescription(AudioFormatType::PCM);
    result.pcm = pcm;
    return result;
}

AudioFormatDescription make_AudioFormatDescription(
    const std::string& encoding) {
    AudioFormatDescription result;
    result.type =
        ::aidl::android::media::audio::common::AudioFormatType::NON_PCM;
    result.encoding = encoding;
    return result;
}

AudioFormatDescription make_AudioFormatDescription(
    PcmType transport, const std::string& encoding) {
    auto result = make_AudioFormatDescription(encoding);
    result.pcm = transport;
    return result;
}

using FormatPairElite = std::pair<audio_format_t, AudioFormatDescription>;
using FormatPairsElite = std::vector<FormatPairElite>;

FormatPairsElite getFormatPairsElite() {
    // TODO other formats
    FormatPairsElite pairs = {{
        {AUDIO_FORMAT_PCM_16_BIT,
         make_AudioFormatDescription(PcmType::INT_16_BIT)},
        {AUDIO_FORMAT_PCM_8_BIT,
         make_AudioFormatDescription(PcmType::UINT_8_BIT)},
        {AUDIO_FORMAT_PCM_32_BIT,
         make_AudioFormatDescription(PcmType::INT_32_BIT)},
        {AUDIO_FORMAT_PCM_8_24_BIT,
         make_AudioFormatDescription(PcmType::FIXED_Q_8_24)},
        {AUDIO_FORMAT_PCM_FLOAT,
         make_AudioFormatDescription(PcmType::FLOAT_32_BIT)},
        {AUDIO_FORMAT_PCM_24_BIT_PACKED,
         make_AudioFormatDescription(PcmType::INT_24_BIT)},
        {AUDIO_FORMAT_AAC,
         make_AudioFormatDescription(android::MEDIA_MIMETYPE_AUDIO_AAC_LC)},
    }};
    return pairs;
}

using InSourcePair = std::pair<audio_source_t, AudioSource>;
using InSourcePairs = std::vector<InSourcePair>;
const InSourcePairs& getInSourcepairs() {
	static const InSourcePairs pairs = {{
		{AUDIO_SOURCE_DEFAULT, AudioSource::DEFAULT},
		{AUDIO_SOURCE_MIC, AudioSource::MIC},
		{AUDIO_SOURCE_VOICE_UPLINK, AudioSource::VOICE_UPLINK},
		{AUDIO_SOURCE_VOICE_DOWNLINK, AudioSource::VOICE_DOWNLINK},
		{AUDIO_SOURCE_VOICE_CALL, AudioSource::VOICE_CALL},
		{AUDIO_SOURCE_CAMCORDER, AudioSource::CAMCORDER},
		{AUDIO_SOURCE_VOICE_RECOGNITION, AudioSource::VOICE_RECOGNITION},
		{AUDIO_SOURCE_VOICE_COMMUNICATION, AudioSource::VOICE_COMMUNICATION},
		{AUDIO_SOURCE_REMOTE_SUBMIX, AudioSource::REMOTE_SUBMIX},
		{AUDIO_SOURCE_UNPROCESSED, AudioSource::UNPROCESSED},
		{AUDIO_SOURCE_VOICE_PERFORMANCE, AudioSource::VOICE_PERFORMANCE},
		{AUDIO_SOURCE_ECHO_REFERENCE, AudioSource::ECHO_REFERENCE},
		{AUDIO_SOURCE_FM_TUNER, AudioSource::FM_TUNER},
	}};
	return pairs;
}

using ChLayoutPair = std::pair<audio_channel_mask_t, AudioChannelLayout>;
using ChLayoutPairs = std::vector<ChLayoutPair>;

const ChLayoutPairs& getOutChLayoutPairs() {
    // TODO expand the support
    static const ChLayoutPairs pairs = {{
        {AUDIO_CHANNEL_OUT_MONO,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_MONO)},
        {AUDIO_CHANNEL_OUT_STEREO,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_STEREO)},
        {AUDIO_CHANNEL_OUT_2POINT1,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_2POINT1)},
        {AUDIO_CHANNEL_OUT_TRI,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_TRI)},
        {AUDIO_CHANNEL_OUT_SURROUND,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_SURROUND)},
        {AUDIO_CHANNEL_OUT_5POINT1,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_5POINT1)},
        {AUDIO_CHANNEL_OUT_7POINT1,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_7POINT1)},
    }};
    return pairs;
}

const ChLayoutPairs& getInChLayoutPairs() {
    // TODO expand the support
    static const ChLayoutPairs pairs = {{
        {AUDIO_CHANNEL_IN_MONO,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_MONO)},
        {AUDIO_CHANNEL_IN_STEREO,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_STEREO)},
        {AUDIO_CHANNEL_IN_TRI,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_TRI)},
        {AUDIO_CHANNEL_IN_5POINT1,
	AudioChannelLayout::make<AudioChannelLayout::Tag::layoutMask>(
		AudioChannelLayout::LAYOUT_5POINT1)},
    }};
    return pairs;
}


namespace aidl::android::hardware::audio::core {

void StreamContext::initializeMaps() {

        mAidlToHalAudioFormatMap =
            make_ReverseMap<audio_format_t, AudioFormatDescription>(
                getFormatPairsElite());

        mAidlToHalInChannelLayoutMap =
            make_ReverseMap<audio_channel_mask_t, AudioChannelLayout>(
                getInChLayoutPairs());

        mAidlToHalOutChannelLayoutMap =
            make_ReverseMap<audio_channel_mask_t, AudioChannelLayout>(
                getOutChLayoutPairs());

        mAidlToHalInpSourceMap =
            make_ReverseMap<audio_source_t, AudioSource>(
                getInSourcepairs());
}


void StreamContext::fillDescriptor(StreamDescriptor* desc) {
    if (mCommandMQ) {
        desc->command = mCommandMQ->dupeDesc();
    }
    if (mReplyMQ) {
        desc->reply = mReplyMQ->dupeDesc();
    }
    if (mDataMQ) {
        desc->frameSizeBytes = getFrameSize();
        desc->bufferSizeFrames = getBufferSizeInFrames();
        desc->audio.set<StreamDescriptor::AudioBuffer::Tag::fmq>(mDataMQ->dupeDesc());
    }
}

audio_channel_mask_t StreamContext::getHalInChannelLayout(
    const ::aidl::android::media::audio::common::AudioChannelLayout&
        aidlChannelLayout) const {
    auto element = mAidlToHalInChannelLayoutMap.find(aidlChannelLayout);
    if (element == mAidlToHalInChannelLayoutMap.cend()) {
        LOG(ERROR) << __func__
          << " failed to find corressponding hal channel layout for " << " : "
          << AUDIO_CHANNEL_IN_MONO <<  " : " << AudioChannelLayout::LAYOUT_MONO
          << " :: "  << AUDIO_CHANNEL_IN_STEREO <<  " : " << AudioChannelLayout::LAYOUT_STEREO
          << " :: " << AUDIO_CHANNEL_IN_TRI << AudioChannelLayout::LAYOUT_TRI
          << " :: " << " : " << AUDIO_CHANNEL_IN_5POINT1
          << " " << aidlChannelLayout.toString() << " index = " << element->second;
        // no format found hence return DEFAULT;
        return AUDIO_CHANNEL_IN_STEREO;
    }
    else
    {
        LOG(INFO) << __func__ << " Found the ChannelLayout id " <<element->second << " for "
                  << aidlChannelLayout.toString();
    }
    return element->second;
}

audio_source_t StreamContext::getHalInputSourceId(
    const ::aidl::android::media::audio::common::AudioSource&
        aidlSource) const {
    LOG(INFO) << __func__
          << "Entered with Source " <<  ::android::internal::ToString(aidlSource);

    LOG(INFO) << __func__ << "AudioSource: Aidl to HAL ";
    for (const auto& [key, value] : mAidlToHalInpSourceMap) {
        LOG(INFO) << "Key : " << ::android::internal::ToString(key) << " => "
                  << " Hal Source :0x" << std::hex << value << std::endl;
    }
    auto element = mAidlToHalInpSourceMap.find(aidlSource);
    if (element == mAidlToHalInpSourceMap.cend()) {
        LOG(ERROR) << __func__
                   << " failed to find corressponding hal format for "
                   << ::android::internal::ToString(aidlSource);
        // no format found hence return DEFAULT;
        return AUDIO_SOURCE_DEFAULT;
    }
    else {
        LOG(INFO) << __func__
              << "Found hal source :" << element->second;
    }
    return element->second;
}



size_t StreamContext::getBufferSizeInFrames() const {
    if (mDataMQ) {
        return mDataMQ->getQuantumCount() * mDataMQ->getQuantumSize() / getFrameSize();
    }
    return 0;
}

size_t StreamContext::getFrameSize() const {
    return getFrameSizeInBytes(mFormat, mChannelLayout);
}

bool StreamContext::isValid() const {
    if (mCommandMQ && !mCommandMQ->isValid()) {
        LOG(ERROR) << "command FMQ is invalid";
        return false;
    }
    if (mReplyMQ && !mReplyMQ->isValid()) {
        LOG(ERROR) << "reply FMQ is invalid";
        return false;
    }
    if (getFrameSize() == 0) {
        LOG(ERROR) << "frame size is invalid";
        return false;
    }
    if (mDataMQ && !mDataMQ->isValid()) {
        LOG(ERROR) << "data FMQ is invalid";
        return false;
    }
    return true;
}

void StreamContext::startStreamDataProcessor() {
    auto streamDataProcessor = mStreamDataProcessor.lock();
    if (streamDataProcessor != nullptr) {
        streamDataProcessor->startDataProcessor(mSampleRate, getChannelCount(mChannelLayout),
                                                mFormat);
    }
}

void StreamContext::reset() {
    mCommandMQ.reset();
    mReplyMQ.reset();
    mDataMQ.reset();
}

audio_channel_mask_t StreamContext::getHalOutChannelLayout(
    const ::aidl::android::media::audio::common::AudioChannelLayout&
        aidlChannelLayout) const {
    auto element = mAidlToHalOutChannelLayoutMap.find(aidlChannelLayout);
    if (element == mAidlToHalOutChannelLayoutMap.cend()) {
        LOG(ERROR) << __func__
                   << " failed to find corressponding hal channel layout for "
                   << aidlChannelLayout.toString();
        // no format found hence return DEFAULT;
        return AUDIO_CHANNEL_OUT_STEREO;
    }
    else
    {
        LOG(INFO) << __func__
              << " Found the ChannelLayout" <<element->second;
    }
    return element->second;
}

audio_format_t StreamContext::getHalFormatId(
    const ::aidl::android::media::audio::common::AudioFormatDescription&
        formatDescription) const {

    LOG(INFO) << __func__
          << "Entered with format " <<  formatDescription.toString();

    LOG(INFO) << __func__ << "formats: Aidl to HAL ";
    for (const auto& [key, value] : mAidlToHalAudioFormatMap) {
        LOG(INFO) << "Key : " << key.toString() << " => " << " Hal Format :0x" << std::hex
                  << value << std::endl;
    }
    auto element = mAidlToHalAudioFormatMap.find(formatDescription);
    if (element == mAidlToHalAudioFormatMap.cend()) {
        LOG(ERROR) << __func__
                   << " failed to find corressponding hal format for "
                   << formatDescription.toString();
        // no format found hence return DEFAULT;
        return AUDIO_FORMAT_DEFAULT;
    }
    else {
        LOG(INFO) << __func__
              << "Found format :" << element->second;
    }
    return element->second;
}


void StreamContext::getUsecaseRender(
    const ::aidl::android::media::audio::common::AudioPortConfig& mixPortConfig,
    const std::vector<::aidl::android::media::audio::common::AudioDevice>& audioDevice
)
{
    platform_stream_t platform_stream;
    void* uc_handle = NULL;

    if (!mixPortConfig.flags ||
        mixPortConfig.ext.getTag() != AudioPortExt::Tag::mix) {
        LOG(ERROR) << __func__
                   << " cannot determine usecase, no flags set for mix port "
                      "config or it isn't mix port, "
                   << mixPortConfig.toString();
        return;
    }

    LOG(VERBOSE) << __func__ << " Enter ";

    const auto& mixUsecase =
        mixPortConfig.ext.get<AudioPortExt::Tag::mix>().usecase;
    //const auto mixUsecaseTag = mixUsecase.getTag();

    const auto& flagsTag = mixPortConfig.flags.value().getTag();
    constexpr auto flagCastToint = [](auto flag) {
        return static_cast<int32_t>(flag);
    };

    constexpr int32_t noneFlags = 0;
    constexpr auto PrimaryPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::PRIMARY));
    constexpr auto deepBufferPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::DEEP_BUFFER));
    constexpr auto compressOffloadPlaybackFlags = static_cast<int32_t>(
        1 << flagCastToint(AudioOutputFlags::DIRECT) |
        1 << flagCastToint(AudioOutputFlags::COMPRESS_OFFLOAD) |
        1 << flagCastToint(AudioOutputFlags::NON_BLOCKING) |
        1 << flagCastToint(AudioOutputFlags::GAPLESS_OFFLOAD));
    constexpr auto compressCaptureFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::DIRECT));
    constexpr auto lowLatencyPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::PRIMARY) |
                             1 << flagCastToint(AudioOutputFlags::FAST));
    constexpr auto pcmOffloadPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::DIRECT));
    constexpr auto voipPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::VOIP_RX));
    constexpr auto spatialPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::SPATIALIZER));
    constexpr auto recordVoipFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::VOIP_TX));
    constexpr auto ullPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::FAST) |
                             1 << flagCastToint(AudioOutputFlags::RAW));
    constexpr auto mmapPlaybackFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioOutputFlags::DIRECT) |
                             1 << flagCastToint(AudioOutputFlags::MMAP_NOIRQ));
    constexpr auto mmapRecordFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::MMAP_NOIRQ));

    LOG (INFO) << __func__ <<" audioDevice.size = " << audioDevice.size();

    if (audioDevice.size() == 1) {

        std::string devicAddress = audioDevice[0].address.get<AudioDeviceAddress::Tag::id>();
        bool isBusType = (std::string::npos != devicAddress.find("BUS")) ? true : false;

        LOG (INFO) << __func__ <<" AudioDeviceAddress = " << devicAddress;
        LOG (INFO) << __func__ <<" connection = " << audioDevice[0].type.connection;

        if (isBusType == true)
        {
            LOG (INFO) << __func__ << " Address = "
                << audioDevice[0].address.get<AudioDeviceAddress::Tag::id>();
            platform_stream_t platform_stream;
            platform_stream.sample_rate = mixPortConfig.sampleRate.value().value;
            const auto halFormat = getHalFormatId(mixPortConfig.format.value());
            platform_stream.format = halFormat;
            platform_stream.bus_address =
               audioDevice[0].address.get<AudioDeviceAddress::Tag::id>().c_str();

            //Get the flags
            if (mixPortConfig.flags.value().getTag() == AudioIoFlags::Tag::output)
            {
                LOG(INFO) << __func__ << " OUTPUT Stream";
                platform_stream.out_flags = opflagconverter(mixPortConfig);
                platform_stream.channel_mask =
                    getHalOutChannelLayout(mixPortConfig.channelMask.value());
                LOG(INFO) << __func__ << " Output stream flags :" << platform_stream.out_flags;
                //tag = AudioUsecase::Tag::DEEP_BUFFER_PLAYBACK;
            }
            LOG(INFO) << __func__ << " Stream open request got with : "
                << "SR = " << platform_stream.sample_rate << " "
                << "CM = " << platform_stream.channel_mask << " "
                << "FMT force 1 = " << platform_stream.format << " "
                << "Out Flags = " << platform_stream.out_flags << " "
                << "Bus address = " << platform_stream.bus_address;

            platform_stream.format = AUDIO_FORMAT_PCM_16_BIT; /* REMOVE THIS */

            platform_elite_apis.platform_get_usecase(platform_stream, &uc_handle, 0, 0);
            HalUcHandle = uc_handle;
            LOG(INFO) << __func__ << " stream_handle " << uc_handle << " Kept at ptr " << &uc_handle;
        }
    }
    else if (audioDevice.size() == 0) {
        LOG(ERROR) << __func__ << " No devices found";
    }
    else {
        LOG(ERROR) << __func__ << " Multiple devices found";
    }

    return;
}



void StreamContext::getUsecaseCapture(
    const ::aidl::android::media::audio::common::AudioPortConfig& mixPortConfig,
    const std::vector<::aidl::android::media::audio::common::AudioDevice>& audioDevice,
    const ::aidl::android::hardware::audio::common::SinkMetadata& sinkMetadata
) {
    Usecase tag = Usecase::INVALID;
    void* uc_handle = NULL;
    LOG(VERBOSE) << __func__ << " Enter ";
    if (!mixPortConfig.flags ||
        mixPortConfig.ext.getTag() != AudioPortExt::Tag::mix) {
        LOG(ERROR) << __func__
                   << " cannot determine usecase, no flags set for mix port "
                      "config or it isn't mix port, "
                   << mixPortConfig.toString();
    }
    const auto& mixUsecase =
        mixPortConfig.ext.get<AudioPortExt::Tag::mix>().usecase;
    const auto mixUsecaseTag = mixUsecase.getTag();

    const auto& flagsTag = mixPortConfig.flags.value().getTag();
    constexpr auto flagCastToint = [](auto flag) {
        return static_cast<int32_t>(flag);
    };

    constexpr int32_t noneFlags = 0;
    constexpr auto compressCaptureFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::DIRECT));
    constexpr auto mmapRecordFlags =
        static_cast<int32_t>(1 << flagCastToint(AudioInputFlags::MMAP_NOIRQ));

    if (audioDevice.size() == 1) {
        LOG (INFO) << __func__ <<" connection = " << audioDevice[0].type.connection;
        if (audioDevice[0].type.connection == "bus")
        {
            LOG (INFO) << __func__ << " Address = "
                << audioDevice[0].address.get<AudioDeviceAddress::Tag::id>();
            platform_stream_t platform_stream;
            platform_stream.sample_rate = mixPortConfig.sampleRate.value().value;
            const auto halFormat = getHalFormatId(mixPortConfig.format.value());
            platform_stream.format = halFormat;
            platform_stream.bus_address =
               audioDevice[0].address.get<AudioDeviceAddress::Tag::id>().c_str();

            //Get the flags
            if (mixPortConfig.flags.value().getTag() == AudioIoFlags::Tag::input)
            {
                LOG(INFO) << __func__ << " INPUT Stream"
                          << " SinkMetaData : " << sinkMetadata.toString().c_str();
                if (sinkMetadata.tracks.size() > 0)
                {
                    auto inp_source = sinkMetadata.tracks[0].source;
                    audio_source_t source = getHalInputSourceId(inp_source);
                    LOG(INFO) << __func__ << "HAL source identified is " << source;
                    platform_stream.source = source;
                }
                platform_stream.in_flags = inpflagconverter(mixPortConfig);
                platform_stream.channel_mask =
                    getHalInChannelLayout(mixPortConfig.channelMask.value());
                //tag = AudioUsecase::Tag::PCM_RECORD;
            }
            LOG(INFO) << __func__ << " Stream open request got with : "
                << "SR = " << platform_stream.sample_rate << " "
                << "CM = " << platform_stream.channel_mask << " "
                << "FMT = " << platform_stream.format << " "
                << "in Flags = " << platform_stream.in_flags << " "
                << "Bus address = " << platform_stream.bus_address;
            tag = mapTaginPlatform(platform_elite_apis.platform_get_usecase(
                     platform_stream, &uc_handle, 1, int32_t(AudioDeviceType::NONE)));
            //tag = Usecase::PCM_RECORD;
            LOG(INFO) << __func__ << " stream_handle " << uc_handle;
            //*(uc_handle)->stream_type = int32_t(AudioDeviceType::NONE);
        }
        else{
            LOG (INFO) << __func__ << " Address = "
                << audioDevice[0].address.get<AudioDeviceAddress::Tag::id>() <<" Type is: "
                << audioDevice[0].type.toString().c_str();
            platform_stream_t platform_stream;
            platform_stream.sample_rate = mixPortConfig.sampleRate.value().value;
            const auto halFormat = getHalFormatId(mixPortConfig.format.value());
            platform_stream.format = halFormat;
            if(audioDevice[0].type.type == AudioDeviceType::IN_MICROPHONE)
            {
                platform_stream.type = int32_t(AudioDeviceType::IN_MICROPHONE);
                LOG(ERROR) <<__func__<< "Found IN_MICROPHONE ";
            }
            //Get the flags
            if (mixPortConfig.flags.value().getTag() == AudioIoFlags::Tag::input)
            {
                LOG(INFO) << __func__ << " INPUT Stream" << " SinkMetaData : "
                          << sinkMetadata.toString().c_str();
                if (sinkMetadata.tracks.size() > 0)
                {
                    auto inp_source = sinkMetadata.tracks[0].source;
                    audio_source_t source = getHalInputSourceId(inp_source);
                    LOG(INFO) << __func__ << "HAL source identified is " << source;
                    platform_stream.source = source;
                }
                platform_stream.in_flags = inpflagconverter(mixPortConfig);
                platform_stream.channel_mask =
                    getHalInChannelLayout(mixPortConfig.channelMask.value());
            }
            LOG(INFO) << __func__ << " Stream open request got with : "
                << "SR = " << platform_stream.sample_rate << " "
                << "CM = " << platform_stream.channel_mask << " "
                << "FMT = " << platform_stream.format << " "
                << "in Flags = " << platform_stream.in_flags << " "
                << "Type = " << platform_stream.type;
            tag = mapTaginPlatform(platform_elite_apis.platform_get_usecase(
                         platform_stream, &uc_handle, 1, int32_t(AudioDeviceType::IN_MICROPHONE)));
            LOG(INFO) << __func__ << " stream_handle " << uc_handle;
            HalUcHandle = uc_handle;
        }
    }
    else if (audioDevice.size() == 0) {
        LOG(ERROR) << __func__ << " No devices found";
    }
    else {
        LOG(ERROR) << __func__ << " Multiple devices found";
    }
}



pid_t StreamWorkerCommonLogic::getTid() const {
#if defined(__ANDROID__)
    return pthread_gettid_np(pthread_self());
#else
    return 0;
#endif
}

std::string StreamWorkerCommonLogic::init() {
    if (mContext->getCommandMQ() == nullptr) return "Command MQ is null";
    if (mContext->getReplyMQ() == nullptr) return "Reply MQ is null";
    StreamContext::DataMQ* const dataMQ = mContext->getDataMQ();
    if (dataMQ == nullptr) return "Data MQ is null";
    if (sizeof(DataBufferElement) != dataMQ->getQuantumSize()) {
        return "Unexpected Data MQ quantum size: " + std::to_string(dataMQ->getQuantumSize());
    }
    mDataBufferSize = dataMQ->getQuantumCount() * dataMQ->getQuantumSize();
    mDataBuffer.reset(new (std::nothrow) DataBufferElement[mDataBufferSize]);
    if (mDataBuffer == nullptr) {
        return "Failed to allocate data buffer for element count " +
               std::to_string(dataMQ->getQuantumCount()) +
               ", size in bytes: " + std::to_string(mDataBufferSize);
    }
    if (::android::status_t status = mDriver->init(); status != STATUS_OK) {
        return "Failed to initialize the driver: " + std::to_string(status);
    }
    return "";
}

void StreamWorkerCommonLogic::populateReply(StreamDescriptor::Reply* reply,
                                            bool isConnected) const {
    reply->status = STATUS_OK;
    if (isConnected) {
        reply->observable.frames = mContext->getFrameCount();
        reply->observable.timeNs = ::android::uptimeNanos();
        if (auto status = mDriver->refinePosition(&reply->observable); status == ::android::OK) {
            return;
        }
    }
    reply->observable.frames = StreamDescriptor::Position::UNKNOWN;
    reply->observable.timeNs = StreamDescriptor::Position::UNKNOWN;
}

void StreamWorkerCommonLogic::populateReplyWrongState(
        StreamDescriptor::Reply* reply, const StreamDescriptor::Command& command) const {
    LOG(WARNING) << "command '" << toString(command.getTag())
                 << "' can not be handled in the state " << toString(mState);
    reply->status = STATUS_INVALID_OPERATION;
}

const std::string StreamInWorkerLogic::kThreadName = "reader";

StreamInWorkerLogic::Status StreamInWorkerLogic::cycle() {
    // Note: for input streams, draining is driven by the client, thus
    // "empty buffer" condition can only happen while handling the 'burst'
    // command. Thus, unlike for output streams, it does not make sense to
    // delay the 'DRAINING' state here by 'mTransientStateDelayMs'.
    // TODO: Add a delay for transitions of async operations when/if they added.

    StreamDescriptor::Command command{};
    if (!mContext->getCommandMQ()->readBlocking(&command, 1)) {
        LOG(ERROR) << __func__ << ": reading of command from MQ failed";
        mState = StreamDescriptor::State::ERROR;
        return Status::ABORT;
    }
    using Tag = StreamDescriptor::Command::Tag;
    using LogSeverity = ::android::base::LogSeverity;
    const LogSeverity severity =
            command.getTag() == Tag::burst || command.getTag() == Tag::getStatus
                    ? LogSeverity::VERBOSE
                    : LogSeverity::DEBUG;
    LOG(severity) << __func__ << ": received command " << command.toString() << " in "
                  << kThreadName;
    StreamDescriptor::Reply reply{};
    reply.status = STATUS_BAD_VALUE;
    switch (command.getTag()) {
        case Tag::halReservedExit: {
            const int32_t cookie = command.get<Tag::halReservedExit>();
            StreamInWorkerLogic::Status status = Status::CONTINUE;
            if (cookie == (mContext->getInternalCommandCookie() ^ getTid())) {
                mDriver->shutdown();
                setClosed();
                status = Status::EXIT;
            } else {
                LOG(WARNING) << __func__ << ": EXIT command has a bad cookie: " << cookie;
            }
            if (cookie != 0) {  // This is an internal command, no need to reply.
                return status;
            }
            // `cookie == 0` can only occur in the context of a VTS test, need to reply.
            break;
        }
        case Tag::getStatus:
            populateReply(&reply, mIsConnected);
            break;
        case Tag::start:
            if (mState == StreamDescriptor::State::STANDBY ||
                mState == StreamDescriptor::State::DRAINING) {
                if (::android::status_t status = mDriver->start(); status == ::android::OK) {
                    populateReply(&reply, mIsConnected);
                    mState = mState == StreamDescriptor::State::STANDBY
                                     ? StreamDescriptor::State::IDLE
                                     : StreamDescriptor::State::ACTIVE;
                } else {
                    LOG(ERROR) << __func__ << ": start failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }
            } else {
                populateReplyWrongState(&reply, command);
            }
            break;
        case Tag::burst:
            if (const int32_t fmqByteCount = command.get<Tag::burst>(); fmqByteCount >= 0) {
                LOG(VERBOSE) << __func__ << ": '" << toString(command.getTag()) << "' command for "
                             << fmqByteCount << " bytes";
                if (mState == StreamDescriptor::State::IDLE ||
                    mState == StreamDescriptor::State::ACTIVE ||
                    mState == StreamDescriptor::State::PAUSED ||
                    mState == StreamDescriptor::State::DRAINING) {
                    if (!read(fmqByteCount, &reply)) {
                        mState = StreamDescriptor::State::ERROR;
                    }
                    if (mState == StreamDescriptor::State::IDLE ||
                        mState == StreamDescriptor::State::PAUSED) {
                        mState = StreamDescriptor::State::ACTIVE;
                    } else if (mState == StreamDescriptor::State::DRAINING) {
                        // To simplify the reference code, we assume that the read operation
                        // has consumed all the data remaining in the hardware buffer.
                        // In a real implementation, here we would either remain in
                        // the 'DRAINING' state, or transfer to 'STANDBY' depending on the
                        // buffer state.
                        mState = StreamDescriptor::State::STANDBY;
                    }
                } else {
                    populateReplyWrongState(&reply, command);
                }
            } else {
                LOG(WARNING) << __func__ << ": invalid burst byte count: " << fmqByteCount;
            }
            break;
        case Tag::drain:
            if (const auto mode = command.get<Tag::drain>();
                mode == StreamDescriptor::DrainMode::DRAIN_UNSPECIFIED) {
                if (mState == StreamDescriptor::State::ACTIVE) {
                    if (::android::status_t status = mDriver->drain(mode);
                        status == ::android::OK) {
                        populateReply(&reply, mIsConnected);
                        mState = StreamDescriptor::State::DRAINING;
                    } else {
                        LOG(ERROR) << __func__ << ": drain failed: " << status;
                        mState = StreamDescriptor::State::ERROR;
                    }
                } else {
                    populateReplyWrongState(&reply, command);
                }
            } else {
                LOG(WARNING) << __func__ << ": invalid drain mode: " << toString(mode);
            }
            break;
        case Tag::standby:
            if (mState == StreamDescriptor::State::IDLE) {
                populateReply(&reply, mIsConnected);

                LOG(INFO) << __func__ << " Stream(IDLE) platform_in_standby for handle : "
                          << (void*)(mContext->HalUcHandle);
                if (mContext->mIsConfigured || (NULL != mContext->HalUcHandle)) {
                    platform_elite_apis.platform_in_standby(mContext->HalUcHandle);
                    mContext->mIsConfigured = false;
                }

                if (::android::status_t status = mDriver->standby(); status == ::android::OK) {
                    mState = StreamDescriptor::State::STANDBY;
                } else {
                    LOG(ERROR) << __func__ << ": standby failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }
            } else {
                populateReplyWrongState(&reply, command);
            }
            break;
        case Tag::pause:
            if (mState == StreamDescriptor::State::ACTIVE) {


                LOG(INFO) << __func__ << " Stream(PAUSE) platform_in_standby for handle : "
                          << (void*)(mContext->HalUcHandle);
                if (mContext->mIsConfigured || (NULL != mContext->HalUcHandle)) {
                    platform_elite_apis.platform_in_standby(mContext->HalUcHandle);
                    mContext->mIsConfigured = false;
                }

                if (::android::status_t status = mDriver->pause(); status == ::android::OK) {
                    populateReply(&reply, mIsConnected);
                    mState = StreamDescriptor::State::PAUSED;
                } else {
                    LOG(ERROR) << __func__ << ": pause failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }
            } else {
                populateReplyWrongState(&reply, command);
            }
            break;
        case Tag::flush:
            if (mState == StreamDescriptor::State::PAUSED) {
                if (::android::status_t status = mDriver->flush(); status == ::android::OK) {
                    populateReply(&reply, mIsConnected);
                    mState = StreamDescriptor::State::STANDBY;
                } else {
                    LOG(ERROR) << __func__ << ": flush failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }
            } else {
                populateReplyWrongState(&reply, command);
            }
            break;
    }
    reply.state = mState;
    LOG(severity) << __func__ << ": writing reply " << reply.toString();
    if (!mContext->getReplyMQ()->writeBlocking(&reply, 1)) {
        LOG(ERROR) << __func__ << ": writing of reply " << reply.toString() << " to MQ failed";
        mState = StreamDescriptor::State::ERROR;
        return Status::ABORT;
    }
    return Status::CONTINUE;
}

bool StreamInWorkerLogic::read(size_t clientSize, StreamDescriptor::Reply* reply) {
    ATRACE_CALL();
    StreamContext::DataMQ* const dataMQ = mContext->getDataMQ();
    const size_t byteCount = std::min(
            {clientSize, dataMQ->availableToWrite(), mDataBufferSize});

    const bool isConnected = mIsConnected;
    const size_t frameSize = mContext->getFrameSize();
    size_t chunk_size = 0;
    size_t actualFrameCount = 0;
    bool fatal = false;
    int32_t latency = mContext->getNominalLatencyMs();
    if (isConnected) {

        struct pcm_config pcm_config_in;

        for (size_t i = 0; i < byteCount; ++i) mDataBuffer[i] = 0;

        platform_elite_apis.platform_get_param(
            mContext->HalUcHandle, PARAM_ID_IN_PCM_CONFIG, (void*)(&pcm_config_in));
        chunk_size = byteCount/frameSize;

        if (!mContext->mIsConfigured ) {
            platform_elite_apis.platform_start_stream(mContext->HalUcHandle, true);
            LOG(INFO) << __func__ << " platform_start_stream " << (void*)(mContext->HalUcHandle)
                      << " SampleRate = " << mContext->getSampleRate() << " frame_size = "
                      << frameSize << " chunk_size = " << chunk_size;

            mContext->mIsConfigured = true;
            mContext->mIsCapture = true;
            LOG(DEBUG) << __func__ <<" frame_size = " << frameSize << " chunk_size = "
                       << chunk_size << " byteCount = " << byteCount << " period_size = "
                       << pcm_config_in.period_size << " period_count = "
                       << pcm_config_in.period_count;
        }

            
        if((pcm_config_in.period_size > 0) && (pcm_config_in.period_count > 0)
            && (chunk_size > pcm_config_in.period_size)) {
            chunk_size = chunk_size/pcm_config_in.period_size;
            if(chunk_size > (pcm_config_in.period_count/2)) {
                chunk_size = pcm_config_in.period_count/2;
            }
            chunk_size *= pcm_config_in.period_size * frameSize;
        }

        int read_bytes = platform_elite_apis.platform_stream_read(
             mContext->HalUcHandle, mDataBuffer.get(), chunk_size);          

        if(read_bytes >= 0) {
            actualFrameCount = read_bytes/frameSize;
        } else {
            actualFrameCount = 0;
        }
        LOG(VERBOSE) << __func__ << " platform_stream_read " << (void*)(mContext->HalUcHandle)
                     << " req bytes = " << chunk_size << " read_bytes = " << read_bytes
                     << " actualFrameCount " << actualFrameCount;
    } else {
        usleep(3000);  // Simulate blocking transfer delay.
        for (size_t i = 0; i < byteCount; ++i) mDataBuffer[i] = 0;
        actualFrameCount = byteCount / frameSize;
    }
    const size_t actualByteCount = actualFrameCount * frameSize;
    if (bool success = actualByteCount > 0 ? dataMQ->write(&mDataBuffer[0], actualByteCount) : true;
        success) {
        LOG(VERBOSE) << __func__ << ": writing of " << actualByteCount << " bytes into data MQ"
                     << " succeeded; connected? " << isConnected;
        // Frames are provided and counted regardless of connection status.
        reply->fmqByteCount += actualByteCount;
        mContext->advanceFrameCount(actualFrameCount);
        populateReply(reply, isConnected);
    } else {
        LOG(WARNING) << __func__ << ": writing of " << actualByteCount
                     << " bytes of data to MQ failed";
        reply->status = STATUS_NOT_ENOUGH_DATA;
    }
    reply->latencyMs = latency;
    return !fatal;
}

const std::string StreamOutWorkerLogic::kThreadName = "writer";

StreamOutWorkerLogic::Status StreamOutWorkerLogic::cycle() {
    if (mState == StreamDescriptor::State::DRAINING ||
        mState == StreamDescriptor::State::TRANSFERRING) {
        if (auto stateDurationMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - mTransientStateStart);
            stateDurationMs >= mTransientStateDelayMs) {
            std::shared_ptr<IStreamCallback> asyncCallback = mContext->getAsyncCallback();
            if (asyncCallback == nullptr) {
                // In blocking mode, mState can only be DRAINING.
                mState = StreamDescriptor::State::IDLE;
            } else {
                // In a real implementation, the driver should notify the HAL about
                // drain or transfer completion. In the stub, we switch unconditionally.
                if (mState == StreamDescriptor::State::DRAINING) {
                    mState = StreamDescriptor::State::IDLE;
                    ndk::ScopedAStatus status = asyncCallback->onDrainReady();
                    if (!status.isOk()) {
                        LOG(ERROR) << __func__ << ": error from onDrainReady: " << status;
                    }
                } else {
                    mState = StreamDescriptor::State::ACTIVE;
                    ndk::ScopedAStatus status = asyncCallback->onTransferReady();
                    if (!status.isOk()) {
                        LOG(ERROR) << __func__ << ": error from onTransferReady: " << status;
                    }
                }
            }
            if (mTransientStateDelayMs.count() != 0) {
                LOG(DEBUG) << __func__ << ": switched to state " << toString(mState)
                           << " after a timeout";
            }
        }
    }

    StreamDescriptor::Command command{};
    if (!mContext->getCommandMQ()->readBlocking(&command, 1)) {
        LOG(ERROR) << __func__ << ": reading of command from MQ failed";
        mState = StreamDescriptor::State::ERROR;
        return Status::ABORT;
    }
    using Tag = StreamDescriptor::Command::Tag;
    using LogSeverity = ::android::base::LogSeverity;
    const LogSeverity severity =
            command.getTag() == Tag::burst || command.getTag() == Tag::getStatus
                    ? LogSeverity::VERBOSE
                    : LogSeverity::DEBUG;
    LOG(severity) << __func__ << ": received command " << command.toString() << " in "
                  << kThreadName;
    StreamDescriptor::Reply reply{};
    reply.status = STATUS_BAD_VALUE;
    using Tag = StreamDescriptor::Command::Tag;
    switch (command.getTag()) {
        case Tag::halReservedExit: {
            const int32_t cookie = command.get<Tag::halReservedExit>();
            StreamOutWorkerLogic::Status status = Status::CONTINUE;
            if (cookie == (mContext->getInternalCommandCookie() ^ getTid())) {
                mDriver->shutdown();
                setClosed();
                status = Status::EXIT;
            } else {
                LOG(WARNING) << __func__ << ": EXIT command has a bad cookie: " << cookie;
            }
            if (cookie != 0) {  // This is an internal command, no need to reply.
                return status;
            }
            // `cookie == 0` can only occur in the context of a VTS test, need to reply.
            break;
        }
        case Tag::getStatus:
            populateReply(&reply, mIsConnected);
            break;
        case Tag::start: {
            std::optional<StreamDescriptor::State> nextState;
            switch (mState) {
                case StreamDescriptor::State::STANDBY:
                    nextState = StreamDescriptor::State::IDLE;
                    break;
                case StreamDescriptor::State::PAUSED:
                    nextState = StreamDescriptor::State::ACTIVE;
                    break;
                case StreamDescriptor::State::DRAIN_PAUSED:
                    nextState = StreamDescriptor::State::DRAINING;
                    break;
                case StreamDescriptor::State::TRANSFER_PAUSED:
                    nextState = StreamDescriptor::State::TRANSFERRING;
                    break;
                default:
                    populateReplyWrongState(&reply, command);
            }
            if (nextState.has_value()) {
                if (::android::status_t status = mDriver->start(); status == ::android::OK) {
                    populateReply(&reply, mIsConnected);
                    if (*nextState == StreamDescriptor::State::IDLE ||
                        *nextState == StreamDescriptor::State::ACTIVE) {
                        mState = *nextState;
                    } else {
                        switchToTransientState(*nextState);
                    }
                } else {
                    LOG(ERROR) << __func__ << ": start failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }
            }
        } break;
        case Tag::burst:
            if (const int32_t fmqByteCount = command.get<Tag::burst>(); fmqByteCount >= 0) {
                LOG(VERBOSE) << __func__ << ": '" << toString(command.getTag()) << "' command for "
                             << fmqByteCount << " bytes";
                if (mState != StreamDescriptor::State::ERROR &&
                    mState != StreamDescriptor::State::TRANSFERRING &&
                    mState != StreamDescriptor::State::TRANSFER_PAUSED) {
                    if (!write(fmqByteCount, &reply)) {
                        mState = StreamDescriptor::State::ERROR;
                    }
                    std::shared_ptr<IStreamCallback> asyncCallback = mContext->getAsyncCallback();
                    if (mState == StreamDescriptor::State::STANDBY ||
                        mState == StreamDescriptor::State::DRAIN_PAUSED ||
                        mState == StreamDescriptor::State::PAUSED) {
                        if (asyncCallback == nullptr ||
                            mState != StreamDescriptor::State::DRAIN_PAUSED) {
                            mState = StreamDescriptor::State::PAUSED;
                        } else {
                            mState = StreamDescriptor::State::TRANSFER_PAUSED;
                        }
                    } else if (mState == StreamDescriptor::State::IDLE ||
                               mState == StreamDescriptor::State::DRAINING ||
                               mState == StreamDescriptor::State::ACTIVE) {
                        if (asyncCallback == nullptr || reply.fmqByteCount == fmqByteCount) {
                            mState = StreamDescriptor::State::ACTIVE;
                        } else {
                            switchToTransientState(StreamDescriptor::State::TRANSFERRING);
                        }
                    }
                } else {
                    populateReplyWrongState(&reply, command);
                }
            } else {
                LOG(WARNING) << __func__ << ": invalid burst byte count: " << fmqByteCount;
            }
            break;
        case Tag::drain:
            if (const auto mode = command.get<Tag::drain>();
                mode == StreamDescriptor::DrainMode::DRAIN_ALL ||
                mode == StreamDescriptor::DrainMode::DRAIN_EARLY_NOTIFY) {
                if (mState == StreamDescriptor::State::ACTIVE ||
                    mState == StreamDescriptor::State::TRANSFERRING) {
                    if (::android::status_t status = mDriver->drain(mode);
                        status == ::android::OK) {
                        populateReply(&reply, mIsConnected);
                        if (mState == StreamDescriptor::State::ACTIVE &&
                            mContext->getForceSynchronousDrain()) {
                            mState = StreamDescriptor::State::IDLE;
                        } else {
                            switchToTransientState(StreamDescriptor::State::DRAINING);
                        }
                    } else {
                        LOG(ERROR) << __func__ << ": drain failed: " << status;
                        mState = StreamDescriptor::State::ERROR;
                    }
                } else if (mState == StreamDescriptor::State::TRANSFER_PAUSED) {
                    mState = StreamDescriptor::State::DRAIN_PAUSED;
                    populateReply(&reply, mIsConnected);
                } else {
                    populateReplyWrongState(&reply, command);
                }
            } else {
                LOG(WARNING) << __func__ << ": invalid drain mode: " << toString(mode);
            }
            break;
        case Tag::standby:
            if (mState == StreamDescriptor::State::IDLE) {
                populateReply(&reply, mIsConnected);
                if (::android::status_t status = mDriver->standby(); status == ::android::OK) {
                    mState = StreamDescriptor::State::STANDBY;
                } else {
                    LOG(ERROR) << __func__ << ": standby failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }

                LOG(INFO) << __func__ << " platform_out_standby" << (void*)(mContext->HalUcHandle);
                if (mContext->mIsConfigured || (NULL != mContext->HalUcHandle)) {
                    platform_elite_apis.platform_out_standby(mContext->HalUcHandle);
                    mContext->mIsConfigured = false;
                }

            } else {
                populateReplyWrongState(&reply, command);
            }
            break;
        case Tag::pause: {
            std::optional<StreamDescriptor::State> nextState;
            switch (mState) {
                case StreamDescriptor::State::ACTIVE:
                    nextState = StreamDescriptor::State::PAUSED;
                    break;
                case StreamDescriptor::State::DRAINING:
                    nextState = StreamDescriptor::State::DRAIN_PAUSED;
                    break;
                case StreamDescriptor::State::TRANSFERRING:
                    nextState = StreamDescriptor::State::TRANSFER_PAUSED;
                    break;
                default:
                    populateReplyWrongState(&reply, command);
            }

            if(mContext->mIsCapture == false) {
                LOG(INFO) << __func__ << " platform_out_standby for handle = "
                          << (void*)(mContext->HalUcHandle);
                if (mContext->mIsConfigured || (NULL != mContext->HalUcHandle)) {
                    platform_elite_apis.platform_out_standby(mContext->HalUcHandle);
                    mContext->mIsConfigured = false;
                }
            } else {
                LOG(INFO) << __func__ << " platform_in_standby for handle = "
                          << (void*)(mContext->HalUcHandle);
                if (mContext->mIsConfigured || (NULL != mContext->HalUcHandle)) {
                    platform_elite_apis.platform_in_standby(mContext->HalUcHandle);
                    mContext->mIsConfigured = false;
                }
            }

            if (nextState.has_value()) {
                if (::android::status_t status = mDriver->pause(); status == ::android::OK) {
                    populateReply(&reply, mIsConnected);
                    mState = nextState.value();
                } else {
                    LOG(ERROR) << __func__ << ": pause failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }
            }
        } break;
        case Tag::flush:
            if (mState == StreamDescriptor::State::PAUSED ||
                mState == StreamDescriptor::State::DRAIN_PAUSED ||
                mState == StreamDescriptor::State::TRANSFER_PAUSED) {
                if (::android::status_t status = mDriver->flush(); status == ::android::OK) {
                    populateReply(&reply, mIsConnected);
                    mState = StreamDescriptor::State::IDLE;
                } else {
                    LOG(ERROR) << __func__ << ": flush failed: " << status;
                    mState = StreamDescriptor::State::ERROR;
                }
            } else {
                populateReplyWrongState(&reply, command);
            }
            break;
    }
    reply.state = mState;
    LOG(severity) << __func__ << ": writing reply " << reply.toString();
    if (!mContext->getReplyMQ()->writeBlocking(&reply, 1)) {
        LOG(ERROR) << __func__ << ": writing of reply " << reply.toString() << " to MQ failed";
        mState = StreamDescriptor::State::ERROR;
        return Status::ABORT;
    }
    return Status::CONTINUE;
}

bool StreamOutWorkerLogic::write(size_t clientSize, StreamDescriptor::Reply* reply) {
    ATRACE_CALL();
    StreamContext::DataMQ* const dataMQ = mContext->getDataMQ();
    const size_t readByteCount = dataMQ->availableToRead();
    const size_t frameSize = mContext->getFrameSize();
    bool fatal = false;
    int32_t latency = mContext->getNominalLatencyMs();
    if (readByteCount > 0 ? dataMQ->read(&mDataBuffer[0], readByteCount) : true) {
        const bool isConnected = mIsConnected;
        LOG(VERBOSE) << __func__ << ": reading of " << readByteCount << " bytes from data MQ"
                     << " succeeded; connected? " << isConnected;
        // Amount of data that the HAL module is going to actually use.
        size_t byteCount = std::min({clientSize, readByteCount, mDataBufferSize});
        if (byteCount >= frameSize && mContext->getForceTransientBurst()) {
            // In order to prevent the state machine from going to ACTIVE state,
            // simulate partial write.
            byteCount -= frameSize;
        }
        size_t actualFrameCount = 0;
        if (isConnected) {
            {
                if (!mContext->mIsConfigured) {
                    LOG(INFO) << __func__ << " platform_start_stream for handle "
                              << (void*)(mContext->HalUcHandle);
                    platform_elite_apis.platform_start_stream(mContext->HalUcHandle, false);
                    mContext->mIsConfigured = true;
                    mContext->mIsCapture = false;
                }

                platform_elite_apis.platform_stream_write(mContext->HalUcHandle,
                                                          mDataBuffer.get(), byteCount / frameSize);
                actualFrameCount = byteCount / frameSize;
            }
            auto streamDataProcessor = mContext->getStreamDataProcessor().lock();
            if (streamDataProcessor != nullptr) {
                streamDataProcessor->process(mDataBuffer.get(), actualFrameCount * frameSize);
            }
        } else {
            if (mContext->getAsyncCallback() == nullptr) {
                usleep(3000);  // Simulate blocking transfer delay.
            }
            actualFrameCount = byteCount / frameSize;
        }
        const size_t actualByteCount = actualFrameCount * frameSize;
        // Frames are consumed and counted regardless of the connection status.
        reply->fmqByteCount += actualByteCount;
        mContext->advanceFrameCount(actualFrameCount);
        populateReply(reply, isConnected);
    } else {
        LOG(WARNING) << __func__ << ": reading of " << readByteCount
                     << " bytes of data from MQ failed";
        reply->status = STATUS_NOT_ENOUGH_DATA;
    }
    reply->latencyMs = latency;
    return !fatal;
}

StreamCommonImpl::~StreamCommonImpl() {
    if (!isClosed()) {
        LOG(ERROR) << __func__ << ": stream was not closed prior to destruction, resource leak";
        stopWorker();
        // The worker and the context should clean up by themselves via destructors.
    }
}

ndk::ScopedAStatus StreamCommonImpl::initInstance(
        const std::shared_ptr<StreamCommonInterface>& delegate) {
    mCommon = ndk::SharedRefBase::make<StreamCommonDelegator>(delegate);
    if (!mWorker->start()) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_STATE);
    }
    if (auto flags = getContext().getFlags();
        (flags.getTag() == AudioIoFlags::Tag::input &&
         isBitPositionFlagSet(flags.template get<AudioIoFlags::Tag::input>(),
                              AudioInputFlags::FAST)) ||
        (flags.getTag() == AudioIoFlags::Tag::output &&
         (isBitPositionFlagSet(flags.template get<AudioIoFlags::Tag::output>(),
                               AudioOutputFlags::FAST) ||
          isBitPositionFlagSet(flags.template get<AudioIoFlags::Tag::output>(),
                               AudioOutputFlags::SPATIALIZER)))) {
        // FAST workers should be run with a SCHED_FIFO scheduler, however the host process
        // might be lacking the capability to request it, thus a failure to set is not an error.
        pid_t workerTid = mWorker->getTid();
        if (workerTid > 0) {
            constexpr int32_t kRTPriorityMin = 1;  // SchedulingPolicyService.PRIORITY_MIN (Java).
            constexpr int32_t kRTPriorityMax = 3;  // SchedulingPolicyService.PRIORITY_MAX (Java).
            int priorityBoost = kRTPriorityMax;
            if (flags.getTag() == AudioIoFlags::Tag::output &&
                isBitPositionFlagSet(flags.template get<AudioIoFlags::Tag::output>(),
                                     AudioOutputFlags::SPATIALIZER)) {
                const int32_t sptPrio =
                        property_get_int32("audio.spatializer.priority", kRTPriorityMin);
                if (sptPrio >= kRTPriorityMin && sptPrio <= kRTPriorityMax) {
                    priorityBoost = sptPrio;
                } else {
                    LOG(WARNING) << __func__ << ": invalid spatializer priority: " << sptPrio;
                    return ndk::ScopedAStatus::ok();
                }
            }
            struct sched_param param = {
                    .sched_priority = priorityBoost,
            };
            if (sched_setscheduler(workerTid, SCHED_FIFO | SCHED_RESET_ON_FORK, &param) != 0) {
                PLOG(WARNING) << __func__ << ": failed to set FIFO scheduler and priority";
            }
        } else {
            LOG(WARNING) << __func__ << ": invalid worker tid: " << workerTid;
        }
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus StreamCommonImpl::getStreamCommonCommon(
        std::shared_ptr<IStreamCommon>* _aidl_return) {
    if (!mCommon) {
        LOG(FATAL) << __func__ << ": the common interface was not created";
    }
    *_aidl_return = mCommon.getInstance();
    LOG(DEBUG) << __func__ << ": returning " << _aidl_return->get()->asBinder().get();
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus StreamCommonImpl::updateHwAvSyncId(int32_t in_hwAvSyncId) {
    LOG(DEBUG) << __func__ << ": id " << in_hwAvSyncId;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamCommonImpl::getVendorParameters(
        const std::vector<std::string>& in_ids, std::vector<VendorParameter>* _aidl_return) {
    LOG(DEBUG) << __func__ << ": id count: " << in_ids.size();
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamCommonImpl::setVendorParameters(
        const std::vector<VendorParameter>& in_parameters, bool in_async) {
    LOG(DEBUG) << __func__ << ": parameters count " << in_parameters.size()
               << ", async: " << in_async;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamCommonImpl::addEffect(
        const std::shared_ptr<::aidl::android::hardware::audio::effect::IEffect>& in_effect) {
    if (in_effect == nullptr) {
        LOG(DEBUG) << __func__ << ": null effect";
    } else {
        LOG(DEBUG) << __func__ << ": effect Binder" << in_effect->asBinder().get();
    }
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamCommonImpl::removeEffect(
        const std::shared_ptr<::aidl::android::hardware::audio::effect::IEffect>& in_effect) {
    if (in_effect == nullptr) {
        LOG(DEBUG) << __func__ << ": null effect";
    } else {
        LOG(DEBUG) << __func__ << ": effect Binder" << in_effect->asBinder().get();
    }
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamCommonImpl::close() {
    LOG(DEBUG) << __func__;
    if (!isClosed()) {
        stopWorker();
        LOG(DEBUG) << __func__ << ": joining the worker thread...";
        mWorker->stop();
        LOG(DEBUG) << __func__ << ": worker thread joined";
        onClose(mWorker->setClosed());
        return ndk::ScopedAStatus::ok();
    } else {
        LOG(ERROR) << __func__ << ": stream was already closed";
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_STATE);
    }
}

ndk::ScopedAStatus StreamCommonImpl::prepareToClose() {
    LOG(DEBUG) << __func__;
    if (!isClosed()) {
        return ndk::ScopedAStatus::ok();
    }
    LOG(ERROR) << __func__ << ": stream was closed";
    return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_STATE);
}

void StreamCommonImpl::stopWorker() {
    if (auto commandMQ = mContext.getCommandMQ(); commandMQ != nullptr) {
        LOG(DEBUG) << __func__ << ": asking the worker to exit...";
        auto cmd = StreamDescriptor::Command::make<StreamDescriptor::Command::Tag::halReservedExit>(
                mContext.getInternalCommandCookie() ^ mWorker->getTid());
        // Note: never call 'pause' and 'resume' methods of StreamWorker
        // in the HAL implementation. These methods are to be used by
        // the client side only. Preventing the worker loop from running
        // on the HAL side can cause a deadlock.
        if (!commandMQ->writeBlocking(&cmd, 1)) {
            LOG(ERROR) << __func__ << ": failed to write exit command to the MQ";
        }
        LOG(DEBUG) << __func__ << ": done";
    }
}

ndk::ScopedAStatus StreamCommonImpl::updateMetadataCommon(const Metadata& metadata) {
    LOG(DEBUG) << __func__;
    if (!isClosed()) {
        if (metadata.index() != mMetadata.index()) {
            LOG(FATAL) << __func__ << ": changing metadata variant is not allowed";
        }
        mMetadata = metadata;
        return ndk::ScopedAStatus::ok();
    }
    LOG(ERROR) << __func__ << ": stream was closed";
    return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_STATE);
}

ndk::ScopedAStatus StreamCommonImpl::setConnectedDevices(
        const std::vector<::aidl::android::media::audio::common::AudioDevice>& devices) {
    mWorker->setIsConnected(!devices.empty());
    mConnectedDevices = devices;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus StreamCommonImpl::bluetoothParametersUpdated() {
    LOG(DEBUG) << __func__;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

namespace {
static std::map<AudioDevice, std::string> transformMicrophones(
        const std::vector<MicrophoneInfo>& microphones) {
    std::map<AudioDevice, std::string> result;
    std::transform(microphones.begin(), microphones.end(), std::inserter(result, result.begin()),
                   [](const auto& mic) { return std::make_pair(mic.device, mic.id); });
    return result;
}
}  // namespace

StreamIn::StreamIn(StreamContext&& context, const std::vector<MicrophoneInfo>& microphones)
    : mContextInstance(std::move(context)), mMicrophones(transformMicrophones(microphones)) {
    LOG(DEBUG) << __func__;
}

void StreamIn::defaultOnClose() {
    mContextInstance.reset();
}

ndk::ScopedAStatus StreamIn::getActiveMicrophones(
        std::vector<MicrophoneDynamicInfo>* _aidl_return) {
    std::vector<MicrophoneDynamicInfo> result;
    std::vector<MicrophoneDynamicInfo::ChannelMapping> channelMapping{
            getChannelCount(getContext().getChannelLayout()),
            MicrophoneDynamicInfo::ChannelMapping::DIRECT};
    for (auto it = getConnectedDevices().begin(); it != getConnectedDevices().end(); ++it) {
        if (auto micIt = mMicrophones.find(*it); micIt != mMicrophones.end()) {
            MicrophoneDynamicInfo dynMic;
            dynMic.id = micIt->second;
            dynMic.channelMapping = channelMapping;
            result.push_back(std::move(dynMic));
        }
    }
    *_aidl_return = std::move(result);
    LOG(DEBUG) << __func__ << ": returning " << ::android::internal::ToString(*_aidl_return);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus StreamIn::getMicrophoneDirection(MicrophoneDirection* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamIn::setMicrophoneDirection(MicrophoneDirection in_direction) {
    LOG(DEBUG) << __func__ << ": direction " << toString(in_direction);
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamIn::getMicrophoneFieldDimension(float* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamIn::setMicrophoneFieldDimension(float in_zoom) {
    LOG(DEBUG) << __func__ << ": zoom " << in_zoom;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamIn::getHwGain(std::vector<float>* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamIn::setHwGain(const std::vector<float>& in_channelGains) {
    LOG(DEBUG) << __func__ << ": gains " << ::android::internal::ToString(in_channelGains);
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

StreamInHwGainHelper::StreamInHwGainHelper(const StreamContext* context)
    : mChannelCount(getChannelCount(context->getChannelLayout())), mHwGains(mChannelCount, 0.0f) {}

ndk::ScopedAStatus StreamInHwGainHelper::getHwGainImpl(std::vector<float>* _aidl_return) {
    *_aidl_return = mHwGains;
    LOG(DEBUG) << __func__ << ": returning " << ::android::internal::ToString(*_aidl_return);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus StreamInHwGainHelper::setHwGainImpl(const std::vector<float>& in_channelGains) {
    LOG(DEBUG) << __func__ << ": gains " << ::android::internal::ToString(in_channelGains);
    if (in_channelGains.size() != mChannelCount) {
        LOG(ERROR) << __func__
                   << ": channel count does not match stream channel count: " << mChannelCount;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    for (float gain : in_channelGains) {
        if (gain < StreamIn::HW_GAIN_MIN || gain > StreamIn::HW_GAIN_MAX) {
            LOG(ERROR) << __func__ << ": gain value out of range: " << gain;
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }
    }
    mHwGains = in_channelGains;
    return ndk::ScopedAStatus::ok();
}

StreamOut::StreamOut(StreamContext&& context, const std::optional<AudioOffloadInfo>& offloadInfo)
    : mContextInstance(std::move(context)), mOffloadInfo(offloadInfo) {
    LOG(DEBUG) << __func__;
}

void StreamOut::defaultOnClose() {
    mContextInstance.reset();
}

ndk::ScopedAStatus StreamOut::updateOffloadMetadata(
        const AudioOffloadMetadata& in_offloadMetadata) {
    LOG(DEBUG) << __func__;
    if (isClosed()) {
        LOG(ERROR) << __func__ << ": stream was closed";
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_STATE);
    }
    if (!mOffloadInfo.has_value()) {
        LOG(ERROR) << __func__ << ": not a compressed offload stream";
        return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }
    if (in_offloadMetadata.sampleRate < 0) {
        LOG(ERROR) << __func__ << ": invalid sample rate value: " << in_offloadMetadata.sampleRate;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    if (in_offloadMetadata.averageBitRatePerSecond < 0) {
        LOG(ERROR) << __func__
                   << ": invalid average BPS value: " << in_offloadMetadata.averageBitRatePerSecond;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    if (in_offloadMetadata.delayFrames < 0) {
        LOG(ERROR) << __func__
                   << ": invalid delay frames value: " << in_offloadMetadata.delayFrames;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    if (in_offloadMetadata.paddingFrames < 0) {
        LOG(ERROR) << __func__
                   << ": invalid padding frames value: " << in_offloadMetadata.paddingFrames;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    mOffloadMetadata = in_offloadMetadata;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus StreamOut::getHwVolume(std::vector<float>* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::setHwVolume(const std::vector<float>& in_channelVolumes) {
    LOG(DEBUG) << __func__ << ": gains " << ::android::internal::ToString(in_channelVolumes);
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::getAudioDescriptionMixLevel(float* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::setAudioDescriptionMixLevel(float in_leveldB) {
    LOG(DEBUG) << __func__ << ": description mix level " << in_leveldB;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::getDualMonoMode(AudioDualMonoMode* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::setDualMonoMode(AudioDualMonoMode in_mode) {
    LOG(DEBUG) << __func__ << ": dual mono mode " << toString(in_mode);
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::getRecommendedLatencyModes(
        std::vector<AudioLatencyMode>* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::setLatencyMode(AudioLatencyMode in_mode) {
    LOG(DEBUG) << __func__ << ": latency mode " << toString(in_mode);
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::getPlaybackRateParameters(AudioPlaybackRate* _aidl_return) {
    LOG(DEBUG) << __func__;
    (void)_aidl_return;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::setPlaybackRateParameters(const AudioPlaybackRate& in_playbackRate) {
    LOG(DEBUG) << __func__ << ": " << in_playbackRate.toString();
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

ndk::ScopedAStatus StreamOut::selectPresentation(int32_t in_presentationId, int32_t in_programId) {
    LOG(DEBUG) << __func__ << ": presentationId " << in_presentationId << ", programId "
               << in_programId;
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

StreamOutHwVolumeHelper::StreamOutHwVolumeHelper(const StreamContext* context)
    : mChannelCount(getChannelCount(context->getChannelLayout())),
      mHwVolumes(mChannelCount, 0.0f) {}

ndk::ScopedAStatus StreamOutHwVolumeHelper::getHwVolumeImpl(std::vector<float>* _aidl_return) {
    *_aidl_return = mHwVolumes;
    LOG(DEBUG) << __func__ << ": returning " << ::android::internal::ToString(*_aidl_return);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus StreamOutHwVolumeHelper::setHwVolumeImpl(
        const std::vector<float>& in_channelVolumes) {
    LOG(DEBUG) << __func__ << ": volumes " << ::android::internal::ToString(in_channelVolumes);
    if (in_channelVolumes.size() != mChannelCount) {
        LOG(ERROR) << __func__
                   << ": channel count does not match stream channel count: " << mChannelCount;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    for (float volume : in_channelVolumes) {
        if (volume < StreamOut::HW_VOLUME_MIN || volume > StreamOut::HW_VOLUME_MAX) {
            LOG(ERROR) << __func__ << ": volume value out of range: " << volume;
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }
    }
    mHwVolumes = in_channelVolumes;
    return ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::audio::core
