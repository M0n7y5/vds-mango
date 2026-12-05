// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>

#include <algorithm>
#include <utility>
#include <vector>

#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include "bug_report.hh"

namespace vds::gui {

namespace {

// Six hex pairs joined by one separator, not part of a longer hex run.
const QString kSeparatedAddress =
    "(?<![0-9A-Fa-f])(?<![0-9A-Fa-f][:_-])[0-9A-Fa-f]{2}(?<sep>[:_-])"
    "[0-9A-Fa-f]{2}(?:\\k<sep>[0-9A-Fa-f]{2}){4}(?![:_-]?[0-9A-Fa-f])";
const QString kCompactAddress =
    "(?<![0-9A-Za-z])[0-9A-Fa-f]{12}(?![0-9A-Za-z])";
// A Steam Controller is registered as steam:<serial>, and hid-steam logs
// "Steam Controller '<serial>' connected". A serial such as FXA1234567B89
// has 8 to 32 letters and digits with at least one digit, so words like
// steam:on are not taken for one and replaced everywhere.
const QString kSerial =
    "(?=[0-9A-Za-z]{0,31}[0-9])[0-9A-Za-z]{8,32}(?![0-9A-Za-z])";
const QString kSteamAddressSerial = "(?i:steam:)(?<serial>" + kSerial + ")";
const QString kKernelSerial = "Steam Controller '(?<serial>" + kSerial + ")'";
const QString kWordStart = "(?<![A-Za-z0-9_-])";
const QString kWordEnd = "(?![A-Za-z0-9_-])";

QString address_key(const QString &address) {
  QString key;
  for (const QChar ch : address) {
    if (ch.isLetterOrNumber()) {
      key += ch.toUpper();
    }
  }
  return key;
}

QString serial_key(const QString &serial) { return "S:" + serial.toUpper(); }

struct Sighting {
  qsizetype position = 0;
  QString key;
};

std::vector<Sighting> sightings(const QString &text, const QString &pattern,
                                const QString &group, bool serial) {
  std::vector<Sighting> found;
  auto matches = QRegularExpression(pattern).globalMatch(text);
  while (matches.hasNext()) {
    const QRegularExpressionMatch match = matches.next();
    const QString value = match.captured(group);
    found.push_back({.position = match.capturedStart(group),
                     .key = serial ? serial_key(value) : address_key(value)});
  }
  return found;
}

QString alternatives(QStringList literals) {
  // Longest first, so a serial that starts another is not matched short.
  std::sort(literals.begin(), literals.end(),
            [](const QString &left, const QString &right) {
              return left.size() > right.size();
            });
  for (QString &literal : literals) {
    literal = QRegularExpression::escape(literal);
  }
  return literals.join('|');
}

} // namespace

QString redact_report(const QString &text, const RedactionHints &hints) {
  QSet<QString> adapter_keys;
  for (const QString &adapter : hints.adapters) {
    adapter_keys.insert(address_key(adapter));
  }

  std::vector<Sighting> found =
      sightings(text, "(?<value>" + kSeparatedAddress + ")", "value", false);
  QSet<QString> address_keys = adapter_keys;
  for (const Sighting &sighting : found) {
    address_keys.insert(sighting.key);
  }
  for (const Sighting &sighting :
       sightings(text, "(?<value>" + kCompactAddress + ")", "value", false)) {
    if (address_keys.contains(sighting.key)) {
      found.push_back(sighting);
    }
  }
  QStringList serials;
  for (const QString &pattern : {kSteamAddressSerial, kKernelSerial}) {
    for (const Sighting &sighting : sightings(text, pattern, "serial", true)) {
      found.push_back(sighting);
      serials << sighting.key.mid(2);
    }
  }
  serials.removeDuplicates();
  std::stable_sort(found.begin(), found.end(),
                   [](const Sighting &left, const Sighting &right) {
                     return left.position < right.position;
                   });

  QHash<QString, QString> placeholders;
  int controllers = 0;
  int adapters = 0;
  for (const Sighting &sighting : found) {
    if (placeholders.contains(sighting.key)) {
      continue;
    }
    placeholders.insert(sighting.key,
                        adapter_keys.contains(sighting.key)
                            ? "adapter-" + QString::number(++adapters)
                            : "controller-" + QString::number(++controllers));
  }

  // One pass over the text, so no placeholder is replaced again.
  QStringList pattern;
  pattern << "(?<address>" + kSeparatedAddress + ")";
  if (!serials.isEmpty()) {
    pattern << "(?<bare>(?<![0-9A-Za-z])(?i:" + alternatives(serials) +
                   ")(?![0-9A-Za-z]))";
  }
  pattern << "(?<compact>" + kCompactAddress + ")";
  if (!hints.home.isEmpty()) {
    pattern << "(?<home>" + QRegularExpression::escape(hints.home) + kWordEnd +
                   ")";
  }
  if (!hints.user.isEmpty()) {
    pattern << "(?<user>" + kWordStart +
                   QRegularExpression::escape(hints.user) + kWordEnd + ")";
  }
  if (!hints.host.isEmpty()) {
    pattern << "(?<host>" + kWordStart +
                   "(?i:" + QRegularExpression::escape(hints.host) + ")" +
                   kWordEnd + ")";
  }

  QString redacted;
  qsizetype copied = 0;
  auto matches = QRegularExpression(pattern.join('|')).globalMatch(text);
  while (matches.hasNext()) {
    const QRegularExpressionMatch match = matches.next();
    QString replacement = match.captured(0);
    if (match.hasCaptured("address") || match.hasCaptured("compact")) {
      replacement =
          placeholders.value(address_key(match.captured(0)), replacement);
    } else if (match.hasCaptured("bare")) {
      replacement = placeholders.value(serial_key(match.captured(0)));
    } else if (match.hasCaptured("home")) {
      replacement = "<home>";
    } else if (match.hasCaptured("user")) {
      replacement = "<user>";
    } else if (match.hasCaptured("host")) {
      replacement = "<host>";
    }
    redacted += text.mid(copied, match.capturedStart() - copied);
    redacted += replacement;
    copied = match.capturedEnd();
  }
  redacted += text.mid(copied);
  return redacted;
}

} // namespace vds::gui
