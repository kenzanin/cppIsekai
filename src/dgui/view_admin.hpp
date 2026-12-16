#pragma once

#include "app_state.hpp"
#include "view_library.hpp"
#include "view_search.hpp"

#include <cctype>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace dgui {

struct PluginEntry {
    int id = 0;
    std::string key; // stable id used for the logo path (/plugin/<key>/logo)
    std::string name;
    std::string runtime;
    std::string website; // manifest site, REQ-DGUI-44 logo click target
    bool enabled = false;
};

/**
 * \brief Parse GET /api/plugins into table rows; false (with err) when unusable.
 */
[[nodiscard]] inline bool parse_plugin_entries(const std::string& body, std::vector<PluginEntry>& out,
                                              std::string& err) {
    glz::generic root;
    if (glz::read_json(root, body) != glz::error_code::none || !root.is_object()) {
        err = "Invalid JSON from /api/plugins";
        return false;
    }
    const auto& obj = root.get_object();
    const auto it = obj.find("plugins");
    if (it == obj.end() || !it->second.is_array()) {
        err = "No plugins in response";
        return false;
    }
    out.clear();
    for (const auto& item : it->second.get_array()) {
        if (!item.is_object()) {
            continue;
        }
        const auto& row = item.get_object();
        PluginEntry e;
        e.id = json_int(row, "id", 0);
        e.key = json_str(row, "key");
        e.name = json_str(row, "name", e.key);
        e.runtime = json_str(row, "runtime");
        e.website = json_str(row, "website");
        e.enabled = json_bool(row, "enabled", false);
        out.push_back(std::move(e));
    }
    return true;
}

/**
 * \brief Case-insensitive subsequence rank (mirrors the Web plugins filter):
 * spread of the match, -1 when any char of \p q is missing from \p s.
 */
[[nodiscard]] inline int fuzzy_rank(std::string_view s, std::string_view q) {
    if (q.empty()) {
        return 0;
    }
    int first = -1, last = -1, i = 0;
    for (char qc : q) {
        const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(qc)));
        int found = -1;
        for (; i < static_cast<int>(s.size()); ++i) {
            if (std::tolower(static_cast<unsigned char>(s[i])) == lower) {
                found = i++;
                break;
            }
        }
        if (found < 0) {
            return -1;
        }
        if (first < 0) {
            first = found;
        }
        last = found;
    }
    return last - first;
}

/**
 * \brief POST /plugins/cache-clear body for one plugin (glaze escapes the key).
 */
[[nodiscard]] inline std::string cache_clear_body(std::string_view plugin) {
    glz::generic root;
    auto& obj = root.data.emplace<glz::generic::object_t>();
    obj["plugin"].data = std::string(plugin);
    return glz::write_json(root).value_or(std::string{});
}

class PluginsView {
public:
    void render(AppState& state, LibraryView& library, SearchView& search);

private:
    void fetch_plugins(AppState& state);
    std::vector<PluginEntry> plugins_;
    char filter_[64] = ""; // fuzzy query, REQ-DGUI-39
    bool loaded_ = false;
    bool loading_ = false;
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
    std::string status_msg_;
};

/**
 * \brief One registry knob from GET /config, projected for the settings form.
 */
struct ConfigKnob {
    std::string section;
    std::string key;
    std::string full_key;
    std::string doc;
    std::string type;
    std::string value;
    std::string source;
    bool readonly = false;
    bool numeric = false;
    std::string options; // comma-separated allowed values ("" = free text)
    bool restart = false; // a change needs a daemon restart
};

/**
 * \brief GET /config projection: the knob list plus the fetch_profile dropdown feed.
 */
struct ConfigPage {
    std::vector<ConfigKnob> knobs;
    std::vector<std::string> fetch_profiles;
};

/**
 * \brief Parse GET /config into knobs; false (with err) when the envelope is unusable.
 */
[[nodiscard]] inline bool parse_config(const std::string& body, ConfigPage& out, std::string& err) {
    glz::generic root;
    if (glz::read_json(root, body) != glz::error_code::none || !root.is_object()) {
        err = "Invalid JSON from /config";
        return false;
    }
    const auto& obj = root.get_object();
    if (!json_bool(obj, "ok", false)) {
        err = "/config returned ok=false";
        return false;
    }
    const auto it = obj.find("knobs");
    if (it == obj.end() || !it->second.is_array()) {
        err = "No knobs in /config";
        return false;
    }
    out.knobs.clear();
    for (const auto& item : it->second.get_array()) {
        if (!item.is_object()) {
            continue;
        }
        const auto& row = item.get_object();
        ConfigKnob k;
        k.section = json_str(row, "section");
        k.key = json_str(row, "key");
        k.full_key = json_str(row, "fullKey");
        k.doc = json_str(row, "doc");
        k.type = json_str(row, "type", "str");
        k.value = json_str(row, "value");
        k.source = json_str(row, "source", "default");
        k.readonly = json_bool(row, "readonly", false);
        k.options = json_str(row, "options");
        k.restart = json_bool(row, "restart", false);
        k.numeric = k.type != "str";
        if (k.full_key.empty()) {
            continue;
        }
        out.knobs.push_back(std::move(k));
    }
    out.fetch_profiles.clear();
    const auto fp = obj.find("fetch_profiles");
    if (fp != obj.end() && fp->second.is_array()) {
        for (const auto& v : fp->second.get_array()) {
            if (const auto* s = std::get_if<std::string>(&v.data); s != nullptr) {
                out.fetch_profiles.push_back(*s);
            }
        }
    }
    err.clear();
    return !out.knobs.empty();
}

/**
 * \brief Enum choices for a knob that is edited as a dropdown (empty = free text).
 */
[[nodiscard]] inline std::vector<std::string> config_enum(const ConfigPage& page, const ConfigKnob& k) {
    if (k.full_key == "plugin.fetch_profile") {
        return page.fetch_profiles;
    }
    std::vector<std::string> out;
    std::string tok;
    for (const char c : k.options) {
        if (c == ',') {
            if (!tok.empty()) {
                out.push_back(tok);
                tok.clear();
            }
        } else {
            tok += c;
        }
    }
    if (!tok.empty()) {
        out.push_back(tok);
    }
    return out;
}

/**
 * \brief True when the knob may be edited here: env/flag layers and read-only knobs win elsewhere.
 */
[[nodiscard]] inline bool config_editable(const ConfigKnob& k) {
    return !k.readonly && k.source != "env" && k.source != "flag";
}

/**
 * \brief Build the POST /config body from edits that differ from the resolved values.
 *
 * Integers are sent as numbers so the server's integer validation sees a number;
 * a non-numeric edit is sent as a string on purpose -- the server is the validator
 * and answers with a readable 400 instead of the UI guessing.
 */
[[nodiscard]] inline std::string config_save_body(const ConfigPage& page,
                                                  const std::map<std::string, std::string>& edits) {
    glz::generic root;
    auto& obj = root.data.emplace<glz::generic::object_t>();
    for (const auto& k : page.knobs) {
        const auto it = edits.find(k.full_key);
        if (it == edits.end() || it->second == k.value || !config_editable(k)) {
            continue;
        }
        if (k.numeric) {
            try {
                std::size_t used = 0;
                const long long n = std::stoll(it->second, &used);
                if (used == it->second.size()) {
                    obj[k.full_key].data = static_cast<double>(n);
                    continue;
                }
            } catch (...) { // fall through: send the raw text, server rejects it
            }
        }
        obj[k.full_key].data = it->second;
    }
    return glz::write_json(root).value_or(std::string{});
}

/**
 * \brief Count edits that differ from the resolved values (drives the Save button).
 */
[[nodiscard]] inline std::size_t config_dirty_count(const ConfigPage& page,
                                                    const std::map<std::string, std::string>& edits) {
    std::size_t n = 0;
    for (const auto& k : page.knobs) {
        const auto it = edits.find(k.full_key);
        if (it != edits.end() && it->second != k.value && config_editable(k)) {
            ++n;
        }
    }
    return n;
}

class SettingsView {
public:
    void render(AppState& state);

private:
    void reload(AppState& state);
    char url_buf_[256] = "http://127.0.0.1:8090";
    bool url_init_ = false;
    ConfigPage page_;
    std::map<std::string, std::string> edits_;
    std::string status_msg_;
    std::string error_msg_;
    bool loaded_ = false;
    bool loading_ = false;
    bool saving_ = false;
    bool clearing_ = false;
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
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
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
};

} // namespace dgui
