/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "wifi_menu.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>
#include <private/android_filesystem_config.h>

using android::base::GetProperty;
using android::base::SetProperty;
using android::base::StringPrintf;
using namespace std::chrono_literals;

namespace {

constexpr const char* kSocketDir = "/tmp/wifi/sockets";
constexpr const char* kCtrlSocket = "/tmp/wifi/sockets/wlan0";
constexpr const char* kLog = "/tmp/recovery-wifi.log";
constexpr const char* kAddress = "/tmp/wifi/ip";

class WpaCtrl {
  public:
    ~WpaCtrl() {
        if (!local_.empty()) unlink(local_.c_str());
    }

    bool Open() {
        fd_.reset(socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0));
        if (fd_ < 0) return false;

        // wpa_supplicant runs as wi-fi and replies to this socket
        local_ = StringPrintf("%s/recovery-%d", kSocketDir, getpid());
        unlink(local_.c_str());
        sockaddr_un addr = {.sun_family = AF_UNIX};
        strlcpy(addr.sun_path, local_.c_str(), sizeof(addr.sun_path));
        if (bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) return false;
        chown(local_.c_str(), AID_WIFI, AID_WIFI);

        strlcpy(addr.sun_path, kCtrlSocket, sizeof(addr.sun_path));
        return connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
    }

    std::string Request(const std::string& cmd) {
        if (send(fd_, cmd.data(), cmd.size(), 0) < 0) return "";

        auto deadline = std::chrono::steady_clock::now() + 10s;
        std::vector<char> buf(64 * 1024);
        while (std::chrono::steady_clock::now() < deadline) {
            pollfd pfd = {.fd = fd_.get(), .events = POLLIN};
            if (poll(&pfd, 1, 1000) <= 0) continue;
            ssize_t n = recv(fd_, buf.data(), buf.size() - 1, 0);
            if (n <= 0) return "";
            // Unsolicited event
            if (buf[0] == '<') continue;
            return std::string(buf.data(), n);
        }
        return "";
    }

    bool Set(const std::string& id, const std::string& name, const std::string& value) {
        return Request("SET_NETWORK " + id + " " + name + " " + value) == "OK\n";
    }

  private:
    android::base::unique_fd fd_;
    std::string local_;
};

struct Network {
    std::string ssid;  // escaped
    int signal;
    bool psk;
    bool sae;
    bool unsupported;  // WEP or Enterprise

    bool Secured() const { return psk || sae || unsupported; }
};

std::string UnescapeSsid(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '\\' || i + 1 >= s.size()) {
            out.push_back(s[i]);
            continue;
        }
        char c = s[++i];
        switch (c) {
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            case 'e':
                out.push_back('\033');
                break;
            case 'x':
                if (i + 2 < s.size()) {
                    out.push_back(static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16)));
                    i += 2;
                }
                break;
            default:
                out.push_back(c);
                break;
        }
    }
    return out;
}

std::string Hex(const std::string& s) {
    std::string out;
    for (unsigned char c : s) out += StringPrintf("%02x", c);
    return out;
}

std::vector<Network> Scan(WpaCtrl* ctrl) {
    ctrl->Request("SCAN");
    std::this_thread::sleep_for(5s);

    // bssid / frequency / signal level / flags / ssid
    std::map<std::string, Network> best;
    auto lines = android::base::Split(ctrl->Request("SCAN_RESULTS"), "\n");
    for (size_t i = 1; i < lines.size(); i++) {
        auto fields = android::base::Split(lines[i], "\t");
        if (fields.size() < 5 || fields[4].empty()) continue;
        const std::string& flags = fields[3];
        Network net = {
                .ssid = fields[4],
                .signal = atoi(fields[2].c_str()),
                .psk = flags.find("PSK") != std::string::npos,
                .sae = flags.find("SAE") != std::string::npos,
                .unsupported = flags.find("WEP") != std::string::npos ||
                               flags.find("EAP") != std::string::npos,
        };
        auto it = best.find(net.ssid);
        if (it == best.end() || it->second.signal < net.signal) best[net.ssid] = net;
    }

    std::vector<Network> networks;
    for (auto& [ssid, net] : best) networks.push_back(net);
    std::sort(networks.begin(), networks.end(),
              [](const Network& a, const Network& b) { return a.signal > b.signal; });
    return networks;
}

bool Connect(WpaCtrl* ctrl, const Network& net, const std::string& password) {
    ctrl->Request("REMOVE_NETWORK all");
    std::string id = android::base::Trim(ctrl->Request("ADD_NETWORK"));
    if (id.empty() || !std::all_of(id.begin(), id.end(), ::isdigit)) return false;

    bool ok = ctrl->Set(id, "ssid", Hex(UnescapeSsid(net.ssid)));
    if (!net.Secured()) {
        ok &= ctrl->Set(id, "key_mgmt", "NONE");
    } else {
        if (net.psk && net.sae) {
            ok &= ctrl->Set(id, "key_mgmt", "WPA-PSK SAE");
            ok &= ctrl->Set(id, "ieee80211w", "1");
        } else if (net.sae) {
            ok &= ctrl->Set(id, "key_mgmt", "SAE");
            ok &= ctrl->Set(id, "ieee80211w", "2");
        } else {
            ok &= ctrl->Set(id, "key_mgmt", "WPA-PSK");
        }
        // 64 hex digits are a raw key.
        bool raw =
                password.size() == 64 && std::all_of(password.begin(), password.end(), ::isxdigit);
        ok &= ctrl->Set(id, "psk", raw ? password : "\"" + password + "\"");
    }
    if (!ok || ctrl->Request("SELECT_NETWORK " + id) != "OK\n") return false;

    for (int i = 0; i < 30; i++) {
        std::this_thread::sleep_for(1s);
        if (ctrl->Request("STATUS").find("wpa_state=COMPLETED") != std::string::npos) return true;
    }
    return false;
}

std::string LastLogLine() {
    std::string last;
    if (FILE* f = fopen(kLog, "re")) {
        char line[256];
        while (fgets(line, sizeof(line), f)) last = line;
        fclose(f);
    }
    return android::base::Trim(last);
}

bool StartWifi(RecoveryUI* ui) {
    if (access(kCtrlSocket, F_OK) == 0) return true;

    ui->Print("Starting Wi-Fi, please wait\n");
    SetProperty("ctl.start", "recovery_wifi_up");
    for (int i = 0; i < 120; i++) {
        std::this_thread::sleep_for(1s);
        if (access(kCtrlSocket, F_OK) == 0) return true;
        if (i > 5 && GetProperty("init.svc.recovery_wifi_up", "") == "stopped" &&
            GetProperty("init.svc.vendor.recovery.wpa_supplicant", "") != "running") {
            break;
        }
    }
    ui->Print("Wi-Fi did not start: %s\n", LastLogLine().c_str());
    return false;
}

std::string Address() {
    std::string ip;
    android::base::ReadFileToString(kAddress, &ip);
    return android::base::Trim(ip);
}

std::string GetAddress() {
    unlink(kAddress);
    SetProperty("ctl.start", "recovery_wifi_dhcp");
    for (int i = 0; i < 30; i++) {
        std::this_thread::sleep_for(1s);
        std::string ip = Address();
        if (!ip.empty()) return ip;
    }
    return "";
}

std::string Status(WpaCtrl* ctrl) {
    std::string ssid;
    bool connected = false;
    for (const auto& line : android::base::Split(ctrl->Request("STATUS"), "\n")) {
        if (android::base::StartsWith(line, "ssid=")) ssid = line.substr(5);
        if (line == "wpa_state=COMPLETED") connected = true;
    }
    if (!connected) return "Not connected";

    std::string ip = Address();
    if (ip.empty()) return "Connected to " + ssid;
    return StringPrintf("Connected to %s, device IP - %s", ssid.c_str(), ip.c_str());
}

std::string Label(const Network& net) {
    std::string label = net.ssid;
    if (net.unsupported) {
        label += "  (not supported)";
    } else if (net.Secured()) {
        label += "  (secured)";
    }
    return StringPrintf("%s  %d dBm", label.c_str(), net.signal);
}

}  // namespace

void RunWifiMenu(Device* device, KeyboardRecoveryUI* ui) {
    ui->ShowText(true);
    if (!StartWifi(ui)) return;

    WpaCtrl ctrl;
    if (!ctrl.Open()) {
        ui->Print("Cannot talk to wpa_supplicant\n");
        return;
    }

    auto key_handler =
            std::bind(&Device::HandleMenuKey, device, std::placeholders::_1, std::placeholders::_2);
    while (true) {
        ui->Print("Scanning\n");
        std::vector<Network> networks = Scan(&ctrl);

        // First, so that it stays visible with a long list.
        std::vector<std::string> items = {"Scan again"};
        for (const auto& net : networks) {
            items.push_back(Label(net));
            LOG(INFO) << "Wi-Fi network " << items.size() - 1 << ": " << items.back();
        }

        size_t chosen = ui->ShowMenu({"Wi-Fi", Status(&ctrl)}, items, 0, true, key_handler, false);
        if (chosen >= items.size()) {
            return;
        }
        if (chosen == 0) continue;

        const Network& net = networks[chosen - 1];
        if (net.unsupported) {
            ui->Print("This network type is not supported\n");
            continue;
        }

        std::string password;
        if (net.Secured()) {
            auto entered =
                    ui->InputText({"Enter password for connect to", UnescapeSsid(net.ssid)}, true);
            if (!entered) continue;
            password = *entered;
            if (password.size() < 8 || password.size() > 64) {
                ui->Print("The password must have 8 to 64 characters\n");
                continue;
            }
        }

        ui->Print("Connecting to %s\n", net.ssid.c_str());
        if (!Connect(&ctrl, net, password)) {
            ui->Print("Could not connect, check the password\n");
            continue;
        }

        std::string ip = GetAddress();
        if (ip.empty()) {
            ui->Print("Connected, but got no address\n");
        } else {
            ui->Print("Connected, device IP - %s\n", ip.c_str());
        }
    }
}
