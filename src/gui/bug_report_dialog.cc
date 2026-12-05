// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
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
#include <QLocalSocket>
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

/* How long quitting waits for vdsd at each step of a trace restore. */
constexpr int kQuitRestoreStepMs = 500;

struct PendingRestore {
  QString socket_path;
  QByteArray request;
};

/*
 * Trace restores vdsd has not answered yet, from a recording that runs or
 * has just ended. Quitting stops the event loop that would send them, so
 * aboutToQuit sends them again. Turning a scope off twice is harmless.
 */
std::map<std::uint64_t, PendingRestore> &pending_restores() {
  static std::map<std::uint64_t, PendingRestore> restores;
  return restores;
}

/* Blocks for at most three steps, once, while the app quits. */
void send_pending_restores_before_quit() {
  for (const auto &[id, restore] : pending_restores()) {
    QLocalSocket socket;
    socket.connectToServer(restore.socket_path);
    if (!socket.waitForConnected(kQuitRestoreStepMs)) {
      continue;
    }
    socket.write(restore.request);
    // vdsd closes the connection once it has answered.
    if (socket.waitForBytesWritten(kQuitRestoreStepMs)) {
      (void)socket.waitForDisconnected(kQuitRestoreStepMs);
    }
  }
  pending_restores().clear();
}

/* The request that turns off what recording turns on, if anything. */
std::optional<QByteArray> restore_request(const TraceScopes &before) {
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
    return std::nullopt;
  }
  return trace_request(off.join(','), false);
}

std::uint64_t add_pending_restore(const QString &socket_path,
                                  const QByteArray &request) {
  static const QMetaObject::Connection quit_hook = QObject::connect(
      QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
      send_pending_restores_before_quit);
  (void)quit_hook;
  static std::uint64_t next_id = 0;
  pending_restores().insert({++next_id, {socket_path, request}});
  return next_id;
}

/*
 * Sends a pending restore without blocking. The request goes through a
 * client of the application, because the dialog may be closing and its
 * client with it.
 */
void send_restore(std::uint64_t id, const std::function<void()> &restored) {
  const auto pending = pending_restores().find(id);
  if (pending == pending_restores().end()) {
    return;
  }
  auto *client = new ControlClient(pending->second.socket_path,
                                   QCoreApplication::instance());
  const auto finish = [client, id, restored] {
    pending_restores().erase(id);
    client->deleteLater();
    restored();
  };
  client->send(
      pending->second.request, [finish](const QByteArray &) { finish(); },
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
        if (const auto request = restore_request(parse_trace_reply(reply))) {
          restore_id_ = add_pending_restore(socket_path_, *request);
        }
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
  if (restore_id_) {
    send_restore(*restore_id_, trace_restored_);
    restore_id_.reset();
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
