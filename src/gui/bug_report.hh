// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>
#pragma once

#include <QString>
#include <QStringList>

namespace vds::gui {

/// What identifies this PC and its user, besides what the text holds.
struct RedactionHints {
  QString user;
  QString home;
  QString host;
  /// Bluetooth adapter addresses, named adapter-N rather than controller-N.
  QStringList adapters;
};

/// Replaces Bluetooth addresses (colon, dash, underscore and compact forms),
/// Steam Controller serials, the home path, the user name and the host name
/// with placeholders. One address or serial keeps one placeholder in every
/// form, numbered in the order the text first names it. A compact form is
/// replaced only when the text or the hints also give the address
/// separated, because twelve hex digits alone may be anything.
QString redact_report(const QString &text, const RedactionHints &hints);

} // namespace vds::gui
