/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include <android-base/file.h>
#include <android-base/properties.h>
#include <android-base/strings.h>

#include <recovery_ui/device.h>

#include "keyboard_ui.h"
#include "wifi_menu.h"

namespace {

constexpr const char* kWifiItem = "Wi-Fi";

// Adds a Wi-Fi entry at the top of advanced menu
class ExtrasDevice : public Device {
  public:
    explicit ExtrasDevice(KeyboardRecoveryUI* ui) : Device(ui), ui_(ui) {}

    // fastbootd uses Wi-Fi once it is up, waiting for a boot time connection
    void PreFastboot() override {
        using namespace std::chrono_literals;
        for (int i = 0; i < 90; i++) {
            if (android::base::GetProperty("init.svc.recovery_wifi", "") != "running") break;
            std::this_thread::sleep_for(1s);
        }
        std::string ip;
        android::base::ReadFileToString("/tmp/wifi/ip", &ip);
        ip = android::base::Trim(ip);
        if (ip.empty()) return;
        android::base::SetProperty("fastbootd.protocol", "tcp");
        ui_->SetTitle({"Device IP - " + ip});
    }

    const std::vector<std::string>& GetMenuItems() override {
        items_ = Device::GetMenuItems();
        if (IsAdvancedMenu()) {
            items_.insert(items_.begin(), kWifiItem);
        }
        return items_;
    }

    BuiltinAction InvokeMenuItem(size_t menu_position) override {
        if (IsAdvancedMenu()) {
            if (menu_position == 0) {
                RunWifiMenu(this, ui_);
                return NO_ACTION;
            }
            menu_position--;
        }
        return Device::InvokeMenuItem(menu_position);
    }

  private:
    bool IsAdvancedMenu() {
        const auto& headers = Device::GetMenuHeaders();
        return !headers.empty() && headers[0] == "Advanced options";
    }

    KeyboardRecoveryUI* ui_;
    std::vector<std::string> items_;
};

}  // namespace

Device* make_device() {
    auto ui = new KeyboardRecoveryUI;
    return new ExtrasDevice(ui);
}
