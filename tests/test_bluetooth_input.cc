// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>

#include "vds_check.hh"

#include <QStringList>

#include "bluetooth_input.hh"

namespace vds::test {

namespace {

using vds::gui::bluetooth_input_disabled;

void test_no_arguments_leave_input_on() {
  VDS_CHECK_EQ(bluetooth_input_disabled({}), false);
}

void test_unrelated_arguments_leave_input_on() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"-d", "--experimental"}), false);
}

void test_noplugin_input_disables_it() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin=input"}), true);
}

void test_noplugin_with_other_plugins_only_leaves_input_on() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin=sap,avrcp"}), false);
}

void test_input_inside_a_list_disables_it() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin=sap,input,avrcp"}), true);
}

void test_a_longer_name_is_not_input() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin=inputs"}), false);
}

void test_noplugin_with_a_separate_value_disables_it() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin", "input"}), true);
}

void test_short_option_with_a_separate_value_disables_it() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"-P", "input"}), true);
}

void test_short_option_with_an_attached_value_disables_it() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"-Pinput"}), true);
}

void test_short_option_without_a_value_leaves_input_on() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"-P"}), false);
}

void test_star_matches_input() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin=*"}), true);
}

void test_prefix_glob_matches_input() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin=in*"}), true);
}

void test_question_mark_glob_matches_input() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"-Pi?put"}), true);
}

void test_glob_that_misses_input_leaves_it_on() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin=a*"}), false);
}

void test_empty_list_leaves_input_on() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"--noplugin="}), false);
}

void test_input_as_a_plain_argument_is_not_a_plugin_list() {
  VDS_CHECK_EQ(bluetooth_input_disabled({"-d", "input"}), false);
}

} // namespace

void run_tests() {
  test_no_arguments_leave_input_on();
  test_unrelated_arguments_leave_input_on();
  test_noplugin_input_disables_it();
  test_noplugin_with_other_plugins_only_leaves_input_on();
  test_input_inside_a_list_disables_it();
  test_a_longer_name_is_not_input();
  test_noplugin_with_a_separate_value_disables_it();
  test_short_option_with_a_separate_value_disables_it();
  test_short_option_with_an_attached_value_disables_it();
  test_short_option_without_a_value_leaves_input_on();
  test_star_matches_input();
  test_prefix_glob_matches_input();
  test_question_mark_glob_matches_input();
  test_glob_that_misses_input_leaves_it_on();
  test_empty_list_leaves_input_on();
  test_input_as_a_plain_argument_is_not_a_plugin_list();
}

} // namespace vds::test
