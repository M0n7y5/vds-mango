// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>
#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include <QDialog>
#include <QElapsedTimer>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "control_client.hh"
#include "control_protocol.hh"

class QLabel;
class QPushButton;

namespace vds::gui {

/// Records a trace while the user reproduces a problem, then saves what vdsd
/// collected and what the app knows as one redacted text file.
class BugReportDialog : public QDialog {
public:
  /// trace_restored runs when vdsd answers the restore of what recording
  /// turned on, even when this dialog is gone by then.
  BugReportDialog(const QString &socket_path, const QString &system_info,
                  std::function<void()> trace_restored, QWidget *parent);
  ~BugReportDialog() override;

private:
  void start_recording();
  void show_elapsed();
  void stop_recording();
  void restore_trace();
  void collect(const QString &recording);
  void save(const QString &daemon_part, const QStringList &adapters,
            const QString &recording);

  QString socket_path_;
  QString system_info_;
  std::function<void()> trace_restored_;
  // Its own client, so no reply arrives after the dialog is gone.
  ControlClient client_;
  QLabel *message_ = nullptr;
  QPushButton *start_ = nullptr;
  QPushButton *without_recording_ = nullptr;
  QPushButton *stop_ = nullptr;
  QTimer ticker_;
  QElapsedTimer elapsed_;
  /// The pending restore of what recording turned on, until it is sent.
  std::optional<std::uint64_t> restore_id_;
};

} // namespace vds::gui
