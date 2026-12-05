// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>
#pragma once

#include <QString>
#include <QStringList>

namespace vds::gui {

inline const QString kBluetoothInputOffNotice =
    "Bluetooth input is switched off by a setting left over from the "
    "original vds, so a DualSense can pair but cannot connect.";

enum class BluetoothInput { Unknown, On, Off };

/// Whether any argument of bluetoothd (without the program name) disables
/// its input plugin: --noplugin=LIST, --noplugin LIST, -P LIST or -PLIST,
/// where LIST names input or a glob that matches it.
bool bluetooth_input_disabled(const QStringList &arguments);

/// Reads the running bluetoothd's command line from /proc. Unknown while
/// no bluetoothd runs.
BluetoothInput bluetooth_input_state();

} // namespace vds::gui
