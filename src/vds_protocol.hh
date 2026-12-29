// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Jihong Min <hurryman2212@gmail.com>
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "vds/ds5_protocol.h"

namespace vds {

constexpr std::size_t kBtHapticsReportSize = VDS_BT_HAPTICS_REPORT_SIZE;
constexpr std::size_t kBtInitReportSize = 142;
constexpr std::size_t kBtStateReportSize = VDS_BT_STATE_REPORT_SIZE;
constexpr std::size_t kHapticsSampleSize = VDS_HAPTICS_SAMPLE_SIZE;
constexpr std::size_t kUsbInputReportSize = VDS_USB_INPUT_REPORT_SIZE;
constexpr std::size_t kDsStateSize = 63;
constexpr std::size_t kSpeakerChannels = 2;
constexpr std::size_t kPcmWindowFrames = 512;
constexpr std::size_t kSpeakerOpusFrames = 480;
constexpr std::size_t kSpeakerOpusSize = 200;
constexpr std::size_t kMicOpusFrames = 480;
constexpr std::size_t kMicOpusSize = 71;
constexpr std::size_t kMicUsbChannels = 2;
constexpr std::size_t kMicPcmSize =
    kMicOpusFrames * kMicUsbChannels * sizeof(std::int16_t);

using BtReport = std::array<std::uint8_t, kBtHapticsReportSize>;
using BtInitReport = std::array<std::uint8_t, kBtInitReportSize>;
using BtStateReport = std::array<std::uint8_t, kBtStateReportSize>;
using HapticsChunk = std::array<std::int8_t, kHapticsSampleSize>;
using PcmWindow = std::array<std::int16_t, kPcmWindowFrames * kSpeakerChannels>;
using SpeakerChunk = std::array<std::uint8_t, kSpeakerOpusSize>;
using DsState = std::array<std::uint8_t, kDsStateSize>;
using UsbInputReport = std::array<std::uint8_t, kUsbInputReportSize>;

enum class BtInputPayloadType {
  Unknown,
  Control,
  Audio,
};

struct AudioChunk {
  HapticsChunk haptics;
  SpeakerChunk speaker;
  bool has_signal = false;
  bool has_haptics_signal = false;
};

enum class BatteryStatus {
  Discharging,
  Charging,
  Full,
  VoltageOrTempFault,
  TempError,
  ChargingError,
  Unknown,
};

struct BatteryState {
  /// Battery charge in percent, or empty during a charging fault / unknown state.
  std::optional<unsigned> percent = std::nullopt;
  /// On the cable: charging or full.
  bool charging = false;
  BatteryStatus status = BatteryStatus::Unknown;
};

inline constexpr std::string_view battery_status_name(BatteryStatus status) {
  switch (status) {
  case BatteryStatus::Discharging:
    return "discharging";
  case BatteryStatus::Charging:
    return "charging";
  case BatteryStatus::Full:
    return "full";
  case BatteryStatus::VoltageOrTempFault:
    return "voltage_or_temp_fault";
  case BatteryStatus::TempError:
    return "temp_error";
  case BatteryStatus::ChargingError:
    return "charging_error";
  case BatteryStatus::Unknown:
    return "unknown";
  }
  return "unknown";
}

struct FirmwareInfo {
  /// 0xAABBCCCC for version AA.BB.CCCC. hid-playstation logs it as fw_version.
  std::uint32_t version = 0;
  /// The number Sony's updater shows as four hex digits, such as 0630.
  std::uint16_t update_version = 0;
};

void fill_output_report_checksum(std::span<std::uint8_t> report);
void fill_feature_report_checksum(std::span<std::uint8_t> report);
std::vector<std::uint8_t>
feature_set_packet(std::span<const std::uint8_t> report);
BtInputPayloadType bt_input_payload_type(std::span<const std::uint8_t> packet);
std::optional<std::span<const std::uint8_t, kMicOpusSize>>
bt_mic_opus_payload(std::span<const std::uint8_t> packet);
std::optional<UsbInputReport>
bt_input_to_usb_input(std::span<const std::uint8_t> packet);
/// Decodes charge level and charging/fault state from DualSense status[0].
std::optional<BatteryState> usb_input_battery(const UsbInputReport &report);
/// The feature report hid-playstation reads the firmware version from.
inline constexpr std::uint8_t kFirmwareInfoReportId = 0x20;
/// Empty when the report is not a complete firmware info report.
std::optional<FirmwareInfo>
usb_firmware_info(std::span<const std::uint8_t> feature_report);
std::optional<std::vector<std::uint8_t>>
bt_feature_to_usb_feature_reply(std::span<const std::uint8_t> packet);

class MicAudioDecoder {
public:
  MicAudioDecoder();
  ~MicAudioDecoder();

  MicAudioDecoder(MicAudioDecoder &&) noexcept;
  MicAudioDecoder &operator=(MicAudioDecoder &&) noexcept;

  MicAudioDecoder(const MicAudioDecoder &) = delete;
  MicAudioDecoder &operator=(const MicAudioDecoder &) = delete;

  std::vector<std::uint8_t>
  decode(std::span<const std::uint8_t, kMicOpusSize> payload);

private:
  struct Decoder;

  std::unique_ptr<Decoder> decoder_;
};

class HapticsPacketBuilder {
public:
  /// buffer_length is how much audio the controller queues before it plays
  /// haptics and speaker sound: lower reacts sooner, too low drops audio.
  BtReport
  build_packet(std::span<const std::int8_t, kHapticsSampleSize> haptics,
               std::span<const std::uint8_t, kSpeakerOpusSize> speaker,
               std::span<const std::uint8_t, kDsStateSize> state,
               bool audio_sections_enabled, bool headset_plugged,
               std::uint8_t buffer_length);

private:
  std::uint8_t report_sequence_ = 0;
  std::uint8_t packet_sequence_ = 0;
};

class DsOutputState {
public:
  DsOutputState();

  bool apply_usb_output_report(std::span<const std::uint8_t> report);
  void set_audio_out_stream_active(bool active, bool headset_plugged = false);
  void set_headset_mic_plugged(bool plugged);
  BtStateReport build_bt_mic_state_report(bool active, bool muted);
  BtInitReport build_bt_mic_report(bool active);
  BtInitReport build_bt_init_report();
  BtStateReport build_bt_state_report();
  const DsState &state() const { return state_; }

private:
  void apply_mic_select();
  DsState state_{};
  std::array<std::uint8_t, 3> light_color_{};
  std::uint8_t headphones_volume_ = 0;
  std::uint8_t speaker_volume_ = 0;
  std::uint8_t mic_volume_ = 0;
  std::uint8_t audio_control_ = 0;
  std::uint8_t audio_output_path_ = 0;
  std::uint8_t audio_control2_ = 0;
  std::uint8_t power_save_control_ = 0;
  std::uint8_t light_brightness_ = 0;
  bool emulate_light_brightness_ = false;
  bool headset_mic_plugged_ = false;
  std::uint8_t report_sequence_ = 0;
  std::uint8_t mic_sequence_ = 0;
};

class PcmAudioExtractor {
public:
  explicit PcmAudioExtractor(std::size_t pcm_window_frames = kPcmWindowFrames);
  ~PcmAudioExtractor();

  PcmAudioExtractor(PcmAudioExtractor &&) noexcept;
  PcmAudioExtractor &operator=(PcmAudioExtractor &&) noexcept;

  PcmAudioExtractor(const PcmAudioExtractor &) = delete;
  PcmAudioExtractor &operator=(const PcmAudioExtractor &) = delete;

  std::vector<AudioChunk>
  push_usb_audio(std::span<const std::uint8_t> pcm_bytes);

private:
  struct SpeakerEncoder;

  std::unique_ptr<SpeakerEncoder> speaker_encoder_;
  std::array<std::uint8_t, VDS_AUDIO_CHANNELS * sizeof(std::int16_t)>
      pending_frame_{};
  PcmWindow speaker_pcm_{};
  PcmWindow haptics_pcm_{};
  std::size_t pcm_window_frames_ = kPcmWindowFrames;
  std::size_t pending_frame_pos_ = 0;
  std::size_t pcm_window_frame_pos_ = 0;
  bool chunk_has_signal_ = false;
  bool chunk_has_haptics_signal_ = false;
};

std::vector<std::uint8_t> frame_bytes(std::uint16_t type,
                                      std::span<const std::uint8_t> payload);
std::string frame_type_name(std::uint16_t type);

} // namespace vds
