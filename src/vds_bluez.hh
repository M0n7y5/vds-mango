// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Jihong Min <hurryman2212@gmail.com>
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "vds_config.hh"

namespace vds {

std::optional<std::string> bluez_device_modalias(const std::string &address);
std::vector<ControllerTarget> list_bluez_controller_targets();
bool disconnect_bluez_device(const std::string &address);

struct BluezAdapterState {
  std::string address;
  bool powered = false;
};

struct BluezDeviceState {
  std::string address;
  std::string name;
  bool paired = false;
  bool bonded = false;
  bool trusted = false;
  bool connected = false;
};

struct BluezState {
  std::vector<BluezAdapterState> adapters;
  /// Every device bluetoothd knows whose modalias is a supported controller.
  std::vector<BluezDeviceState> controllers;
};

BluezState read_bluez_state();

} // namespace vds
