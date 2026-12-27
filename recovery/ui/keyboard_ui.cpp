/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "keyboard_ui.h"

#include <linux/input.h>

#include <algorithm>
#include <mutex>

#include <minui/minui.h>

namespace {

constexpr int kShift = -1;
constexpr int kSymbols = -2;
constexpr int kLetters = -3;
constexpr int kDelete = -4;
constexpr int kReveal = -5;
constexpr int kCancel = -6;
constexpr int kDone = -7;
constexpr int kStop = -8;

constexpr size_t kConsoleLines = 1000;

// Row width in units, a character key takes two
constexpr int kRowUnits = 20;

constexpr int kLower = 0;
constexpr int kUpper = 1;
constexpr int kSymbolLayer = 2;

void AddChars(std::vector<KeyboardRecoveryUI::Key>* keys, const std::string& chars) {
    for (char c : chars) {
        keys->push_back({std::string(1, c), c, 2});
    }
}

std::vector<std::vector<KeyboardRecoveryUI::Key>> Rows(int layer, bool secret, bool reveal,
                                                       bool console) {
    std::vector<std::vector<KeyboardRecoveryUI::Key>> rows(5);
    const std::string reveal_label = reveal ? "Hide" : "Show";

    if (layer == kSymbolLayer) {
        AddChars(&rows[0], "!@#$%^&*()");
        AddChars(&rows[1], "-_=+[]{}\\|");
        AddChars(&rows[2], ";:'\",.<>/?");
        AddChars(&rows[3], "`~");
        if (secret) rows[3].push_back({reveal_label, kReveal, 3});
    } else {
        bool upper = layer == kUpper;
        AddChars(&rows[0], "1234567890");
        AddChars(&rows[1], upper ? "QWERTYUIOP" : "qwertyuiop");
        AddChars(&rows[2], upper ? "ASDFGHJKL" : "asdfghjkl");
        rows[3].push_back({"Shift", kShift, 3});
        AddChars(&rows[3], upper ? "ZXCVBNM" : "zxcvbnm");
        if (secret) rows[3].push_back({reveal_label, kReveal, 3});
    }

    rows[4].push_back({layer == kSymbolLayer ? "abc" : "?123",
                       layer == kSymbolLayer ? kLetters : kSymbols, 3});
    if (console) {
        rows[4].push_back({"Space", ' ', 5});
        rows[4].push_back({"Del", kDelete, 3});
        rows[4].push_back({"Stop", kStop, 3});
        rows[4].push_back({"Exit", kCancel, 3});
        rows[4].push_back({"OK", kDone, 3});
    } else {
        rows[4].push_back({"Space", ' ', 7});
        rows[4].push_back({"Del", kDelete, 3});
        rows[4].push_back({"Cancel", kCancel, 3});
        rows[4].push_back({"OK", kDone, 4});
    }
    return rows;
}

}  // namespace

std::vector<KeyboardRecoveryUI::Key> KeyboardRecoveryUI::Keys() const {
    std::vector<Key> keys;
    for (const auto& row :
         Rows(keyboard_->layer, keyboard_->secret, keyboard_->reveal, keyboard_->console)) {
        keys.insert(keys.end(), row.begin(), row.end());
    }
    return keys;
}

std::vector<KeyboardRecoveryUI::Rect> KeyboardRecoveryUI::KeyRects() const {
    const auto rows =
            Rows(keyboard_->layer, keyboard_->secret, keyboard_->reveal, keyboard_->console);
    const int width = ScreenWidth() - 2 * margin_width_;
    const int unit = width / kRowUnits;
    const int key_height = std::max(MenuCharHeight() * 2, unit * 5 / 2);
    int y = ScreenHeight() - margin_height_ - key_height * static_cast<int>(rows.size());

    std::vector<Rect> rects;
    for (const auto& row : rows) {
        int units = 0;
        for (const auto& key : row) units += key.units;
        int x = margin_width_ + (width - units * unit) / 2;
        for (const auto& key : row) {
            rects.push_back({x, y, key.units * unit, key_height});
            x += key.units * unit;
        }
        y += key_height;
    }
    return rects;
}

void KeyboardRecoveryUI::DrawConsoleLocked(int keyboard_top) {
    const int x = margin_width_ + char_width_;
    const int input_y = keyboard_top - char_height_ * 2;

    SetColor(UIElement::MENU);
    gr_text(gr_sys_font(), x, input_y, (console_prompt_ + keyboard_->text + "_").c_str(), true);

    const int top = margin_height_ + char_height_;
    const int rows = std::max(0, (input_y - char_height_ / 2 - top) / char_height_);
    std::vector<std::string> lines(console_lines_.begin(), console_lines_.end());
    if (!console_partial_.empty()) lines.push_back(console_partial_);
    size_t end = lines.size() - std::min(console_scroll_, lines.size());
    size_t start = end > static_cast<size_t>(rows) ? end - rows : 0;

    SetColor(UIElement::LOG);
    for (size_t i = start; i < end; i++) {
        gr_text(gr_sys_font(), x, top + static_cast<int>(i - start) * char_height_,
                lines[i].c_str(), false);
    }
}

void KeyboardRecoveryUI::DrawKeyboardLocked() {
    const Keyboard& kb = *keyboard_;
    const auto keys = Keys();
    const auto rects = KeyRects();

    if (kb.console) {
        DrawConsoleLocked(rects.front().y);
    } else {
        const int x = margin_width_ + kMenuIndent;
        int y = margin_height_ + MenuCharHeight();

        SetColor(UIElement::HEADER);
        y += DrawTextLines(x, y, kb.title);
        y += MenuCharHeight();

        std::string shown = kb.secret && !kb.reveal ? std::string(kb.text.size(), '*') : kb.text;
        SetColor(UIElement::MENU);
        DrawTextLine(x, y, shown + "_", true);
    }

    const GRFont* font = gr_menu_font();
    int char_width, char_height;
    gr_font_size(font, &char_width, &char_height);

    for (size_t i = 0; i < keys.size(); i++) {
        const Key& key = keys[i];
        const Rect& r = rects[i];
        bool on = (key.code == kShift && kb.layer == kUpper) || (key.code == kReveal && kb.reveal);
        if (i == kb.selected) {
            SetColor(UIElement::MENU_SEL_BG_ACTIVE);
        } else if (on) {
            SetColor(UIElement::MENU_SEL_BG);
        } else {
            SetColor(UIElement::MENU_BG);
        }
        DrawFill(r.x + 2, r.y + 2, r.w - 4, r.h - 4);

        SetColor(i == kb.selected ? UIElement::MENU_SEL_FG : UIElement::MENU);
        int text_width = gr_measure(font, key.label.c_str());
        gr_text(font, r.x + (r.w - text_width) / 2, r.y + (r.h - char_height) / 2,
                key.label.c_str(), false);
    }
}

void KeyboardRecoveryUI::draw_screen_locked() {
    if (!keyboard_) {
        ScreenRecoveryUI::draw_screen_locked();
        return;
    }

    gr_color(0, 0, 0, 255);
    gr_clear();
    DrawKeyboardLocked();
}

int KeyboardRecoveryUI::KeyAt(const Point& touch) const {
    // Same mapping as ScreenRecoveryUI::SelectMenu().
    const double sx = static_cast<double>(touch.x()) / ScreenWidth();
    const double sy = static_cast<double>(touch.y()) / ScreenHeight();
    int x = 0, y = 0;
    switch (gr_touch_rotation()) {
        case GRRotation::NONE:
            x = ScreenWidth() * sx;
            y = ScreenHeight() * sy;
            break;
        case GRRotation::RIGHT:
            x = ScreenWidth() * sy;
            y = ScreenHeight() - ScreenHeight() * sx;
            break;
        case GRRotation::DOWN:
            x = ScreenWidth() - ScreenWidth() * sx;
            y = ScreenHeight() - ScreenHeight() * sy;
            break;
        case GRRotation::LEFT:
            x = ScreenWidth() - ScreenWidth() * sy;
            y = ScreenHeight() * sx;
            break;
    }
    x -= gr_overscan_offset_x();
    y -= gr_overscan_offset_y();

    const auto rects = KeyRects();
    for (size_t i = 0; i < rects.size(); i++) {
        if (rects[i].Contains(x, y)) return static_cast<int>(i);
    }
    return -1;
}

bool KeyboardRecoveryUI::Press(const Key& key, bool* accepted) {
    Keyboard& kb = *keyboard_;
    switch (key.code) {
        case kShift:
            kb.layer = kb.layer == kUpper ? kLower : kUpper;
            break;
        case kSymbols:
            kb.layer = kSymbolLayer;
            break;
        case kLetters:
            kb.layer = kLower;
            break;
        case kDelete:
            if (!kb.text.empty()) kb.text.pop_back();
            break;
        case kReveal:
            kb.reveal = !kb.reveal;
            break;
        case kCancel:
            *accepted = false;
            return true;
        case kDone:
            *accepted = true;
            return true;
        default:
            kb.text.push_back(static_cast<char>(key.code));
            break;
    }
    return false;
}

std::optional<std::string> KeyboardRecoveryUI::InputText(const std::vector<std::string>& title,
                                                         bool secret) {
    {
        std::lock_guard<std::mutex> lg(updateMutex);
        keyboard_ = Keyboard{};
        keyboard_->title = title;
        keyboard_->secret = secret;
        update_screen_locked();
    }

    while (true) {
        InputEvent evt = WaitInputEvent();

        std::lock_guard<std::mutex> lg(updateMutex);
        const auto keys = Keys();
        size_t& selected = keyboard_->selected;
        bool finished = false;
        bool accepted = false;

        if (evt.type() == EventType::EXTRA) {
            finished = evt.key() == static_cast<int>(KeyError::INTERRUPTED);
        } else if (evt.type() == EventType::KEY) {
            switch (evt.key()) {
                case KEY_UP:
                case KEY_LEFT:
                case KEY_VOLUMEUP:
                    selected = (selected + keys.size() - 1) % keys.size();
                    break;
                case KEY_DOWN:
                case KEY_RIGHT:
                case KEY_VOLUMEDOWN:
                    selected = (selected + 1) % keys.size();
                    break;
                case KEY_POWER:
                case KEY_ENTER:
                    finished = Press(keys[selected], &accepted);
                    break;
                case KEY_BACK:
                case KEY_ESC:
                    finished = true;
                    break;
                default:
                    break;
            }
        } else if (evt.type() == EventType::TOUCH) {
            int key = KeyAt(evt.pos());
            if (key >= 0) {
                selected = key;
                finished = Press(keys[key], &accepted);
            }
        }

        if (finished) {
            std::string text = keyboard_->text;
            keyboard_.reset();
            update_screen_locked();
            if (!accepted) return std::nullopt;
            return text;
        }

        selected = std::min(selected, Keys().size() - 1);
        update_screen_locked();
    }
}

void KeyboardRecoveryUI::ConsoleWrite(const std::string& text) {
    std::lock_guard<std::mutex> lg(updateMutex);
    const size_t columns =
            std::max(1, (ScreenWidth() - 2 * margin_width_ - 2 * char_width_) / char_width_);
    size_t added = 0;
    auto new_line = [&] {
        console_lines_.push_back(console_partial_);
        console_partial_.clear();
        added++;
    };

    for (char c : text) {
        // ANSI escape sequences
        if (console_escape_) {
            if (isalpha(static_cast<unsigned char>(c))) console_escape_ = false;
            continue;
        }
        switch (c) {
            case '\033':
                console_escape_ = true;
                break;
            case '\n':
                new_line();
                break;
            case '\r':
                console_partial_.clear();
                break;
            case '\b':
                if (!console_partial_.empty()) console_partial_.pop_back();
                break;
            case '\t':
                do {
                    console_partial_.push_back(' ');
                } while (console_partial_.size() % 8 != 0 && console_partial_.size() < columns);
                break;
            default:
                if (static_cast<unsigned char>(c) >= ' ') console_partial_.push_back(c);
                break;
        }
        if (console_partial_.size() >= columns) new_line();
    }

    while (console_lines_.size() > kConsoleLines) console_lines_.pop_front();
    if (console_scroll_ > 0)
        console_scroll_ = std::min(console_scroll_ + added, console_lines_.size());
    update_screen_locked();
}

void KeyboardRecoveryUI::SetConsolePrompt(const std::string& prompt) {
    std::lock_guard<std::mutex> lg(updateMutex);
    console_prompt_ = prompt;
    update_screen_locked();
}

void KeyboardRecoveryUI::RunConsole(ConsoleHandler* handler) {
    {
        std::lock_guard<std::mutex> lg(updateMutex);
        keyboard_ = Keyboard{};
        keyboard_->console = true;
        console_scroll_ = 0;
        update_screen_locked();
    }

    while (true) {
        InputEvent evt = WaitInputEvent();

        // The handler writes to the console, so it is called unlocked.
        enum { kNone, kLine, kStopCommand, kExit } action = kNone;
        std::string line;
        {
            std::lock_guard<std::mutex> lg(updateMutex);
            const auto keys = Keys();
            size_t& selected = keyboard_->selected;
            const size_t lines = console_lines_.size();
            int pressed = -1;

            if (evt.type() == EventType::EXTRA) {
                if (evt.key() == static_cast<int>(KeyError::INTERRUPTED)) action = kExit;
            } else if (evt.type() == EventType::KEY) {
                switch (evt.key()) {
                    case KEY_UP:
                    case KEY_LEFT:
                    case KEY_VOLUMEUP:
                        selected = (selected + keys.size() - 1) % keys.size();
                        break;
                    case KEY_DOWN:
                    case KEY_RIGHT:
                    case KEY_VOLUMEDOWN:
                        selected = (selected + 1) % keys.size();
                        break;
                    case KEY_POWER:
                    case KEY_ENTER:
                        pressed = selected;
                        break;
                    case KEY_SCROLLUP:
                        console_scroll_ = std::min(console_scroll_ + 3, lines);
                        break;
                    case KEY_SCROLLDOWN:
                        console_scroll_ = console_scroll_ > 3 ? console_scroll_ - 3 : 0;
                        break;
                    case KEY_BACK:
                    case KEY_ESC:
                        action = kExit;
                        break;
                    default:
                        break;
                }
            } else if (evt.type() == EventType::TOUCH) {
                pressed = KeyAt(evt.pos());
                if (pressed >= 0) selected = pressed;
            }

            if (pressed >= 0) {
                const Key& key = keys[pressed];
                bool unused;
                switch (key.code) {
                    case kDone:
                        action = kLine;
                        line = keyboard_->text;
                        keyboard_->text.clear();
                        console_scroll_ = 0;
                        break;
                    case kStop:
                        action = kStopCommand;
                        break;
                    case kCancel:
                        action = kExit;
                        break;
                    default:
                        Press(key, &unused);
                        break;
                }
            }

            if (action == kExit) {
                keyboard_.reset();
            } else {
                selected = std::min(selected, Keys().size() - 1);
            }
            update_screen_locked();
        }

        switch (action) {
            case kLine:
                handler->OnLine(line);
                break;
            case kStopCommand:
                handler->OnStop();
                break;
            case kExit: {
                handler->OnStop();
                std::lock_guard<std::mutex> lg(updateMutex);
                console_lines_.clear();
                console_partial_.clear();
                console_escape_ = false;
                return;
            }
            default:
                break;
        }
    }
}
