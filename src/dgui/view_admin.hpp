#pragma once

#include "app_state.hpp"

#include <string>
#include <vector>

namespace dgui {

struct PluginEntry {
    int id = 0;
    std::string name;
    std::string runtime;
    bool enabled = false;
};

class PluginsView {
public:
    void render(AppState& state);

private:
    void fetch_plugins(AppState& state);
    std::vector<PluginEntry> plugins_;
    bool loaded_ = false;
    bool loading_ = false;
    std::string status_msg_;
};

class SettingsView {
public:
    void render(AppState& state);

private:
    char url_buf_[256] = "http://127.0.0.1:8090";
    bool url_init_ = false;
    std::string config_json_;
    std::string status_msg_;
    bool loaded_ = false;
};

class LogsView {
public:
    void render(AppState& state);

private:
    void fetch_logs(AppState& state);
    std::string logs_text_;
    bool loaded_ = false;
    bool loading_ = false;
    bool auto_scroll_ = true;
};

} // namespace dgui
