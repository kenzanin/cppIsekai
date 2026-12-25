#pragma once

/** \file log.hpp
 *  \brief spdlog has no websocket sink. This is the whole bridge: a sink
 *  pushes each formatted line into a queue, one log worker drains it to a
 *  file and a ring buffer, and the websocket replays that buffer.
 *
 *  ponytail: fixed 200-line replay; raise it or page from the file when the
 *  log page needs history. */

#include <readerwriterqueue.h>

#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
namespace {
inline moodycamel::ReaderWriterQueue<std::string>& log_queue() {
    static auto* q = new moodycamel::ReaderWriterQueue<std::string>{1024};
    return *q;
}
}

class QueueSink : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t buf;
        formatter_->format(msg, buf);
        log_queue().enqueue(fmt::to_string(buf));
    }
    void flush_() override {}
};

class LogBuffer {
public:
    LogBuffer(const std::string& path, std::int64_t max_bytes = 0, int max_files = 3)
        : file_(path, std::ios::app), path_(path), max_bytes_(max_bytes), max_files_(max_files), bytes_(max_bytes > 0 ? existing_size(path) : 0) {}

    void drain() {
        std::string line;
        while (log_queue().try_dequeue(line)) {
            push(std::move(line));
        }
    }

    std::vector<std::string> snapshot() const {
        std::scoped_lock lock(mu_);
        return {lines_.begin(), lines_.end()};
    }

private:
    void push(std::string line) {
        bytes_ += static_cast<std::int64_t>(line.size());
        file_ << line << std::flush;
        if (max_bytes_ > 0 && bytes_ >= max_bytes_) {
            rotate_();
        }
        std::scoped_lock lock(mu_);
        lines_.push_back(std::move(line));
        if (lines_.size() > 200) {
            lines_.pop_front();
        }
    }

    void rotate_() {
        file_.close();
        for (int i = max_files_ - 1; i >= 1; --i) {
            std::error_code ec;
            const std::filesystem::path src = path_ + "." + std::to_string(i);
            const std::filesystem::path dst = path_ + "." + std::to_string(i + 1);
            if (std::filesystem::exists(src, ec)) {
                std::filesystem::rename(src, dst, ec);
            }
        }
        std::error_code ec;
        if (std::filesystem::exists(path_, ec)) {
            std::filesystem::rename(path_, path_ + ".1", ec);
        }
        if (max_files_ > 0) {
            std::error_code ec2;
            const std::filesystem::path oldest = path_ + "." + std::to_string(max_files_ + 1);
            if (std::filesystem::exists(oldest, ec2)) {
                std::filesystem::remove(oldest, ec2);
            }
        }
        file_.open(path_, std::ios::out | std::ios::trunc);
        bytes_ = 0;
    }

    static std::int64_t existing_size(const std::string& path) {
        std::error_code ec;
        const auto sz = std::filesystem::file_size(path, ec);
        return ec ? 0 : static_cast<std::int64_t>(sz);
    }

    std::ofstream file_;
    std::string path_;
    std::int64_t max_bytes_ = 0;
    int max_files_ = 3;
    std::int64_t bytes_ = 0;
    mutable std::mutex mu_;
    std::deque<std::string> lines_;
};
