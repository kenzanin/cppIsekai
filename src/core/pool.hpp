#pragma once

/** \file pool.hpp
 *  \brief Core pool hop: run one callable on a worker pool and block for it.
 *  Transport-independent (no HTTP), so domain code can use it without
 *  pulling the crow layer. */

#include <BS_thread_pool.hpp>

#include <future>
#include <memory>
#include <utility>

#include <spdlog/spdlog.h>

namespace core {

/** \brief One hop onto a worker pool, caller blocks on the future.
 *
 * Every database call runs on the single db worker, which owns the one
 * connection. Same wrapper serves the plugin pool. Rethrows worker
 * exceptions on the caller thread after logging. */
template <class Fn> auto on_pool(BS::thread_pool<>& pool, Fn fn) -> decltype(fn()) {
    auto done = std::make_shared<std::promise<decltype(fn())>>();
    pool.detach_task([done, fn = std::move(fn)] {
        try {
            done->set_value(fn());
        } catch (...) {
            done->set_exception(std::current_exception()); // release the waiting future either way
        }
    });
    try {
        return done->get_future().get();
    } catch (const std::exception& e) {
        spdlog::error("on_pool failed: {}", e.what());
        throw;
    }
}

} // namespace core
