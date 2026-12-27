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
#include "terminal.h"
#include "wifi_menu.h"

namespace {

// Entries added at top of advanced menu
enum ExtraItem : size_t { kWifi, kTerminal, kExtraItems };
const std::vector<std::string> kExtraLabels = {"Wi-Fi", "Terminal"};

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
            items_.insert(items_.begin(), kExtraLabels.begin(), kExtraLabels.end());
        }
        return items_;
    }

    BuiltinAction InvokeMenuItem(size_t menu_position) override {
        if (IsAdvancedMenu()) {
            switch (menu_position) {
                case kWifi:
                    RunWifiMenu(this, ui_);
                    return NO_ACTION;
                case kTerminal:
                    RunTerminal(ui_);
                    return NO_ACTION;
                default:
                    menu_position -= kExtraItems;
                    break;
            }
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
