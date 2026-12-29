#include "core/browser/chrome_internal.hpp"

#include "core/fetch/fetch.hpp"
#include "core/plugin/http_client.hpp" // cookie_jar_path: one owner for the plugin jar path

#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>

namespace browser {
namespace {

struct BrowseState {
    std::optional<std::int64_t> tab;
    std::string token;
    bool token_loaded = false;
};

BrowseState& state() {
    static BrowseState s;
    return s;
}

std::string home_dir() {
    if (const char* h = std::getenv("HOME"); h != nullptr && *h != 0) {
        return h;
    }
    return {};
}

std::string default_token_file() {
    const std::string h = home_dir();
    if (h.empty()) return {};
    return (std::filesystem::path(h) / ".local/share/browse/relay-token").string();
}

std::string read_file_trim(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    // trim front too
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    return s.substr(i);
}

std::string endpoint() {
    const auto& c = config();
    if (!c.browse_endpoint.empty()) return c.browse_endpoint;
    return "http://127.0.0.1:19988";
}

std::string token() {
    auto& st = state();
    if (st.token_loaded) return st.token;
    st.token_loaded = true;
    const auto& c = config();
    std::string path = c.browse_token_file.empty() ? default_token_file() : c.browse_token_file;
    st.token = read_file_trim(path);
    if (st.token.empty()) {
        spdlog::warn("browser(browse): relay token missing/unreadable at {}", path);
    }
    return st.token;
}

struct ToolCallResult {
    bool ok = false;
    std::string text;              // joined text content
    glz::generic structured;       // structuredContent when present
    bool has_structured = false;
    std::string error;
};

std::string json_dump(const glz::generic& v) {
    std::string out;
    if (auto ec = glz::write_json(v, out); ec) return {};
    return out;
}

ToolCallResult parse_tool_result(const std::string& body) {
    ToolCallResult r;
    glz::generic root;
    if (auto ec = glz::read_json(root, body); ec || !root.is_object()) {
        r.error = "browse: invalid json response";
        return r;
    }
    auto& obj = root.get_object();
    if (auto it = obj.find("isError"); it != obj.end() && it->second.is_boolean() && it->second.get<bool>()) {
        r.error = "browse: tool error";
    }
    if (auto it = obj.find("structuredContent"); it != obj.end()) {
        r.structured = it->second;
        r.has_structured = true;
    }
    if (auto it = obj.find("content"); it != obj.end() && it->second.is_array()) {
        for (const auto& item : it->second.get_array()) {
            if (!item.is_object()) continue;
            auto& o = item.get_object();
            auto t = o.find("type");
            auto tx = o.find("text");
            if (t != o.end() && t->second.is_string() && t->second.get_string() == "text" &&
                tx != o.end() && tx->second.is_string()) {
                if (!r.text.empty()) r.text += "\n";
                r.text += tx->second.get_string();
            }
        }
    }
    // Some errors come as isError with text payload.
    if (!r.error.empty()) {
        if (!r.text.empty()) r.error = r.text;
        return r;
    }
    r.ok = true;
    return r;
}

ToolCallResult relay_call(const std::string& name, const std::string& arguments_json) {
    ToolCallResult r;
    const std::string tok = token();
    if (tok.empty()) {
        r.error = "browse: missing relay token (set [browser] token_file or run `browse install`)";
        return r;
    }
    fetch::Request req;
    req.url = endpoint() + "/tools/call";
    req.method = "POST";
    req.timeout_ms = 70000;
    req.plain = true;
    req.no_retry = true;
    req.headers.emplace_back("Authorization", "Bearer " + tok);
    req.headers.emplace_back("Content-Type", "application/json");
    req.body = std::string("{\"name\":\"") + name + "\",\"arguments\":" + arguments_json + "}";
    const fetch::Result res = fetch::sync(req, "");
    if (!res.error.empty()) {
        r.error = "browse: " + res.error;
        return r;
    }
    if (res.status == 401 || res.status == 403) {
        r.error = "browse: relay auth failed (status " + std::to_string(res.status) + ")";
        return r;
    }
    if (res.status < 200 || res.status >= 300) {
        r.error = "browse: relay http " + std::to_string(res.status);
        if (!res.body.empty()) r.error += ": " + res.body.substr(0, 300);
        return r;
    }
    return parse_tool_result(res.body);
}

std::optional<std::int64_t> structured_tab(const glz::generic& v) {
    if (!v.is_object()) return std::nullopt;
    auto& o = v.get_object();
    auto it = o.find("tab");
    if (it == o.end()) return std::nullopt;
    if (it->second.is_number()) return static_cast<std::int64_t>(it->second.get_number());
    return std::nullopt;
}

std::optional<std::int64_t> parse_tab_from_text(const std::string& text) {
    // fallback: text may contain JSON object
    glz::generic v;
    if (auto ec = glz::read_json(v, text); ec || !v.is_object()) return std::nullopt;
    return structured_tab(v);
}

std::string json_string(const std::string& s) {
    std::string out;
    if (auto ec = glz::write_json(s, out); ec) {
        // minimal fallback
        out = "\"";
        for (char c : s) {
            if (c == '\\' || c == '"') { out += '\\'; out += c; }
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else out += c;
        }
        out += "\"";
    }
    return out;
}

std::string eval_args_json(std::int64_t tab, const std::string& expression) {
    return std::string("{\"tab\":") + std::to_string(tab) + ",\"expression\":" + json_string(expression) + "}";
}

bool ensure_tab(std::string* err) {
    auto& st = state();
    if (st.tab.has_value()) return true;
    // Open a background tab. about:blank keeps it harmless.
    ToolCallResult r = relay_call("navigate", "{\"url\":\"about:blank\"}");
    if (!r.ok) {
        if (err) *err = r.error.empty() ? "browse: navigate failed" : r.error;
        return false;
    }
    std::optional<std::int64_t> tab = r.has_structured ? structured_tab(r.structured) : std::nullopt;
    if (!tab) tab = parse_tab_from_text(r.text);
    if (!tab) {
        if (err) *err = "browse: navigate response missing tab id";
        return false;
    }
    st.tab = tab;
    spdlog::info("browser(browse): opened relay tab {}", *st.tab);
    return true;
}

std::string browse_goto(const std::string& url, std::string* err) {
    auto& st = state();
    std::string args;
    if (st.tab.has_value()) {
        args = std::string("{\"tab\":") + std::to_string(*st.tab) + ",\"url\":" + json_string(url) + "}";
    } else {
        args = std::string("{\"url\":") + json_string(url) + "}";
    }
    ToolCallResult r = relay_call("navigate", args);
    if (!r.ok) {
        // If tab went stale, clear and retry once with a fresh tab.
        if (st.tab.has_value()) {
            st.tab.reset();
            return browse_goto(url, err);
        }
        if (err) *err = r.error;
        return {};
    }
    if (!st.tab.has_value()) {
        std::optional<std::int64_t> tab = r.has_structured ? structured_tab(r.structured) : std::nullopt;
        if (!tab) tab = parse_tab_from_text(r.text);
        if (tab) st.tab = tab;
    }
    return "ok";
}

std::string browse_eval(const std::string& script, std::string* err) {
    auto& st = state();
    if (!ensure_tab(err)) return {};
    ToolCallResult r = relay_call("eval", eval_args_json(*st.tab, script));
    if (!r.ok) {
        // stale tab? retry once
        if (r.error.find("tab") != std::string::npos || r.error.find("not found") != std::string::npos) {
            st.tab.reset();
            if (!ensure_tab(err)) return {};
            r = relay_call("eval", eval_args_json(*st.tab, script));
        }
        if (!r.ok) { if (err) *err = r.error; return {}; }
    }
    // Prefer structuredContent.value; fallback to text content.
    if (r.has_structured && r.structured.is_object()) {
        auto& o = r.structured.get_object();
        if (auto it = o.find("value"); it != o.end()) {
            if (it->second.is_string()) return it->second.get_string();
            std::string dumped = json_dump(it->second);
            if (!dumped.empty()) return dumped;
        }
    }
    // text may be a JSON string literal like "Example Domain"
    if (!r.text.empty()) {
        glz::generic v;
        if (auto ec = glz::read_json(v, r.text); !ec) {
            if (v.is_string()) return v.get_string();
            std::string dumped = json_dump(v);
            if (!dumped.empty()) return dumped;
        }
        return r.text;
    }
    return {};
}

std::string browse_wait(const std::string& expr, int timeout_ms, std::string* err) {
    auto& st = state();
    if (!ensure_tab(err)) return {};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    for (;;) {
        std::string e;
        ToolCallResult r = relay_call("eval", eval_args_json(*st.tab, "!!(" + expr + ")"));
        if (!r.ok) {
            // During navigation/eval errors, keep polling until deadline.
            e = r.error;
        } else {
            bool truthy = false;
            if (r.has_structured && r.structured.is_object()) {
                auto& o = r.structured.get_object();
                if (auto it = o.find("value"); it != o.end() && it->second.is_boolean()) {
                    truthy = it->second.get<bool>();
                }
            } else if (!r.text.empty()) {
                glz::generic v;
                if (auto ec = glz::read_json(v, r.text); !ec && v.is_boolean()) truthy = v.get<bool>();
            }
            if (truthy) return "ok";
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            if (err) *err = "wait: condition not met in " + std::to_string(timeout_ms) + "ms" + (e.empty() ? "" : " (" + e + ")");
            return {};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
}

} // namespace

std::string browse_call(const std::string& tool, const std::string& args_json, std::string* err) {
    glz::generic args;
    if (auto ec = glz::read_json(args, args_json); ec || !args.is_object()) {
        if (err) *err = "browser: args is not a json object";
        return {};
    }
    if (tool == "goto") {
        const std::string url = arg_str(args, "url");
        if (url.empty()) { if (err) *err = "goto: no url"; return {}; }
        return browse_goto(url, err);
    }
    if (tool == "evaluate") {
        const std::string script = arg_str(args, "script");
        if (script.empty()) { if (err) *err = "evaluate: no script"; return {}; }
        return browse_eval(script, err);
    }
    if (tool == "wait") {
        const std::string expr = arg_str(args, "expression");
        if (expr.empty()) { if (err) *err = "wait: no expression"; return {}; }
        int tmo = 15000;
        if (auto& o = args.get_object(); o.contains("timeout_ms") && o["timeout_ms"].is_number()) {
            tmo = static_cast<int>(o["timeout_ms"].get_number());
        }
        return browse_wait(expr, tmo, err);
    }
    if (tool == "seed-jar") {
        // browse relay has no cookie export endpoint. Best-effort: read
        // document.cookie (non-HttpOnly only) from the current tab and write a
        // Netscape jar so curl-side fetches can reuse whatever JS-visible cookies
        // exist. HttpOnly cookies (e.g. cf_clearance) remain unavailable without
        // browse-side export support.
        const std::string plugin = arg_str(args, "plugin");
        const std::string domain = arg_str(args, "domain");
        if (plugin.empty() || domain.empty()) {
            if (err) *err = "seed-jar: bad args";
            return {};
        }
        auto& st = state();
        if (!st.tab.has_value()) {
            if (err) *err = "seed-jar: no active browse tab (call goto first)";
            return {};
        }
        std::string eval_err;
        const std::string cookie_str = browse_eval("document.cookie", &eval_err);
        if (!eval_err.empty()) {
            // keep contract best-effort: log and return ok (same spirit as before)
            spdlog::warn("browser(browse): seed-jar could not read document.cookie: {}", eval_err);
            return "ok";
        }
        if (cookie_str.empty()) {
            spdlog::warn("browser(browse): seed-jar found no JS-visible cookies for domain {} (HttpOnly cookies are not exposed by browse relay)", domain);
            return "ok";
        }
        std::string out;
        std::istringstream ss(cookie_str);
        std::string part;
        while (std::getline(ss, part, ';')) {
            // trim
            while (!part.empty() && (part.front() == ' ' || part.front() == '\t')) part.erase(part.begin());
            while (!part.empty() && (part.back() == ' ' || part.back() == '\t')) part.pop_back();
            if (part.empty()) continue;
            const auto eq = part.find('=');
            if (eq == std::string::npos || eq == 0) continue;
            const std::string name = part.substr(0, eq);
            const std::string value = part.substr(eq + 1);
            // Netscape: domain TAB flag path secure expiry name value
            // JS doesn't expose domain/path/secure/expiry/httpOnly; use safe defaults.
            const std::string dom = domain.front() == '.' ? domain : ("." + domain);
            out += dom + "\tTRUE\t/\tFALSE\t2147483647\t" + name + "\t" + value + "\n";
        }
        if (out.empty()) {
            spdlog::warn("browser(browse): seed-jar parsed no cookies from document.cookie for {}", domain);
            return "ok";
        }
        std::ofstream f(plugin::cookie_jar_path(plugin), std::ios::trunc);
        if (!f) {
            if (err) *err = "seed-jar: cannot write jar";
            return {};
        }
        f << "# Netscape HTTP Cookie File\n" << out;
        spdlog::info("browser(browse): seed-jar wrote JS-visible cookies for {} (HttpOnly cookies not included)", domain);
        return "ok";
    }
    if (err) *err = "browser: unknown tool '" + tool + "'";
    return {};
}

void browse_shutdown() {
    auto& st = state();
    if (!st.tab.has_value()) return;
    const std::string args = std::string("{\"action\":\"close\",\"tab\":") + std::to_string(*st.tab) + "}";
    ToolCallResult r = relay_call("tabs", args);
    if (!r.ok) {
        spdlog::debug("browser(browse): tab close failed: {}", r.error);
    } else {
        spdlog::info("browser(browse): closed relay tab {}", *st.tab);
    }
    st.tab.reset();
}

} // namespace browser
