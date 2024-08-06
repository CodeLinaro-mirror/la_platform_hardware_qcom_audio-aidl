/*
 * Copyright (c) 2024, Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <pthread.h>

#define ATRACE_TAG ATRACE_TAG_AUDIO
#define LOG_TAG "AHAL_Platform"
#include <Utils.h>
#include <android-base/logging.h>
#include <android/binder_ibinder_platform.h>
#include <cutils/properties.h>
#include <utils/SystemClock.h>
#include <utils/Trace.h>
#include <string>
#include "core-impl/Stream.h"
#include "core-impl/Platform.h"

#include <audio_hw.h>
//#include <auto_audio_hw.h>

#include <media/stagefright/foundation/MediaDefs.h>
extern platform_elite_api_t platform_elite_apis;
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


struct DeviceTypeCompare {
    bool operator()(AudioDeviceType d1, AudioDeviceType d2) const {
        return d1 < d2;
    }
};



std::map<::aidl::android::media::audio::common::AudioDeviceType,audio_devices_t,DeviceTypeCompare>
    deviceMap = {
        {AudioDeviceType::IN_MICROPHONE,AUDIO_DEVICE_IN_BUILTIN_MIC},
        {AudioDeviceType::IN_FM_TUNER,AUDIO_DEVICE_IN_FM_TUNER},
        {AudioDeviceType::IN_ECHO_REFERENCE,AUDIO_DEVICE_IN_ECHO_REFERENCE},
        {AudioDeviceType::IN_SUBMIX,AUDIO_DEVICE_NONE },
        {AudioDeviceType::IN_BUS,AUDIO_DEVICE_IN_BUS},
        {AudioDeviceType::OUT_SPEAKER,AUDIO_DEVICE_OUT_SPEAKER},
        {AudioDeviceType::OUT_DEVICE,AUDIO_DEVICE_OUT_BUS}

};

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
        {AUDIO_FORMAT_MP3,
         make_AudioFormatDescription(android::MEDIA_MIMETYPE_AUDIO_MPEG)}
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

    // Index masks
        {AUDIO_CHANNEL_INDEX_MASK_1,
    AudioChannelLayout::make<AudioChannelLayout::Tag::indexMask>(
        AudioChannelLayout::INDEX_MASK_1)},
        {AUDIO_CHANNEL_INDEX_MASK_2,
    AudioChannelLayout::make<AudioChannelLayout::Tag::indexMask>(
        AudioChannelLayout::INDEX_MASK_2)},
        {AUDIO_CHANNEL_INDEX_MASK_3,
    AudioChannelLayout::make<AudioChannelLayout::Tag::indexMask>(
        AudioChannelLayout::INDEX_MASK_3)},
        {AUDIO_CHANNEL_INDEX_MASK_4,
    AudioChannelLayout::make<AudioChannelLayout::Tag::indexMask>(
        AudioChannelLayout::INDEX_MASK_4)}
    }};
    return pairs;
}

using AidlToHalAudioFormatMap =
    std::map<::aidl::android::media::audio::common::AudioFormatDescription,audio_format_t>;
using AidlToHalChannelLayoutMap =
    std::map<::aidl::android::media::audio::common::AudioChannelLayout,audio_channel_mask_t>;
using AidlToHalInpSourceMap =
    std::map<::aidl::android::media::audio::common::AudioSource,audio_source_t>;

AidlToHalAudioFormatMap mAidlToHalAudioFormatMap =
    make_ReverseMap<audio_format_t, AudioFormatDescription>(getFormatPairsElite());
AidlToHalChannelLayoutMap mAidlToHalInChannelLayoutMap =
    make_ReverseMap<audio_channel_mask_t, AudioChannelLayout>(getInChLayoutPairs());
AidlToHalChannelLayoutMap mAidlToHalOutChannelLayoutMap =
    make_ReverseMap<audio_channel_mask_t, AudioChannelLayout>(getOutChLayoutPairs());
AidlToHalInpSourceMap mAidlToHalInpSourceMap =
    make_ReverseMap<audio_source_t, AudioSource>(getInSourcepairs());


void Platform::initializeMaps() {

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

Platform::Platform(){
    LOG(INFO) << __func__ << " Platform constructor "<<this;
    this->initializeMaps();
}
Platform::~Platform(){
    LOG(INFO) << __func__ << " Platform destructor";
}



audio_channel_mask_t Platform::getHalOutChannelLayout(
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

audio_format_t Platform::getHalFormatId(
    const ::aidl::android::media::audio::common::AudioFormatDescription&
        formatDescription) const {

    LOG(INFO) << __func__
          << "Entered with format " <<  formatDescription.toString();

    LOG(INFO) << __func__ << "formats: Aidl to HAL ";
    for (const auto& [key, value] : mAidlToHalAudioFormatMap) {
        LOG(INFO) << "Key : " << key.toString() << " => "
            << " Hal Format :0x" << std::hex << value << std::endl;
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

audio_output_flags_t Platform::opflagconverter(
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
        else if (outFlags == (NoirqPlaybackFlags|DirectPlaybackFlags))
        {
            return static_cast<audio_output_flags_t>(
                static_cast<int>(AUDIO_OUTPUT_FLAG_MMAP_NOIRQ)|
                static_cast<int>(AUDIO_OUTPUT_FLAG_DIRECT));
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

audio_input_flags_t Platform::inpflagconverter(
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
        else if (inFlags == (FastInputFlags|RawInputFlags))
        {
            return static_cast<audio_input_flags_t>(
                static_cast<int>(AUDIO_INPUT_FLAG_FAST)|
                static_cast<int>(AUDIO_INPUT_FLAG_RAW));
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


audio_channel_mask_t Platform::getHalInChannelLayout(
    const ::aidl::android::media::audio::common::AudioChannelLayout&
        aidlChannelLayout) const {
    auto element = mAidlToHalInChannelLayoutMap.find(aidlChannelLayout);
    if (element == mAidlToHalInChannelLayoutMap.cend()) {
        LOG(ERROR) << __func__
                   << " failed to find corressponding hal channel layout for " << " : "
                   << AUDIO_CHANNEL_IN_MONO <<  " : "
                   << AudioChannelLayout::LAYOUT_MONO << " :: "
                   << AUDIO_CHANNEL_IN_STEREO <<  " : "
                   << AudioChannelLayout::LAYOUT_STEREO << " :: "
                   << AUDIO_CHANNEL_IN_TRI << AudioChannelLayout::LAYOUT_TRI
                   << " :: " << " : " << AUDIO_CHANNEL_IN_5POINT1 << " "
                   << aidlChannelLayout.toString() << " index = " << element->second;
        // no format found hence return DEFAULT;
        return AUDIO_CHANNEL_IN_STEREO;
    }
    else
    {
        LOG(INFO) << __func__
              << " Found the ChannelLayout id " <<element->second << " for "
              << aidlChannelLayout.toString();
    }
    return element->second;
}

audio_source_t Platform::getHalInputSourceId(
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


void Platform::getUsecaseCapture(
    const ::aidl::android::media::audio::common::AudioPortConfig& mixPortConfig,
    const std::vector<::aidl::android::media::audio::common::AudioDevice>& audioDevice,
    const Metadata& metadata,
    void **HalUcHandle) {
    auto &sinkMetadata = get<aidl::android::hardware::audio::common::SinkMetadata>(metadata);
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
        std::string devicAddress = audioDevice[0].address.get<AudioDeviceAddress::Tag::id>();
        bool isBusType = (std::string::npos != devicAddress.find("BUS")) ? true : false;

        LOG (INFO) << __func__ <<" AudioDeviceAddress = " << devicAddress;
        LOG (INFO) << __func__ <<" Type is: "<< audioDevice[0].type.toString().c_str();

        if (isBusType)
        {
            // LOG (INFO) << __func__ << " Address = "
            //     << audioDevice[0].address.get<AudioDeviceAddress::Tag::id>();
            platform_stream_t platform_stream;
            platform_stream.sample_rate = mixPortConfig.sampleRate.value().value;
            const auto halFormat = getHalFormatId(mixPortConfig.format.value());
            platform_stream.format = halFormat;
            platform_stream.bus_address =
                audioDevice[0].address.get<AudioDeviceAddress::Tag::id>().c_str();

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
                platform_stream.channel_mask = getHalInChannelLayout(
                    mixPortConfig.channelMask.value());
                platform_stream.device_type = deviceMap[audioDevice[0].type.type];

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
            platform_stream_t platform_stream;
            platform_stream.sample_rate = mixPortConfig.sampleRate.value().value;
            const auto halFormat = getHalFormatId(mixPortConfig.format.value());
            platform_stream.format = halFormat;
            //TODO check if bus_address can be same as type
            platform_stream.bus_address = std::to_string(int32_t(audioDevice[0].type.type)).c_str();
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
                platform_stream.device_type = deviceMap[audioDevice[0].type.type];
            //tag = AudioUsecase::Tag::PCM_RECORD;
            }
            LOG(INFO) << __func__ << " Stream open request got with : "
                << "SR = " << platform_stream.sample_rate << " "
                << "CM = " << platform_stream.channel_mask << " "
                << "FMT = " << platform_stream.format << " "
                << "in Flags = " << platform_stream.in_flags << " "
                << "Type = " << platform_stream.type;
            tag = mapTaginPlatform(platform_elite_apis.platform_get_usecase(
                    platform_stream, &uc_handle, 1, int32_t(AudioDeviceType::IN_MICROPHONE)));
            //tag = Usecase::PCM_RECORD;
            LOG(INFO) << __func__ << " stream_handle " << uc_handle;
            //*(uc_handle)->stream_type = int32_t(AudioDeviceType::IN_MICROPHONE);
        }
         *HalUcHandle = uc_handle;

    }
    else if (audioDevice.size() == 0) {
        LOG(ERROR) << __func__ << " No devices found";
    }
    else {
        LOG(ERROR) << __func__ << " Multiple devices found";
    }
}

Usecase Platform::mapTaginPlatform(int legacy_uc_id){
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

Platform& Platform::getInstance() {
    static const auto kPlatform = []() {
         std::unique_ptr<Platform> platform{new Platform()};
        return std::move(platform);
    }();
    return *(kPlatform.get());
}



void Platform::getUsecaseRender(
    const ::aidl::android::media::audio::common::AudioPortConfig& mixPortConfig,
    const std::vector<::aidl::android::media::audio::common::AudioDevice>& audioDevice,
    void **HalUcHandle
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
            *HalUcHandle = uc_handle;
            LOG(INFO) << __func__ << " stream_handle " << uc_handle
                << " Kept at ptr " << &uc_handle;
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

