// SPDX-License-Identifier: MIT
// Copyright (C) 2026 M0n7y5 <17201053+M0n7y5@users.noreply.github.com>

#include "vds_check.hh"

#include <string>

#include "vdsd_common.hh"

namespace vds::test {

void test_capital_bluetooth_line_is_kept_with_its_boot_time() {
  VDS_CHECK_EQ(vds::kernel_report_line(10463160, "Bluetooth: Core ver 2.22"),
               std::string("[   10.463160] Bluetooth: Core ver 2.22\n"));
}

void test_vhci_hcd_line_is_kept() {
  VDS_CHECK_EQ(vds::kernel_report_line(
                   8920849, "vhci_hcd vhci_hcd.0: USB/IP Virtual Host "
                            "Controller"),
               std::string("[    8.920849] vhci_hcd vhci_hcd.0: USB/IP "
                           "Virtual Host Controller\n"));
}

void test_adapter_name_without_the_word_bluetooth_is_kept() {
  VDS_CHECK_EQ(vds::kernel_report_line(24627437748, "hci0: urb failed"),
               std::string("[24627.437748] hci0: urb failed\n"));
}

void test_unrelated_line_is_left_out() {
  VDS_CHECK_EQ(vds::kernel_report_line(
                   24627437790,
                   "docker0: port 1(vethca618e0) entered disabled state"),
               std::string());
}

void test_hci_without_a_digit_is_left_out() {
  VDS_CHECK_EQ(vds::kernel_report_line(5, "xhci_hcd 0000:0e:00.0: xHCI Host "
                                          "Controller"),
               std::string());
}

void run_tests() {
  test_capital_bluetooth_line_is_kept_with_its_boot_time();
  test_vhci_hcd_line_is_kept();
  test_adapter_name_without_the_word_bluetooth_is_kept();
  test_unrelated_line_is_left_out();
  test_hci_without_a_digit_is_left_out();
}

} // namespace vds::test
