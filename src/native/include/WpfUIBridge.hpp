// ============================================================================
// WpfUIBridge.hpp - WPF/Native UI Bridge
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================
#pragma once

#include "ImportPresets.hpp"
#include <unordered_map>
#include <Windows.h>

namespace OpenWizz {
namespace UI {

class WpfUIBridge : public IUIBridge {
public:
    // Callback type definitions for C# delegates
    using SetCheckBoxCallback = std::function<void(const std::string&, bool)>;
    using SetStatusCallback = std::function<void(const std::string&, bool)>;
    using LocalizeCallback = std::function<std::string(const std::string&)>;
    using LocalizeWithArgCallback = std::function<std::string(const std::string&, const std::string&)>;
    
    /// <summary>
    /// Constructs bridge with callback functions from C# layer.
    /// Callbacks are moved into member variables to avoid copying.
    /// </summary>
    WpfUIBridge(
        SetCheckBoxCallback set_checkbox_cb,
        SetStatusCallback set_status_cb,
        LocalizeCallback localize_cb,
        LocalizeWithArgCallback localize_with_arg_cb)
        : set_checkbox_callback_(std::move(set_checkbox_cb))
        , set_status_callback_(std::move(set_status_cb))
        , localize_callback_(std::move(localize_cb))
        , localize_with_arg_callback_(std::move(localize_with_arg_cb)) {}
    
    void SetCheckBox(const std::string& name, bool checked) override {
        if (set_checkbox_callback_) {
            set_checkbox_callback_(name, checked);
        }
    }
    
    void SetStatus(const std::string& message, bool is_error) override {
        if (set_status_callback_) {
            set_status_callback_(message, is_error);
        }
    }
    
    std::string Localize(const std::string& key) const override {
        if (localize_callback_) {
            return localize_callback_(key);
        }
        return key;
    }
    
    std::string Localize(const std::string& key, const std::string& arg) const override {
        if (localize_with_arg_callback_) {
            return localize_with_arg_callback_(key, arg);
        }
        return Localize(key) + ": " + arg;
    }
    
private:
    SetCheckBoxCallback set_checkbox_callback_;
    SetStatusCallback set_status_callback_;
    LocalizeCallback localize_callback_;
    LocalizeWithArgCallback localize_with_arg_callback_;
};

class ConsoleUIBridge : public IUIBridge {
public:
    void SetCheckBox(const std::string& name, bool checked) override {
        checkbox_states_[name] = checked;
    }
    
    void SetStatus(const std::string& message, bool is_error) override {
        last_status_ = message;
        last_status_error_ = is_error;
    }
    
    std::string Localize(const std::string& key) const override {
        return key;
    }
    
    std::string Localize(const std::string& key, const std::string& arg) const override {
        return key + ": " + arg;
    }
    
    [[nodiscard]] bool GetCheckBoxState(const std::string& name) const {
        auto it = checkbox_states_.find(name);
        return it != checkbox_states_.end() ? it->second : false;
    }
    
    [[nodiscard]] const std::string& GetLastStatus() const { return last_status_; }
    [[nodiscard]] bool GetLastStatusError() const { return last_status_error_; }
    
private:
    std::unordered_map<std::string, bool> checkbox_states_;
    std::string last_status_;
    bool last_status_error_{false};
};

} // namespace UI
} // namespace OpenWizz
