#include "AudioRouteMonitor.h"

#include <TargetConditionals.h>
#import <Foundation/Foundation.h>

#if TARGET_OS_IPHONE
#import <AVFoundation/AVFoundation.h>
#else
#include <CoreAudio/CoreAudio.h>
#include <vector>
#endif

namespace guitar_dsp::app {

using audio::InputKind;
using audio::OutputKind;

#if TARGET_OS_IPHONE

audio::Route readAudioRoute(const juce::String&, const juce::String&, bool inputOpen) {
    audio::Route r;
    @autoreleasepool {
        AVAudioSessionRouteDescription* route = [[AVAudioSession sharedInstance] currentRoute];
        if (AVAudioSessionPortDescription* out = route.outputs.firstObject) {
            NSString* t = out.portType;
            if ([t isEqualToString:AVAudioSessionPortBuiltInSpeaker] || [t isEqualToString:AVAudioSessionPortBuiltInReceiver])
                r.output = OutputKind::BuiltInSpeaker;
            else if ([t isEqualToString:AVAudioSessionPortHDMI] || [t isEqualToString:AVAudioSessionPortAirPlay]
                     || [t isEqualToString:AVAudioSessionPortCarAudio])
                r.output = OutputKind::RoomExternal;
            else if ([t isEqualToString:AVAudioSessionPortHeadphones])
                r.output = OutputKind::Headphones;
            else if ([t isEqualToString:AVAudioSessionPortBluetoothA2DP] || [t isEqualToString:AVAudioSessionPortBluetoothLE]
                     || [t isEqualToString:AVAudioSessionPortBluetoothHFP])
                r.output = OutputKind::Bluetooth;
            else if ([t isEqualToString:AVAudioSessionPortUSBAudio] || [t isEqualToString:AVAudioSessionPortLineOut])
                r.output = OutputKind::Interface;
            r.outputId = juce::String::fromUTF8(out.UID.UTF8String ?: "").toStdString();
        }
        if (inputOpen) {
            if (AVAudioSessionPortDescription* in = route.inputs.firstObject)
                r.input = [in.portType isEqualToString:AVAudioSessionPortBuiltInMic] ? InputKind::BuiltInMic : InputKind::Other;
        }
    }
    return r;
}

#else  // macOS

namespace {

template <typename T>
bool getProp(AudioObjectID obj, AudioObjectPropertySelector sel, AudioObjectPropertyScope scope, T& out) {
    const AudioObjectPropertyAddress a { sel, scope, kAudioObjectPropertyElementMain };
    UInt32 size = sizeof(T);
    return AudioObjectHasProperty(obj, &a) && AudioObjectGetPropertyData(obj, &a, 0, nullptr, &size, &out) == noErr;
}

juce::String stringProp(AudioObjectID obj, AudioObjectPropertySelector sel) {
    CFStringRef s = nullptr;
    if (!getProp(obj, sel, kAudioObjectPropertyScopeGlobal, s) || s == nullptr) return {};
    const juce::String result = juce::String::fromCFString(s);
    CFRelease(s);
    return result;
}

AudioObjectID defaultDevice(bool output) {
    AudioObjectID id = kAudioObjectUnknown;
    getProp(kAudioObjectSystemObject, output ? kAudioHardwarePropertyDefaultOutputDevice
                                             : kAudioHardwarePropertyDefaultInputDevice,
            kAudioObjectPropertyScopeGlobal, id);
    return id;
}

// JUCE lists CoreAudio devices by name; find the one it opened.
AudioObjectID deviceNamed(const juce::String& name, bool output) {
    if (name.isEmpty()) return defaultDevice(output);
    const AudioObjectPropertyAddress a { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal,
                                         kAudioObjectPropertyElementMain };
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &a, 0, nullptr, &size) != noErr) return defaultDevice(output);
    std::vector<AudioObjectID> ids(size / sizeof(AudioObjectID));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, &size, ids.data()) != noErr)
        return defaultDevice(output);
    for (auto id : ids)
        if (stringProp(id, kAudioObjectPropertyName) == name) return id;
    return defaultDevice(output);
}

UInt32 transportOf(AudioObjectID id) {
    UInt32 t = 0;
    getProp(id, kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, t);
    return t;
}

UInt32 dataSourceOf(AudioObjectID id, bool output) {
    UInt32 src = 0;
    getProp(id, kAudioDevicePropertyDataSource, output ? kAudioObjectPropertyScopeOutput : kAudioObjectPropertyScopeInput, src);
    return src;
}

OutputKind classifyOutput(AudioObjectID id) {
    if (id == kAudioObjectUnknown) return OutputKind::Unknown;
    switch (transportOf(id)) {
        case kAudioDeviceTransportTypeBuiltIn: {
            const auto src = dataSourceOf(id, true);
            if (src == 'hdpn') return OutputKind::Headphones;
            if (src == 'ispk') return OutputKind::BuiltInSpeaker;
            // Apple silicon lists headphones as their own built-in device.
            return stringProp(id, kAudioObjectPropertyName).containsIgnoreCase("headphone")
                       ? OutputKind::Headphones : OutputKind::BuiltInSpeaker;
        }
        case kAudioDeviceTransportTypeHDMI:
        case kAudioDeviceTransportTypeDisplayPort:
        case kAudioDeviceTransportTypeAirPlay:
            return OutputKind::RoomExternal;
        case kAudioDeviceTransportTypeBluetooth:
        case kAudioDeviceTransportTypeBluetoothLE:
            return OutputKind::Bluetooth;
        case kAudioDeviceTransportTypeUSB:
        case kAudioDeviceTransportTypeThunderbolt:
        case kAudioDeviceTransportTypeFireWire:
        case kAudioDeviceTransportTypePCI:
        case kAudioDeviceTransportTypeAVB:
        case kAudioDeviceTransportTypeAggregate:
        case kAudioDeviceTransportTypeVirtual:
            return OutputKind::Interface;
        default:
            return OutputKind::Unknown;
    }
}

InputKind classifyInput(AudioObjectID id) {
    if (id == kAudioObjectUnknown) return InputKind::None;
    if (transportOf(id) != kAudioDeviceTransportTypeBuiltIn) return InputKind::Other;
    const auto src = dataSourceOf(id, false);
    if (src == 'imic') return InputKind::BuiltInMic;
    if (src != 0) return InputKind::Other;   // e.g. line in on older Macs
    return stringProp(id, kAudioObjectPropertyName).containsIgnoreCase("microphone") ? InputKind::BuiltInMic
                                                                                     : InputKind::Other;
}

}  // namespace

audio::Route readAudioRoute(const juce::String& outputDeviceName, const juce::String& inputDeviceName, bool inputOpen) {
    audio::Route r;
    const auto out = deviceNamed(outputDeviceName, true);
    r.output = classifyOutput(out);
    if (out != kAudioObjectUnknown)
        r.outputId = (stringProp(out, kAudioDevicePropertyDeviceUID) + "#" + juce::String(dataSourceOf(out, true))).toStdString();
    if (inputOpen) r.input = classifyInput(deviceNamed(inputDeviceName, false));
    return r;
}

#endif

}  // namespace guitar_dsp::app
