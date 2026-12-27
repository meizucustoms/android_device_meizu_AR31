/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "terminal.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <mutex>
#include <string>
#include <thread>

#include <android-base/file.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>

using android::base::StringPrintf;
using android::base::unique_fd;

namespace {

constexpr const char* kCwd = "/tmp/terminal.cwd";

// Lines typed while a command runs go to its standard input
class Terminal : public KeyboardRecoveryUI::ConsoleHandler {
  public:
    explicit Terminal(KeyboardRecoveryUI* ui) : ui_(ui) {}

    ~Terminal() override {
        OnStop();
        if (reader_.joinable()) reader_.join();
        unlink(kCwd);
    }

    void Run() {
        ui_->ConsoleWrite(
                "Commands run as root. Swipe to scroll, Stop ends running command.\n");
        UpdatePrompt();
        ui_->RunConsole(this);
    }

    void OnLine(const std::string& line) override {
        std::lock_guard<std::mutex> lg(mutex_);
        if (pid_ > 0) {
            ui_->ConsoleWrite(line + "\n");
            std::string input = line + "\n";
            android::base::WriteFully(stdin_, input.data(), input.size());
            return;
        }

        ui_->ConsoleWrite(cwd_ + " # " + line + "\n");
        if (android::base::Trim(line).empty()) return;
        Start(line);
    }

    void OnStop() override {
        std::lock_guard<std::mutex> lg(mutex_);
        if (pid_ > 0) kill(-pid_, SIGKILL);
    }

  private:
    // Called with mutex_ held.
    void Start(const std::string& command) {
        if (reader_.joinable()) reader_.join();

        int out[2], in[2];
        if (pipe2(out, O_CLOEXEC) != 0) return;
        if (pipe2(in, O_CLOEXEC) != 0) {
            close(out[0]);
            close(out[1]);
            return;
        }

        // Keeps the directory for next command
        std::string script = command + "\n__rc=$?\npwd > " + kCwd + "\nexit $__rc\n";

        pid_t pid = fork();
        if (pid == 0) {
            setpgid(0, 0);
            dup2(in[0], STDIN_FILENO);
            dup2(out[1], STDOUT_FILENO);
            dup2(out[1], STDERR_FILENO);
            if (chdir(cwd_.c_str()) != 0 && chdir("/") != 0) _exit(127);
            execl("/system/bin/sh", "sh", "-c", script.c_str(), nullptr);
            _exit(127);
        }
        close(in[0]);
        close(out[1]);
        unique_fd output(out[0]);
        if (pid < 0) {
            close(in[1]);
            ui_->ConsoleWrite("Cannot start command\n");
            return;
        }

        pid_ = pid;
        stdin_.reset(in[1]);
        UpdatePrompt();
        reader_ = std::thread(&Terminal::Read, this, std::move(output), pid);
    }

    void Read(unique_fd output, pid_t pid) {
        char buf[4096];
        ssize_t n;
        while ((n = TEMP_FAILURE_RETRY(read(output, buf, sizeof(buf)))) > 0) {
            ui_->ConsoleWrite(std::string(buf, n));
        }

        int status = 0;
        waitpid(pid, &status, 0);

        std::lock_guard<std::mutex> lg(mutex_);
        std::string dir;
        if (android::base::ReadFileToString(kCwd, &dir)) {
            dir = android::base::Trim(dir);
            if (!dir.empty()) cwd_ = dir;
        }
        if (WIFSIGNALED(status)) {
            ui_->ConsoleWrite(StringPrintf("[stopped by signal %d]\n", WTERMSIG(status)));
        } else if (WEXITSTATUS(status) != 0) {
            ui_->ConsoleWrite(StringPrintf("[exit code %d]\n", WEXITSTATUS(status)));
        }
        pid_ = -1;
        stdin_.reset();
        UpdatePrompt();
    }

    // Called with mutex_ held, or before any command runs
    void UpdatePrompt() { ui_->SetConsolePrompt(pid_ > 0 ? "> " : cwd_ + " # "); }

    KeyboardRecoveryUI* ui_;
    std::mutex mutex_;
    std::thread reader_;
    pid_t pid_ = -1;
    unique_fd stdin_;
    std::string cwd_ = "/";
};

}  // namespace

void RunTerminal(KeyboardRecoveryUI* ui) {
    Terminal terminal(ui);
    terminal.Run();
}
