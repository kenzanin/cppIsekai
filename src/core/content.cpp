#include "core/content.hpp"

#include "core/cache/chapter_key.hpp"
#include "core/cache/slug.hpp"

#include <filesystem>

namespace fs = std::filesystem;

namespace core::content {

// cache-full check for one chapter: <root>/img/<ns>/manga/<slug>/<chdir>/pNNN.ext
// count >= pages. ch-dir matched by exact chapter number; when chapter_id is
// given its sanitized suffix must match too (fractional siblings share chNNN).
bool chapter_cached(const std::string& ns, const std::string& slug, int chapter, int pages,
                    const std::string& chapter_id) {
    if (chapter < 0 || pages <= 0) { // ch 0 is a real chapter (comico prologue)
        return false;
    }
    const fs::path base = fs::path("data/cache") / "img" / ns / "manga" / cache::slug_dir(slug);
    const std::string expected_suffix = chapter_id.empty() ? std::string{} : cache::chapter_id_suffix(chapter_id);
    std::error_code ec;
    if (!fs::is_directory(base, ec)) {
        return false;
    }
    for (const auto& ch : fs::directory_iterator(base, ec)) {
        if (ec) {
            return false;
        }
        if (!ch.is_directory(ec)) {
            continue;
        }
        const std::string name = ch.path().filename().string();
        if (name.size() < 3 || name[0] != 'c' || name[1] != 'h') {
            continue;
        }
        std::size_t pos = 2;
        int num = 0;
        bool any = false;
        while (pos < name.size() && name[pos] >= '0' && name[pos] <= '9') {
            any = true;
            num = (num * 10) + (name[pos] - '0');
            ++pos;
        }
        if (!any || num != chapter) {
            continue;
        }
        if (!expected_suffix.empty()) {
            if (pos >= name.size() || name[pos] != '-' || name.substr(pos + 1) != expected_suffix) {
                continue;
            }
        }
        int n = 0;
        for (const auto& p : fs::directory_iterator(ch.path(), ec)) {
            if (!ec && p.is_regular_file(ec)) {
                ++n;
            }
        }
        return n >= pages;
    }
    return false;
}

std::string pct_decode(const std::string& s) {
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') { return c - '0';
}
        if (c >= 'a' && c <= 'f') { return c - 'a' + 10;
}
        if (c >= 'A' && c <= 'F') { return c - 'A' + 10;
}
        return -1;
    };
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && nib(s[i + 1]) >= 0 && nib(s[i + 2]) >= 0) {
            out += static_cast<char>((nib(s[i + 1]) * 16) + nib(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

} // namespace core::content
