#pragma once

#include "http_client.hpp"

#include <GL/gl.h>
#include <GLFW/glfw3.h>

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace dgui {

/**
 * \brief CPU-side RGBA8 pixel buffer decoded from PNG, JPEG, or WebP bytes.
 */
struct DecodedImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;

    /**
     * \brief Return true if dimensions are positive and the buffer matches RGBA8 size.
     */
    [[nodiscard]] bool valid() const noexcept {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U;
    }
};

/**
 * \brief OpenGL 2D texture handle and its pixel dimensions.
 */
struct Texture {
    GLuint id = 0;
    int width = 0;
    int height = 0;

    /**
     * \brief Return true if this struct holds a non-zero OpenGL texture handle.
     */
    [[nodiscard]] bool valid() const noexcept { return id != 0; }
};

/**
 * \brief Decode PNG, JPEG, or WebP image bytes into RGBA8 pixel data.
 */
[[nodiscard]] DecodedImage decode_image(std::span<const std::uint8_t> bytes);

/**
 * \brief Decode PNG, JPEG, or WebP image bytes from a string_view into RGBA8 pixel data.
 */
[[nodiscard]] inline DecodedImage decode_image(std::string_view bytes) {
    return decode_image(
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
}

/**
 * \brief Upload a decoded RGBA8 image to an OpenGL 2D texture with linear filtering.
 * \note Must be called on the thread with the active OpenGL context.
 */
[[nodiscard]] Texture upload_texture(const DecodedImage& image);

/**
 * \brief Delete the OpenGL texture if valid and reset the handle to zero.
 * \note Must be called on the thread with the active OpenGL context.
 */
void destroy_texture(Texture& tex) noexcept;

/**
 * \brief Thread-safe asynchronous HTTP image fetcher and OpenGL texture cache.
 *
 * Worker threads fetch and decode images via HttpClient and notify the main thread
 * via glfwPostEmptyEvent() so glfwWaitEvents() wakes up. Texture uploads occur on
 * the main OpenGL thread in process_uploads() or on-demand in get().
 */
class TextureCache {
public:
    /**
     * \brief Construct a texture cache using an existing HttpClient configuration.
     */
    explicit TextureCache(HttpClient client, std::size_t worker_count = 2);

    /**
     * \brief Construct a texture cache targeting the given daemon base URL.
     */
    explicit TextureCache(std::string base_url = "http://127.0.0.1:8090", std::size_t worker_count = 2);

    TextureCache(const TextureCache&) = delete;
    TextureCache& operator=(const TextureCache&) = delete;
    TextureCache(TextureCache&&) = delete;
    TextureCache& operator=(TextureCache&&) = delete;

    /**
     * \brief Stop worker threads and release any GL textures if a context is current.
     */
    ~TextureCache();

    /**
     * \brief Look up a cached texture by HTTP path, scheduling an async fetch if absent.
     * \note Must be called from the main OpenGL thread. Returns an invalid Texture until ready.
     */
    [[nodiscard]] Texture get(const std::string& path);

    /**
     * \brief Upload up to max_per_frame decoded textures waiting from worker threads.
     * \note Must be called from the main OpenGL thread. Returns the number uploaded.
     */
    std::size_t process_uploads(std::size_t max_per_frame = 8);

    /**
     * \brief Return true if the given path is currently queued or decoding.
     */
    [[nodiscard]] bool is_pending(const std::string& path) const;

    /**
     * \brief Return true if fetching or decoding the given path failed.
     */
    [[nodiscard]] bool is_failed(const std::string& path) const;

    /**
     * \brief Override the wake callback invoked when a decoded image is ready (defaults to glfwPostEmptyEvent).
     */
    void set_wake_callback(std::function<void()> wake_fn);

    /**
     * \brief Evict a single path and delete its OpenGL texture if a GL context is current.
     */
    void invalidate(const std::string& path);

    /**
     * \brief Remove failed entries so subsequent get() calls retry fetching them.
     */
    void retry_failed();

    /**
     * \brief Delete all OpenGL textures owned by the cache (must be called on GL thread before context teardown).
     */
    void destroy_gl_resources();

    /**
     * \brief Clear all cached entries and pending queues, deleting GL textures if a context is current.
     */
    void clear();

    /**
     * \brief Stop and join all background worker threads.
     */
    void shutdown();

private:
    enum class State {
        Pending,
        Ready,
        Loaded,
        Failed,
    };

    struct Entry {
        State state = State::Pending;
        std::uint64_t generation = 0;
        DecodedImage decoded;
        Texture texture;
    };

    void worker_loop();
    Texture upload_entry_locked(std::unique_lock<std::mutex>& lock, const std::string& path);

    HttpClient client_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stopping_ = false;
    std::uint64_t next_generation_ = 1;
    std::function<void()> wake_fn_;
    std::unordered_map<std::string, Entry> entries_;
    std::deque<std::string> fetch_queue_;
    std::deque<std::string> ready_queue_;
    std::vector<std::thread> workers_;
};

} // namespace dgui
