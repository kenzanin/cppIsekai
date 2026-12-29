#pragma once

#include "view_detail.hpp"

#include "ui_style.hpp"
#include "view_tools.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace dgui {
namespace detail {

constexpr int kChapterFlagRead = 1 << 0;
constexpr int kChapterFlagSkip = 1 << 1;

std::string format_chapter_number(double num);
std::string format_release_date(const std::string& raw);
bool parse_detail_payload(const std::string& body, const std::string& plugin, const std::string& slug,
                          const std::string& fallback_title, DetailMetadata& out, std::string& err);
bool parse_chapters_payload(const std::string& body, std::vector<ChapterItem>& out, bool& cached_out,
                            std::string& err);
void apply_chapter_state_payload(const std::string& body, std::vector<ChapterItem>& chapters);
std::string sanitize_filename(std::string_view slug);
std::filesystem::path choose_export_path(const std::string& slug);
std::string format_bytes(std::size_t bytes);

} // namespace detail
} // namespace dgui
