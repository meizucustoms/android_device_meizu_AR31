/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <deque>
#include <optional>
#include <string>
#include <vector>

#include <recovery_ui/screen_ui.h>

class KeyboardRecoveryUI : public ScreenRecoveryUI {
  public:
    struct Key {
        std::string label;
        int code;  // A character, or one of negative special codes
        int units;
    };

    class ConsoleHandler {
      public:
        virtual ~ConsoleHandler() = default;
        virtual void OnLine(const std::string& line) = 0;
        virtual void OnStop() = 0;
    };

    // Returns nothing when cancelled
    std::optional<std::string> InputText(const std::vector<std::string>& title, bool secret);

    void RunConsole(ConsoleHandler* handler);
    // Both can be called from any thread
    void ConsoleWrite(const std::string& text);
    void SetConsolePrompt(const std::string& prompt);

  protected:
    void draw_screen_locked() override;

  private:
    struct Keyboard {
        std::vector<std::string> title;
        bool secret = false;
        bool reveal = false;
        bool console = false;
        int layer = 0;
        size_t selected = 0;
        std::string text;
    };

    struct Rect {
        int x, y, w, h;
        bool Contains(int px, int py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };

    std::vector<Key> Keys() const;
    std::vector<Rect> KeyRects() const;
    void DrawKeyboardLocked();
    void DrawConsoleLocked(int keyboard_top);
    int KeyAt(const Point& touch) const;
    bool Press(const Key& key, bool* accepted);

    std::optional<Keyboard> keyboard_;

    std::deque<std::string> console_lines_;
    std::string console_partial_;
    bool console_escape_ = false;
    size_t console_scroll_ = 0;
    std::string console_prompt_;
};
