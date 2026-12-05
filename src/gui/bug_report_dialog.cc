// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>

#include <algorithm>
#include <utility>

#include <pwd.h>
#include <unistd.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSysInfo>
#include <QVBoxLayout>
#include <QtGlobal>

#include "bug_report.hh"
#include "bug_report_dialog.hh"
#include "spacing.hh"

namespace vds::gui {

namespace {

constexpr qint64 kRecordingSeconds = 60;

const QString kIntro =
    "Turn on detailed logging and reproduce the problem (for example press "
    "PS on the controller). Recording stops by itself after one minute.";

QString minutes_and_seconds(qint64 seconds) {
  return QString("%1:%2")
      .arg(seconds / 60)
      .arg(seconds % 60, 2, 10, QChar('0'));
}

/*
 * Turns off what recording turned on. The request goes through a client of
 * the application, because the dialog may be closing and its client with it.
 */
void restore_trace_scopes(const QString &socket_path, const TraceScopes &before,
                          const std::function<void()> &restored) {
  QStringList off;
  if (!before.input_audio) {
    off << "input-audio";
  }
  if (!before.input_control) {
    off << "input-control";
  }
  if (!before.output) {
    off << "output";
  }
  if (off.isEmpty()) {
    restored();
    return;
  }
  auto *client = new ControlClient(socket_path, QCoreApplication::instance());
  const auto finish = [client, restored] {
    client->deleteLater();
    restored();
  };
  client->send(
      trace_request(off.join(','), false),
      [finish](const QByteArray &) { finish(); },
      [finish](const QString &) { finish(); });
}

QString user_name() {
  const passwd *user = ::getpwuid(::getuid());
  return user == nullptr ? qEnvironmentVariable("USER")
                         : QString::fromLocal8Bit(user->pw_name);
}

} // namespace

BugReportDialog::BugReportDialog(const QString &socket_path,
                                 const QString &system_info,
                                 std::function<void()> trace_restored,
                                 QWidget *parent)
    : QDialog(parent), socket_path_(socket_path), system_info_(system_info),
      trace_restored_(std::move(trace_restored)), client_(socket_path) {
  setWindowTitle("Save bug report");

  message_ = new QLabel(kIntro, this);
  message_->setWordWrap(true);
  message_->setMinimumWidth(420);
  start_ = new QPushButton("Start recording", this);
  without_recording_ = new QPushButton("Save without recording", this);
  stop_ = new QPushButton("Stop", this);
  stop_->hide();
  connect(start_, &QPushButton::clicked, this, [this] { start_recording(); });
  connect(without_recording_, &QPushButton::clicked, this,
          [this] { collect("off"); });
  connect(stop_, &QPushButton::clicked, this, [this] { stop_recording(); });
  connect(&ticker_, &QTimer::timeout, this, [this] { show_elapsed(); });

  auto *actions = new QHBoxLayout;
  actions->addWidget(start_);
  actions->addWidget(without_recording_);
  actions->addWidget(stop_);
  actions->addStretch(1);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(kWindowMargin, kWindowMargin, kWindowMargin,
                             kWindowMargin);
  layout->setSpacing(kBlockSpacing);
  layout->addWidget(message_);
  layout->addLayout(actions);
  layout->addWidget(buttons);
}

BugReportDialog::~BugReportDialog() { restore_trace(); }

void BugReportDialog::start_recording() {
  start_->setEnabled(false);
  without_recording_->setEnabled(false);
  message_->setText("Turning on detailed logging...");
  const auto failed = [this](const QString &error) {
    collect("not possible, the service did not answer: " + error);
  };
  client_.send(
      trace_status_request(),
      [this, failed](const QByteArray &reply) {
        trace_before_ = parse_trace_reply(reply);
        client_.send(
            trace_request("all", true),
            [this](const QByteArray &on) {
              (void)parse_trace_reply(on);
              start_->hide();
              without_recording_->hide();
              stop_->show();
              elapsed_.start();
              ticker_.start(1000);
              show_elapsed();
            },
            failed);
      },
      failed);
}

void BugReportDialog::show_elapsed() {
  const qint64 seconds = elapsed_.elapsed() / 1000;
  if (seconds >= kRecordingSeconds) {
    stop_recording();
    return;
  }
  message_->setText("Recording " + minutes_and_seconds(seconds) + " of " +
                    minutes_and_seconds(kRecordingSeconds) +
                    ". Reproduce the problem now, then press Stop.");
}

void BugReportDialog::stop_recording() {
  ticker_.stop();
  stop_->setEnabled(false);
  const qint64 seconds = std::min(elapsed_.elapsed() / 1000, kRecordingSeconds);
  restore_trace();
  collect("all trace scopes on for " + minutes_and_seconds(seconds));
}

void BugReportDialog::restore_trace() {
  if (trace_before_) {
    restore_trace_scopes(socket_path_, *trace_before_, trace_restored_);
    trace_before_.reset();
  }
}

void BugReportDialog::collect(const QString &recording) {
  start_->setEnabled(false);
  without_recording_->setEnabled(false);
  message_->setText("Collecting the report...");
  // Saving opens a dialog, which must not run inside the socket's signal.
  client_.send(
      report_request(),
      [this, recording](const QByteArray &reply) {
        const DaemonReport report = parse_report_reply(reply);
        QTimer::singleShot(0, this, [this, report, recording] {
          save(report.text, report.adapters, recording);
        });
      },
      [this, recording](const QString &error) {
        QTimer::singleShot(0, this, [this, error, recording] {
          save("== vdsd ==\nThe service (vdsd) did not answer: " + error + "\n",
               {}, recording);
        });
      });
}

void BugReportDialog::save(const QString &daemon_part,
                           const QStringList &adapters,
                           const QString &recording) {
  const QDateTime now = QDateTime::currentDateTime();
  const QString text =
      "vDS Mango bug report, created " + now.toString(Qt::ISODate) + "\n" +
      "Detailed logging: " + recording + "\n" +
      "Bluetooth addresses, serial numbers, the user name, the home folder "
      "and the host name are replaced by placeholders.\n\n"
      "== vds-mango ==\n" +
      system_info_ + "\nQt " + qVersion() + "\n\n" + daemon_part;
  const QString redacted =
      redact_report(text, {.user = user_name(),
                           .home = QDir::homePath(),
                           .host = QSysInfo::machineHostName(),
                           .adapters = adapters});

  const QString path = QFileDialog::getSaveFileName(
      this, "Save bug report",
      QDir::home().filePath("vds-mango-report-" +
                            now.toString("yyyyMMdd-HHmm") + ".txt"),
      "Text files (*.txt)");
  if (path.isEmpty()) {
    message_->setText("The report was not saved. " + kIntro);
    start_->show();
    without_recording_->show();
    stop_->hide();
    start_->setEnabled(true);
    without_recording_->setEnabled(true);
    stop_->setEnabled(true);
    return;
  }
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(redacted.toUtf8()) < 0 ||
      !file.commit()) {
    QMessageBox::warning(this, "Save bug report",
                         "Cannot save " + path + ": " + file.errorString());
    message_->setText("The report was not saved.");
    return;
  }
  stop_->hide();
  start_->hide();
  without_recording_->hide();
  message_->setText("Saved to " + path +
                    ". Look through it before you post it: everything but the "
                    "placeholders is as your system reported it.");
}

} // namespace vds::gui
