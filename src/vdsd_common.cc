// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Jihong Min <hurryman2212@gmail.com>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "jsonl.hh"
#include "vds_log.hh"
#include "vdsd_common.hh"

namespace vds {

VdsdCommonOptions default_vdsd_common_options() {
  return VdsdCommonOptions{
      .db_path = "/var/lib/vds/vdsd.db",
      .log_path = "/var/log/vdsd.log",
      .help_requested = false,
  };
}

std::string vdsd_usage(std::string_view version, std::string_view build_year,
                       std::string_view platform_options) {
  const VdsdCommonOptions defaults = default_vdsd_common_options();
  std::string text = "vdsd (";
  text += version;
  text += "): vDS Mango daemon - Copyright (C) ";
  text += build_year;
  text += " Jihong Min\n"
          "usage:\n"
          "  vdsd [--db-path ";
  text += defaults.db_path;
  text += "] [--log ";
  text += defaults.log_path;
  text += "]";
  if (!platform_options.empty()) {
    text += " ";
    text += platform_options;
  }
  text += "\n";
  text += "requires: root, vhci_hcd loaded (sudo modprobe vhci-hcd), and a "
          "kernel whose\nhid-playstation ignores Bluetooth audio reports\n"
          "SIGHUP reopens the log file\n";
  return text;
}

void print_vdsd_usage(std::ostream &out, std::string_view version,
                      std::string_view build_year,
                      std::string_view platform_options) {
  out << vdsd_usage(version, build_year, platform_options);
}

bool parse_vdsd_common_option(int argc, char **argv, int &index,
                              VdsdCommonOptions &options) {
  const std::string_view arg = argv[index];
  if (arg == "--db-path") {
    if (index + 1 >= argc) {
      throw std::runtime_error("--db-path requires a path");
    }
    options.db_path = argv[++index];
    return true;
  }
  if (arg == "--log") {
    if (index + 1 >= argc) {
      throw std::runtime_error("--log requires a path");
    }
    options.log_path = argv[++index];
    return true;
  }
  if (arg == "--help" || arg == "-h") {
    options.help_requested = true;
    return true;
  }
  return false;
}

std::string trim_command(std::string command) {
  while (!command.empty() &&
         (command.back() == '\n' || command.back() == '\r' ||
          command.back() == ' ' || command.back() == '\t')) {
    command.pop_back();
  }
  return command;
}

std::uint32_t parse_trace_scope(std::string_view scope) {
  std::uint32_t flags = 0;
  while (true) {
    const std::size_t separator = scope.find(',');
    const std::string_view item = scope.substr(0, separator);
    if (item == "input" || item == "all") {
      flags |= kTraceInput;
      if (item == "all") {
        flags |= kTraceOutput;
      }
    } else if (item == "input-audio") {
      flags |= kTraceInputAudio;
    } else if (item == "input-control") {
      flags |= kTraceInputControl;
    } else if (item == "output") {
      flags |= kTraceOutput;
    } else {
      throw std::runtime_error(
          "trace scope must be all, input, input-audio, input-control, output, "
          "or comma-separated scopes");
    }
    if (separator == std::string_view::npos) {
      return flags;
    }
    scope.remove_prefix(separator + 1);
  }
}

std::string trace_scope_name(std::uint32_t scope) {
  if (scope == kTraceAll) {
    return "all";
  }
  if (scope == kTraceInput) {
    return "input";
  }
  if (scope == kTraceInputAudio) {
    return "input-audio";
  }
  if (scope == kTraceInputControl) {
    return "input-control";
  }
  if (scope == kTraceOutput) {
    return "output";
  }
  std::string name;
  if (trace_enabled(scope, kTraceInputAudio)) {
    name += "input-audio";
  }
  if (trace_enabled(scope, kTraceInputControl)) {
    if (!name.empty()) {
      name += ',';
    }
    name += "input-control";
  }
  if (trace_enabled(scope, kTraceOutput)) {
    if (!name.empty()) {
      name += ',';
    }
    name += "output";
  }
  return name.empty() ? "none" : name;
}

std::string format_controller_config(const ControllerConfig &config) {
  std::string text = config.address;
  text += " profile=\"";
  text += controller_profile_name(config.profile);
  text += "\" ports=";
  if (config.ports.empty()) {
    text += "[]";
  } else {
    text += '[';
    text += format_ports(config.ports);
    text += ']';
  }
  return text;
}

std::string active_trace_name(std::uint32_t trace_flags) {
  trace_flags &= kTraceAll;
  if (trace_flags == 0) {
    return "none";
  }
  return trace_scope_name(trace_flags);
}

bool trace_enabled(std::uint32_t trace_flags, std::uint32_t target) {
  return (trace_flags & target) != 0;
}

std::vector<VdsdControlPortStatus> build_vdsd_control_port_statuses(
    std::span<const VdsdControlPortCandidate> candidates,
    std::span<const VdsdControlPortBinding> bindings) {
  std::vector<VdsdControlPortStatus> statuses;
  statuses.reserve(candidates.size());
  for (const auto &candidate : candidates) {
    const auto binding =
        std::find_if(bindings.begin(), bindings.end(), [&](const auto &item) {
          return item.port == candidate.port;
        });
    statuses.push_back(VdsdControlPortStatus{
        .port = candidate.port,
        .path = candidate.path,
        .occupied = binding != bindings.end(),
        .address = binding != bindings.end() ? binding->address : "",
        .device_address =
            binding != bindings.end() ? binding->device_address : "",
    });
  }
  return statuses;
}

std::string format_control_list_reply(
    const ConfigDb &db,
    std::span<const VdsdControlControllerStatus> controllers) {
  const auto runtime_status = [&](std::string_view address) {
    for (const auto &controller : controllers) {
      if (controller.address == address) {
        return &controller;
      }
    }
    return static_cast<const VdsdControlControllerStatus *>(nullptr);
  };

  std::string reply;
  for (const auto &controller : db.controllers) {
    const VdsdControlControllerStatus *status =
        runtime_status(controller.address);
    const bool connected = status && status->connected;
    reply += "{";
    reply += jsonl_string_field("address", controller.address);
    reply += ',';
    reply += jsonl_bool_field("connected", connected);
    reply += ',';
    reply +=
        jsonl_string_field("path", connected && status ? status->path : "");
    reply += ',';
    reply += jsonl_string_field("error", status ? status->error : "");
    reply += ',';
    reply += jsonl_string_field("profile",
                                controller_profile_name(controller.profile));
    reply += ',';
    reply += jsonl_unsigned_array_field("ports", controller.ports);
    reply += ',';
    reply += jsonl_string_field(
        "audio_buffer", std::to_string(controller.audio_buffer_length));
    reply += steam_tuning_fields(controller.steam, false);
    const auto battery = status ? status->battery_percent : std::nullopt;
    reply += ',';
    reply +=
        jsonl_string_field("battery", battery ? std::to_string(*battery) : "");
    reply += ',';
    reply += jsonl_bool_field("charging", status && status->charging);
    reply += ',';
    reply += jsonl_string_field(
        "battery_status",
        status && status->battery_status
            ? battery_status_name(*status->battery_status)
            : std::string_view());
    reply += ',';
    reply += jsonl_bool_field("headset", status && status->headset);
    reply += ',';
    reply += jsonl_bool_field("mic_muted", status && status->mic_muted);
    char firmware[16] = "";
    char firmware_build[16] = "";
    if (status && status->firmware) {
      std::snprintf(firmware, sizeof(firmware), "%04x",
                    static_cast<unsigned>(*status->firmware));
    }
    if (status && status->firmware_build) {
      const std::uint32_t build = *status->firmware_build;
      std::snprintf(firmware_build, sizeof(firmware_build), "%u.%u.%u",
                    build >> 24, (build >> 16) & 0xff, build & 0xffff);
    }
    if (status && status->steam_firmware) {
      /* Steam shows a Valve controller's firmware as its build date. */
      const std::chrono::year_month_day date(
          std::chrono::floor<std::chrono::days>(std::chrono::sys_seconds(
              std::chrono::seconds(*status->steam_firmware))));
      std::snprintf(firmware, sizeof(firmware), "%04d-%02u-%02u",
                    static_cast<int>(date.year()),
                    static_cast<unsigned>(date.month()),
                    static_cast<unsigned>(date.day()));
      std::snprintf(firmware_build, sizeof(firmware_build), "%08X",
                    static_cast<unsigned>(*status->steam_firmware));
    }
    reply += ',';
    reply += jsonl_string_field("firmware", firmware);
    reply += ',';
    reply += jsonl_string_field("firmware_build", firmware_build);
    reply += "}\n";
  }
  return reply;
}

const ControllerTarget *
find_controller_target_by_address(std::span<const ControllerTarget> targets,
                                  std::string_view address) {
  const auto target =
      std::find_if(targets.begin(), targets.end(), [&](const auto &candidate) {
        return candidate.address == address;
      });
  return target == targets.end() ? nullptr : &*target;
}

std::string format_control_target_jsonl(const ControllerTarget &target,
                                        bool registered) {
  std::string line = "{";
  line += jsonl_string_field("address", target.address);
  line += ',';
  line += jsonl_string_field("name", target.name);
  line += ',';
  line += jsonl_bool_field("online", target.online);
  line += ',';
  line += jsonl_bool_field("trusted", target.trusted);
  line += ',';
  line += jsonl_bool_field("registered", registered);
  line += "}\n";
  return line;
}

std::string
format_control_list_targets_reply(const ConfigDb &db,
                                  std::span<const ControllerTarget> targets) {
  std::vector<ControllerTarget> sorted_targets(targets.begin(), targets.end());
  std::sort(sorted_targets.begin(), sorted_targets.end(),
            [](const ControllerTarget &left, const ControllerTarget &right) {
              return left.address < right.address;
            });

  std::string reply;
  for (const auto &target : sorted_targets) {
    reply += format_control_target_jsonl(
        target,
        find_controller_config_by_address(db, target.address) != nullptr);
  }
  return reply;
}

std::vector<std::string>
port_status_paths(std::span<const VdsdControlPortStatus> ports) {
  std::vector<std::string> paths;
  paths.reserve(ports.size());
  for (const auto &port : ports) {
    paths.push_back(port.path);
  }
  return paths;
}

std::string format_control_error_reply(std::string_view error) {
  std::string reply = "{";
  reply += jsonl_bool_field("OK", false);
  reply += ',';
  reply += jsonl_string_field("error", error);
  reply += "}\n";
  return reply;
}

std::string format_control_attach_reply(bool ok, std::string_view error,
                                        const ControllerConfig &config,
                                        bool online, bool trusted) {
  std::string reply = "{";
  reply += jsonl_bool_field("OK", ok);
  reply += ',';
  reply += jsonl_string_field("error", error);
  reply += ',';
  reply += jsonl_string_field("address", config.address);
  reply += ',';
  reply += jsonl_unsigned_array_field("ports", config.ports);
  reply += ',';
  reply +=
      jsonl_string_field("profile", controller_profile_name(config.profile));
  reply += ',';
  reply += jsonl_bool_field("online", online);
  reply += ',';
  reply += jsonl_bool_field("trusted", trusted);
  reply += "}\n";
  return reply;
}

std::string format_control_address_reply(bool ok, std::string_view error,
                                        std::string_view address) {
  std::string reply = "{";
  reply += jsonl_bool_field("OK", ok);
  reply += ',';
  reply += jsonl_string_field("error", error);
  reply += ',';
  reply += jsonl_string_field("address", address);
  reply += "}\n";
  return reply;
}

std::string format_control_trace_reply(bool ok, std::string_view error,
                                       std::uint32_t trace_flags) {
  std::string reply = "{";
  reply += jsonl_bool_field("OK", ok);
  reply += ',';
  reply += jsonl_string_field("error", error);
  reply += ',';
  reply += jsonl_bool_field("trace", (trace_flags & kTraceAll) != 0);
  reply += ",\"scope\":[";
  bool wrote_scope = false;
  if (trace_enabled(trace_flags, kTraceInputAudio)) {
    reply += jsonl_string_value("input-audio");
    wrote_scope = true;
  }
  if (trace_enabled(trace_flags, kTraceInputControl)) {
    if (wrote_scope) {
      reply += ',';
    }
    reply += jsonl_string_value("input-control");
    wrote_scope = true;
  }
  if (trace_enabled(trace_flags, kTraceOutput)) {
    if (wrote_scope) {
      reply += ',';
    }
    reply += jsonl_string_value("output");
  }
  reply += ']';
  reply += "}\n";
  return reply;
}

std::string handle_attach_control_request(
    std::span<const JsonlField> fields, const std::string &db_path,
    std::span<const VdsdControlPortStatus> ports,
    const ControllerTargetLister &list_targets,
    bool &reload_requested, Logger &logger) {
  constexpr std::string_view context = "control request";
  ControllerConfig config{
      .address = {},
      .profile = ControllerProfile::Unspecified,
      .ports = {},
  };
  bool online = false;
  bool trusted = false;
  bool updated = false;
  const bool has_audio_buffer = has_jsonl_field(fields, "audio_buffer");
  try {
    const std::string address = normalize_controller_address(
        require_jsonl_string(fields, "address", context));

    static constexpr std::string_view expected[] = {
        "command",
        "address",
        "profile",
        "ports",
        "audio_buffer",
        "haptics_strength",
        "rumble_strength",
        "pad_click",
    };
    reject_unknown_jsonl_fields(fields, expected, context);

    config.address = address;
    config.profile = parse_controller_profile(
        require_jsonl_string(fields, "profile", context));
    config.ports = require_jsonl_unsigned_array(fields, "ports", context);
    if (has_audio_buffer) {
      config.audio_buffer_length = parse_audio_buffer_length(
          require_jsonl_string(fields, "audio_buffer", context));
    }

    /* A Steam Controller must stay addable while bluetoothd is down. */
    const std::vector<ControllerTarget> targets = list_targets(
        TargetQuery{.bluetooth = !is_steam_address(config.address)});
    const ControllerTarget *target =
        find_controller_target_by_address(targets, config.address);
    if (target == nullptr) {
      const std::string error =
          "address is not paired, not supported, or not attachable. Run "
          "vdsctl list-targets";
      logger.log(vds::LogScope::Control, LogLevel::Warn,
                 "attach rejected " + error);
      config = {};
      return format_control_attach_reply(false, error, config, false, false);
    }
    online = target->online;
    trusted = target->trusted;

    const std::vector<std::string> devices = port_status_paths(ports);
    update_config_db(db_path, [&](ConfigDb &db) {
      const ControllerConfig *existing =
          find_controller_config_by_address(db, config.address);
      updated = existing != nullptr;
      if (existing != nullptr && !has_audio_buffer) {
        config.audio_buffer_length = existing->audio_buffer_length;
      }
      config.steam = read_steam_tuning(
          fields, context,
          existing != nullptr ? existing->steam : SteamTuning{});
      upsert_controller_config(db, config);
      validate_config_assignments(db, devices);
    });
  } catch (const std::exception &error) {
    return format_control_attach_reply(false, error.what(), config, false,
                                       false);
  }

  reload_requested = true;
  logger.log(vds::LogScope::Control, LogLevel::Info,
             (updated ? "updated controller config "
                      : "attached controller config ") +
                 format_controller_config(config));
  return format_control_attach_reply(true, "", config, online, trusted);
}

std::string handle_detach_control_request(std::span<const JsonlField> fields,
                                          const std::string &db_path,
                                          bool &reload_requested,
                                          Logger &logger) {
  constexpr std::string_view context = "control request";
  std::string address;
  bool removed = false;
  try {
    address = normalize_controller_address(
        require_jsonl_string(fields, "address", context));
    const ConfigDb current_db = load_config_db(db_path);
    if (find_controller_config_by_address(current_db, address) == nullptr) {
      address = {};
    }

    static constexpr std::string_view expected[] = {
        "command",
        "address",
    };
    reject_unknown_jsonl_fields(fields, expected, context);

    if (address.empty()) {
      return format_control_address_reply(false, "address is not registered",
                                         address);
    }
    update_config_db(db_path, [&](ConfigDb &db) {
      removed = remove_controller_config(db, address);
    });
  } catch (const std::exception &error) {
    return format_control_address_reply(false, error.what(), address);
  }
  reload_requested = removed;
  logger.log(vds::LogScope::Control, LogLevel::Info,
             std::string(removed ? "detached " : "detach ignored ") + address);

  if (!removed) {
    address = {};
    return format_control_address_reply(false, "address is not registered", "");
  }
  return format_control_address_reply(true, "", address);
}

std::string handle_list_control_request(
    std::span<const JsonlField> fields, const std::string &db_path,
    std::span<const VdsdControlControllerStatus> controllers) {
  constexpr std::string_view context = "control request";
  static constexpr std::string_view expected[] = {
      "command",
  };
  reject_unknown_jsonl_fields(fields, expected, context);
  return format_control_list_reply(load_config_db(db_path), controllers);
}

std::string handle_list_targets_control_request(
    std::span<const JsonlField> fields, const std::string &db_path,
    const ControllerTargetLister &list_targets) {
  constexpr std::string_view context = "control request";
  static constexpr std::string_view expected[] = {
      "command",
      "bluetooth",
      "claim_pucks",
  };
  reject_unknown_jsonl_fields(fields, expected, context);
  const TargetQuery query{
      .bluetooth = !has_jsonl_field(fields, "bluetooth") ||
                   require_jsonl_bool(fields, "bluetooth", context),
      .claim_pucks = has_jsonl_field(fields, "claim_pucks") &&
                     require_jsonl_bool(fields, "claim_pucks", context),
  };
  return format_control_list_targets_reply(load_config_db(db_path),
                                           list_targets(query));
}

std::string handle_trace_control_request(std::span<const JsonlField> fields,
                                         std::uint32_t &trace_flags,
                                         Logger &logger) {
  constexpr std::string_view context = "control request";
  bool enabled = false;
  std::uint32_t scope = 0;
  try {
    static constexpr std::string_view expected[] = {
        "command",
        "mode",
        "scope",
    };
    reject_unknown_jsonl_fields(fields, expected, context);

    const std::string mode = require_jsonl_string(fields, "mode", context);
    if (mode == "status") {
      return format_control_trace_reply(true, "", trace_flags);
    }
    scope = parse_trace_scope(require_jsonl_string(fields, "scope", context));
    if (mode == "on") {
      trace_flags |= scope;
      enabled = true;
    } else if (mode == "off") {
      trace_flags &= ~scope;
    } else {
      throw std::runtime_error("trace mode must be on, off, or status");
    }
  } catch (const std::exception &error) {
    return format_control_trace_reply(false, error.what(), trace_flags);
  }

  logger.log(vds::LogScope::Control, LogLevel::Info,
             "trace " + trace_scope_name(scope) + " " +
                 (enabled ? "enabled" : "disabled") +
                 " active=" + active_trace_name(trace_flags));
  return format_control_trace_reply(true, "", trace_flags);
}

std::string format_control_status_reply(const VdsdControlDaemonStatus &daemon) {
  std::string reply = "{";
  reply += jsonl_bool_field("OK", true);
  reply += ',';
  reply += jsonl_string_field("error", "");
  reply += ',';
  reply += jsonl_string_field("version", daemon.version);
  reply += ',';
  reply += jsonl_string_field("kernel_fix", !daemon.kernel_fix ? "unknown"
                                            : *daemon.kernel_fix ? "yes"
                                                                 : "no");
  reply += "}\n";
  return reply;
}

std::string
handle_status_control_request(std::span<const JsonlField> fields,
                              const VdsdControlDaemonStatus &daemon) {
  constexpr std::string_view context = "control request";
  static constexpr std::string_view expected[] = {"command"};
  reject_unknown_jsonl_fields(fields, expected, context);
  return format_control_status_reply(daemon);
}

/* The length of the UTF-8 sequence text starts with, 0 when invalid. */
std::size_t utf8_sequence_length(std::string_view text) {
  const auto byte = [&](std::size_t i) {
    return static_cast<unsigned char>(text[i]);
  };
  const unsigned char lead = byte(0);
  if (lead < 0x80) {
    return 1;
  }
  const std::size_t length = lead >= 0xC2 && lead <= 0xDF   ? 2
                             : lead >= 0xE0 && lead <= 0xEF ? 3
                             : lead >= 0xF0 && lead <= 0xF4 ? 4
                                                            : 0;
  if (length == 0 || text.size() < length) {
    return 0;
  }
  for (std::size_t i = 1; i < length; ++i) {
    if ((byte(i) & 0xC0) != 0x80) {
      return 0;
    }
  }
  /* Overlong forms, UTF-16 surrogates and code points past U+10FFFF. */
  const unsigned char second = byte(1);
  if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second > 0x9F) ||
      (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second > 0x8F)) {
    return 0;
  }
  return length;
}

/* Qt's JSON parser refuses a whole reply over one invalid byte. */
std::string valid_utf8(std::string_view text) {
  std::string valid;
  valid.reserve(text.size());
  while (!text.empty()) {
    const std::size_t length = utf8_sequence_length(text);
    if (length == 0) {
      valid += '?';
      text.remove_prefix(1);
      continue;
    }
    valid += text.substr(0, length);
    text.remove_prefix(length);
  }
  return valid;
}

std::string handle_report_control_request(
    std::span<const JsonlField> fields, const std::string &db_path,
    std::span<const VdsdControlControllerStatus> controllers,
    const ReportCollector &collect_report,
    const VdsdControlDaemonStatus &daemon, Logger &logger) {
  constexpr std::string_view context = "control request";
  static constexpr std::string_view expected[] = {"command"};
  reject_unknown_jsonl_fields(fields, expected, context);

  VdsdReport collected = collect_report();
  std::vector<ReportSection> sections = std::move(collected.sections);
  std::string list_reply;
  try {
    list_reply =
        format_control_list_reply(load_config_db(db_path), controllers);
    if (list_reply.empty()) {
      list_reply = "no controller registered\n";
    }
  } catch (const std::exception &error) {
    list_reply = std::string("not available: ") + error.what() + "\n";
  }
  sections.push_back({.title = "Reply to list", .body = list_reply});
  sections.push_back({.title = "Reply to status",
                      .body = format_control_status_reply(daemon)});
  for (auto &log : collected.logs) {
    sections.push_back(std::move(log));
  }
  const std::string report = assemble_report(sections, kReportMaxBytes);
  logger.log(vds::LogScope::Control, LogLevel::Info,
             "bug report collected bytes=" + std::to_string(report.size()));

  std::string reply = "{";
  reply += jsonl_bool_field("OK", true);
  reply += ',';
  reply += jsonl_string_field("error", "");
  reply += ',';
  reply += jsonl_string_field("report", report);
  reply += ",\"adapters\":[";
  for (std::size_t i = 0; i < collected.adapters.size(); ++i) {
    if (i > 0) {
      reply += ',';
    }
    reply += jsonl_string_value(collected.adapters[i]);
  }
  reply += "]}\n";
  return reply;
}

std::string handle_buzz_control_request(
    std::span<const JsonlField> fields,
    std::span<const VdsdControlControllerStatus> controllers,
    std::string &buzz_address) {
  constexpr std::string_view context = "control request";
  std::string address;
  try {
    static constexpr std::string_view expected[] = {"command", "address"};
    reject_unknown_jsonl_fields(fields, expected, context);
    address = normalize_controller_address(
        require_jsonl_string(fields, "address", context));
    const auto controller = std::find_if(
        controllers.begin(), controllers.end(),
        [&](const auto &candidate) { return candidate.address == address; });
    if (controller == controllers.end() || !controller->connected) {
      throw std::runtime_error(
          "the controller is not connected. Press the PS button first");
    }
    if (controller->audio_busy) {
      throw std::runtime_error("the controller's audio is in use. Close the "
                               "game or app playing through it first");
    }
  } catch (const std::exception &error) {
    return format_control_address_reply(false, error.what(), address);
  }
  buzz_address = address;
  return format_control_address_reply(true, "", address);
}

std::string assemble_report(std::span<const ReportSection> sections,
                            std::size_t max_bytes) {
  /* Room for every heading and cut note once the bodies used up the rest. */
  constexpr std::size_t kHeadroomBytes = 4096;
  const std::size_t body_budget =
      max_bytes - std::min(max_bytes, kHeadroomBytes);
  std::string report;
  for (const auto &section : sections) {
    report += "== " + section.title + " ==\n";
    std::string body = valid_utf8(section.body);
    if (!body.empty() && !body.ends_with('\n')) {
      body += '\n';
    }
    const std::size_t room = body_budget - std::min(body_budget, report.size());
    if (body.size() > room) {
      const std::size_t line_end =
          room == 0 ? std::string::npos : body.rfind('\n', room - 1);
      const std::size_t kept = line_end == std::string::npos ? 0 : line_end + 1;
      report += body.substr(0, kept);
      report += "[cut: " + std::to_string(body.size() - kept) +
                " more bytes left out to keep the report under " +
                std::to_string(max_bytes / 1024) + " KiB]\n";
    } else {
      report += body;
    }
    report += '\n';
  }
  return report;
}

std::string handle_vdsd_control_command(
    std::string_view request, const std::string &db_path,
    std::span<const VdsdControlControllerStatus> controllers,
    std::span<const VdsdControlPortStatus> ports,
    const ControllerTargetLister &list_targets,
    const ReportCollector &collect_report,
    const VdsdControlDaemonStatus &daemon, std::uint32_t &trace_flags,
    bool &reload_requested, std::string &buzz_address, Logger &logger) {
  try {
    constexpr std::string_view context = "control request";
    const std::vector<JsonlField> fields = parse_jsonl_object(request, context);
    const std::string command =
        require_jsonl_string(fields, "command", context);
    if (command == "attach") {
      return handle_attach_control_request(fields, db_path, ports, list_targets,
                                           reload_requested, logger);
    }
    if (command == "detach") {
      return handle_detach_control_request(fields, db_path, reload_requested,
                                           logger);
    }
    if (command == "list") {
      return handle_list_control_request(fields, db_path, controllers);
    }
    if (command == "list-targets") {
      return handle_list_targets_control_request(fields, db_path, list_targets);
    }
    if (command == "trace") {
      return handle_trace_control_request(fields, trace_flags, logger);
    }
    if (command == "status") {
      return handle_status_control_request(fields, daemon);
    }
    if (command == "buzz") {
      return handle_buzz_control_request(fields, controllers, buzz_address);
    }
    if (command == "report") {
      return handle_report_control_request(fields, db_path, controllers,
                                           collect_report, daemon, logger);
    }

    logger.log(vds::LogScope::Control, LogLevel::Warn,
               "unknown command: " + std::string(command));
    return format_control_error_reply("unknown command: " + command);
  } catch (const std::exception &error) {
    return format_control_error_reply(error.what());
  }
}

std::string kernel_report_line(std::uint64_t microseconds,
                               std::string_view message) {
  std::string lower(message);
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char ch) { return std::tolower(ch); });
  static constexpr std::string_view kWords[] = {
      "playstation", "dualsense", "hid-steam", "hid_steam", "steam controller",
      "054c",        "28de",      "vhci",      "usbip",     "bluetooth",
      "hidp"};
  bool wanted = std::any_of(std::begin(kWords), std::end(kWords),
                            [&](std::string_view word) {
                              return lower.find(word) != std::string::npos;
                            });
  for (std::size_t at = lower.find("hci"); !wanted && at != std::string::npos;
       at = lower.find("hci", at + 1)) {
    wanted = at + 3 < lower.size() && std::isdigit(lower[at + 3]) != 0;
  }
  if (!wanted) {
    return {};
  }
  char time[32];
  std::snprintf(time, sizeof(time), "[%5llu.%06llu] ",
                static_cast<unsigned long long>(microseconds / 1000000),
                static_cast<unsigned long long>(microseconds % 1000000));
  return time + std::string(message) + "\n";
}

} // namespace vds
