// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Jihong Min <hurryman2212@gmail.com>
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "vds_config.hh"
#include "vds_protocol.hh"

namespace vds {

class Logger;

inline constexpr std::uint32_t kTraceInputAudio = 1u << 0;
inline constexpr std::uint32_t kTraceInputControl = 1u << 1;
inline constexpr std::uint32_t kTraceInput =
    kTraceInputAudio | kTraceInputControl;
inline constexpr std::uint32_t kTraceOutput = 1u << 2;
inline constexpr std::uint32_t kTraceAll = kTraceInput | kTraceOutput;

struct VdsdCommonOptions {
  std::string db_path;
  std::string log_path;
  bool help_requested = false;
};

struct VdsdControlControllerStatus {
  std::string address;
  bool connected = false;
  std::string path;
  std::string error;
  /// Live state of a connected controller. No battery level means unknown or a charging fault.
  std::optional<unsigned> battery_percent = std::nullopt;
  bool charging = false;
  std::optional<BatteryStatus> battery_status = std::nullopt;
  bool headset = false;
  bool mic_muted = false;
  /// The version Sony's updater shows as four hex digits, such as 0630.
  std::optional<std::uint16_t> firmware = std::nullopt;
  /// The internal build, 0xAABBCCCC for AA.BB.CCCC.
  std::optional<std::uint32_t> firmware_build = std::nullopt;
  /// A Steam Controller's firmware build time in Unix seconds, listed as the
  /// build date and as the hex time that names Valve's firmware files.
  std::optional<std::uint32_t> steam_firmware = std::nullopt;
  /// A game or app is playing through the controller's sound card.
  bool audio_busy = false;
};

/// What the daemon knows about itself, for the status command.
struct VdsdControlDaemonStatus {
  std::string_view version;
  /// Whether this kernel's hid-playstation ignores Bluetooth audio reports.
  /// Unset until the first controller has connected.
  std::optional<bool> kernel_fix = std::nullopt;
};

struct VdsdControlPortStatus {
  unsigned port = 0;
  std::string path;
  bool occupied = false;
  std::string address;
  std::string device_address;
};

struct VdsdControlPortCandidate {
  unsigned port = 0;
  std::string path;
};

struct VdsdControlPortBinding {
  unsigned port = 0;
  std::string address;
  std::string device_address;
};

VdsdCommonOptions default_vdsd_common_options();
std::string vdsd_usage(std::string_view version, std::string_view build_year,
                       std::string_view platform_options);
void print_vdsd_usage(std::ostream &out, std::string_view version,
                      std::string_view build_year,
                      std::string_view platform_options);
bool parse_vdsd_common_option(int argc, char **argv, int &index,
                              VdsdCommonOptions &options);
std::string trim_command(std::string command);
std::uint32_t parse_trace_scope(std::string_view scope);
std::string trace_scope_name(std::uint32_t scope);
std::string active_trace_name(std::uint32_t trace_flags);
bool trace_enabled(std::uint32_t trace_flags, std::uint32_t target);
std::vector<VdsdControlPortStatus> build_vdsd_control_port_statuses(
    std::span<const VdsdControlPortCandidate> candidates,
    std::span<const VdsdControlPortBinding> bindings);
std::string format_control_error_reply(std::string_view error);
struct TargetQuery {
  /// False leaves out what only bluetoothd knows, so the daemon does not
  /// wait on D-Bus.
  bool bluetooth = true;
  /// Takes Steam Controller Pucks away from other programs for a while: a
  /// controller that Steam holds cannot be listed.
  bool claim_pucks = false;
};
/// Lists the controllers that can be registered.
using ControllerTargetLister =
    std::function<std::vector<ControllerTarget>(const TargetQuery &query)>;

/// The report command's reply carries at most this much report text.
inline constexpr std::size_t kReportMaxBytes = 1024 * 1024;

struct ReportSection {
  std::string title;
  std::string body;
};

/// What vdsd reads for a bug report, outside the control handler.
struct VdsdReport {
  /// Short facts, before the replies the handler adds.
  std::vector<ReportSection> sections;
  /// The large logs, last so the size cap cuts them first.
  std::vector<ReportSection> logs;
  /// The Bluetooth adapters' addresses, which the GUI redacts as adapters
  /// rather than controllers.
  std::vector<std::string> adapters;
};
using ReportCollector = std::function<VdsdReport()>;

/// The report text: each section under a "== title ==" line. Bodies are
/// made valid UTF-8, and a body past max_bytes is cut at a line end with a
/// note saying how much was left out.
std::string assemble_report(std::span<const ReportSection> sections,
                            std::size_t max_bytes);

/// A kernel message as a dmesg line, given its time since boot, when it
/// mentions a driver or bus a controller goes through, else empty.
std::string kernel_report_line(std::uint64_t microseconds,
                               std::string_view message);

/// buzz_address receives the controller a buzz command wants to vibrate.
std::string handle_vdsd_control_command(
    std::string_view request, const std::string &db_path,
    std::span<const VdsdControlControllerStatus> controllers,
    std::span<const VdsdControlPortStatus> ports,
    const ControllerTargetLister &list_targets,
    const ReportCollector &collect_report,
    const VdsdControlDaemonStatus &daemon, std::uint32_t &trace_flags,
    bool &reload_requested, std::string &buzz_address, Logger &logger);

} // namespace vds
