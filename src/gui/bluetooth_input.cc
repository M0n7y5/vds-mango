// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>

#include <QByteArray>
#include <QDir>
#include <QFile>

#include "bluetooth_input.hh"

namespace vds::gui {

namespace {

/// GLib's g_pattern_match_simple(), which BlueZ uses: * and ? only.
bool glob_matches(QStringView pattern, QStringView text) {
  if (pattern.isEmpty()) {
    return text.isEmpty();
  }
  if (pattern.front() == '*') {
    return glob_matches(pattern.mid(1), text) ||
           (!text.isEmpty() && glob_matches(pattern, text.mid(1)));
  }
  return !text.isEmpty() &&
         (pattern.front() == '?' || pattern.front() == text.front()) &&
         glob_matches(pattern.mid(1), text.mid(1));
}

bool list_disables_input(const QString &list) {
  for (const QString &item : list.split(',')) {
    if (glob_matches(item, u"input")) {
      return true;
    }
  }
  return false;
}

QByteArray read_all(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

bool bluetooth_input_disabled(const QStringList &arguments) {
  for (qsizetype index = 0; index < arguments.size(); ++index) {
    const QString &argument = arguments[index];
    QString list;
    if (argument.startsWith("--noplugin=")) {
      list = argument.mid(11);
    } else if (argument == "--noplugin" || argument == "-P") {
      if (index + 1 < arguments.size()) {
        list = arguments[++index];
      }
    } else if (argument.startsWith("-P") && !argument.startsWith("--")) {
      list = argument.mid(2);
    }
    if (list_disables_input(list)) {
      return true;
    }
  }
  return false;
}

BluetoothInput bluetooth_input_state() {
  const QDir proc("/proc");
  for (const QString &entry :
       proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    bool numeric = false;
    entry.toUInt(&numeric);
    if (!numeric ||
        read_all(proc.filePath(entry + "/comm")).trimmed() != "bluetoothd") {
      continue;
    }
    const QByteArray cmdline = read_all(proc.filePath(entry + "/cmdline"));
    if (cmdline.isEmpty()) {
      continue;
    }
    QStringList arguments;
    for (const QByteArray &part : cmdline.split('\0')) {
      arguments << QString::fromLocal8Bit(part);
    }
    // The program name, and the empty piece after the final NUL.
    arguments.removeFirst();
    if (!arguments.isEmpty() && arguments.last().isEmpty()) {
      arguments.removeLast();
    }
    return bluetooth_input_disabled(arguments) ? BluetoothInput::Off
                                               : BluetoothInput::On;
  }
  return BluetoothInput::Unknown;
}

} // namespace vds::gui
