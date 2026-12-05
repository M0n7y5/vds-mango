// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>

#include "vds_check.hh"

#include <string>

#include <QString>

#include "bug_report.hh"

namespace vds::test {

namespace {

std::string redacted(const char *text,
                     const vds::gui::RedactionHints &hints = {}) {
  return vds::gui::redact_report(text, hints).toStdString();
}

} // namespace

void test_address_becomes_a_numbered_controller() {
  VDS_CHECK_EQ(redacted("pad AA:BB:CC:DD:EE:01 connected"),
               "pad controller-1 connected");
}

void test_every_form_of_one_address_gets_its_placeholder() {
  VDS_CHECK_EQ(redacted("aa:bb:cc:dd:ee:01 AA-BB-CC-DD-EE-01 aabbccddee01 "
                        "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_01"),
               "controller-1 controller-1 controller-1 "
               "/org/bluez/hci0/dev_controller-1");
}

void test_address_seen_again_keeps_its_first_placeholder() {
  VDS_CHECK_EQ(redacted("AA:BB:CC:DD:EE:01 then AA:BB:CC:DD:EE:02 then "
                        "aa:bb:cc:dd:ee:01"),
               "controller-1 then controller-2 then controller-1");
}

void test_adapter_address_is_numbered_apart_from_controllers() {
  VDS_CHECK_EQ(redacted("pad AA:BB:CC:DD:EE:01 on 00:1A:7D:DA:71:13",
                        {.user = {},
                         .home = {},
                         .host = {},
                         .adapters = {"00:1a:7d:da:71:13"}}),
               "pad controller-1 on adapter-1");
}

void test_serial_in_a_kernel_log_line_matches_its_steam_address() {
  VDS_CHECK_EQ(
      redacted("steam:FXA1234567B89\n"
               "[   12.500000] hid-steam 0003:28DE:1304.0009: Steam Controller "
               "'FXA1234567B89' connected\n"
               "[   12.600000] input: FXA1234567B89 as /devices/virtual"),
      "steam:controller-1\n"
      "[   12.500000] hid-steam 0003:28DE:1304.0009: Steam Controller "
      "'controller-1' connected\n"
      "[   12.600000] input: controller-1 as /devices/virtual");
}

void test_serial_and_address_share_one_numbering() {
  VDS_CHECK_EQ(redacted("steam:FXA1234567B89 aa:bb:cc:dd:ee:01"),
               "steam:controller-1 controller-2");
}

void test_word_after_steam_colon_is_not_taken_for_a_serial() {
  VDS_CHECK_EQ(redacted("hidden steam:yes, rumble yes"),
               "hidden steam:yes, rumble yes");
}

void test_long_word_without_a_digit_is_not_taken_for_a_serial() {
  VDS_CHECK_EQ(redacted("state steam:disconnected, pad disconnected"),
               "state steam:disconnected, pad disconnected");
}

void test_short_word_with_a_digit_is_not_taken_for_a_serial() {
  VDS_CHECK_EQ(redacted("seen on steam:hci0, adapter hci0"),
               "seen on steam:hci0, adapter hci0");
}

void test_home_user_and_host_become_placeholders() {
  VDS_CHECK_EQ(redacted("/home/montys/.config by montys on Cachy-Box",
                        {.user = "montys",
                         .home = "/home/montys",
                         .host = "cachy-box",
                         .adapters = {}}),
               "<home>/.config by <user> on <host>");
}

void test_user_name_inside_a_longer_word_is_kept() {
  VDS_CHECK_EQ(
      redacted("monitor mon",
               {.user = "mon", .home = {}, .host = {}, .adapters = {}}),
      "monitor <user>");
}

void test_unknown_compact_hex_is_kept() {
  VDS_CHECK_EQ(redacted("aa:bb:cc:dd:ee:01 build 1234567890AB"),
               "controller-1 build 1234567890AB");
}

void test_text_without_identities_is_left_as_it_was() {
  const char *text =
      "2026-12-05T14:03:11.123+01:00|daemon|INFO|started socket=/run/x\n"
      "[    3.141592] playstation 0005:054C:0CE6.0007: hidraw at 12:34:56\n"
      "hid_playstation srcversion: 4A1B2C3D4E5F6A7B8C9D0E1F\n"
      "EUI-64 00:1b:44:11:3a:b7:00:01, fe80::1, steam://, 0x6AF5F23B\n";
  VDS_CHECK_EQ(redacted(text), std::string(text));
}

void run_tests() {
  test_address_becomes_a_numbered_controller();
  test_every_form_of_one_address_gets_its_placeholder();
  test_address_seen_again_keeps_its_first_placeholder();
  test_adapter_address_is_numbered_apart_from_controllers();
  test_serial_in_a_kernel_log_line_matches_its_steam_address();
  test_serial_and_address_share_one_numbering();
  test_word_after_steam_colon_is_not_taken_for_a_serial();
  test_long_word_without_a_digit_is_not_taken_for_a_serial();
  test_short_word_with_a_digit_is_not_taken_for_a_serial();
  test_home_user_and_host_become_placeholders();
  test_user_name_inside_a_longer_word_is_kept();
  test_unknown_compact_hex_is_kept();
  test_text_without_identities_is_left_as_it_was();
}

} // namespace vds::test
