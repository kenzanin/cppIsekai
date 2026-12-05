#include "image_loader.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#if defined(__has_include)
#if __has_include(<webp/decode.h>)
#define CPPISEKAI_DGUI_HAS_WEBP 1
#include <webp/decode.h>
#endif
#endif

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

namespace dgui {

namespace {

bool is_webp_magic(std::span<const std::uint8_t> bytes) noexcept {
    return bytes.size() >= 12 && std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
           std::memcmp(bytes.data() + 8, "WEBP", 4) == 0;
}

DecodedImage decode_webp(std::span<const std::uint8_t> bytes) {
#ifdef CPPISEKAI_DGUI_HAS_WEBP
    int width = 0;
    int height = 0;
    uint8_t* pixels = WebPDecodeRGBA(bytes.data(), bytes.size(), &width, &height);
    if (pixels == nullptr || width <= 0 || height <= 0) {
        if (pixels != nullptr) {
            WebPFree(pixels);
        }
        return {};
    }
    const std::size_t byte_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U;
    DecodedImage out;
    out.width = width;
    out.height = height;
    out.rgba.assign(pixels, pixels + byte_count);
    WebPFree(pixels);
    return out;
#else
    (void)bytes;
    return {};
#endif
}

DecodedImage decode_stb(std::span<const std::uint8_t> bytes) {
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return {};
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels =
        stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, STBI_rgb_alpha);
    if (pixels == nullptr || width <= 0 || height <= 0) {
        if (pixels != nullptr) {
            stbi_image_free(pixels);
        }
        return {};
    }
    const std::size_t byte_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U;
    DecodedImage out;
    out.width = width;
    out.height = height;
    out.rgba.assign(pixels, pixels + byte_count);
    stbi_image_free(pixels);
    return out;
}

} // namespace

DecodedImage decode_image(std::span<const std::uint8_t> bytes) {
    if (bytes.empty()) {
        return {};
    }
    if (is_webp_magic(bytes)) {
        return decode_webp(bytes);
    }
    return decode_stb(bytes);
}

Texture upload_texture(const DecodedImage& image) {
    if (!image.valid()) {
        return {};
    }
    GLuint tex_id = 0;
    glGenTextures(1, &tex_id);
    if (tex_id == 0) {
        return {};
    }
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 image.rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return Texture{tex_id, image.width, image.height};
}

void destroy_texture(Texture& tex) noexcept {
    if (tex.id != 0) {
        glDeleteTextures(1, &tex.id);
        tex.id = 0;
    }
    tex.width = 0;
    tex.height = 0;
}

TextureCache::TextureCache(HttpClient client, std::size_t worker_count)
    : client_(std::move(client)), wake_fn_([]() { glfwPostEmptyEvent(); }) {
    const std::size_t count = std::max<std::size_t>(1, worker_count);
    workers_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        workers_.emplace_back([this]() { worker_loop(); });
    }
}

TextureCache::TextureCache(std::string base_url, std::size_t worker_count)
    : TextureCache(HttpClient(std::move(base_url)), worker_count) {}

TextureCache::~TextureCache() {
    shutdown();
    if (glfwGetCurrentContext() != nullptr) {
        destroy_gl_resources();
    }
}

Texture TextureCache::get(const std::string& path) {
    std::unique_lock lock(mutex_);
    if (auto it = entries_.find(path); it != entries_.end()) {
        switch (it->second.state) {
        case State::Loaded:
            return it->second.texture;
        case State::Ready:
            return upload_entry_locked(lock, path);
        case State::Pending:
        case State::Failed:
            return {};
        }
    }

    if (stopping_ || path.empty()) {
        return {};
    }

    Entry entry;
    entry.state = State::Pending;
    entry.generation = next_generation_++;
    entries_.emplace(path, std::move(entry));
    fetch_queue_.push_back(path);
    lock.unlock();
    cv_.notify_one();
    return {};
}

std::size_t TextureCache::process_uploads(std::size_t max_per_frame) {
    std::size_t uploaded = 0;
    std::unique_lock lock(mutex_);
    while (uploaded < max_per_frame && !ready_queue_.empty()) {
        std::string path = std::move(ready_queue_.front());
        ready_queue_.pop_front();
        if (upload_entry_locked(lock, path).valid()) {
            ++uploaded;
        }
    }
    return uploaded;
}

bool TextureCache::is_pending(const std::string& path) const {
    std::lock_guard lock(mutex_);
    auto it = entries_.find(path);
    return it != entries_.end() && (it->second.state == State::Pending || it->second.state == State::Ready);
}

bool TextureCache::is_failed(const std::string& path) const {
    std::lock_guard lock(mutex_);
    auto it = entries_.find(path);
    return it != entries_.end() && it->second.state == State::Failed;
}

void TextureCache::set_wake_callback(std::function<void()> wake_fn) {
    std::lock_guard lock(mutex_);
    wake_fn_ = std::move(wake_fn);
}

void TextureCache::invalidate(const std::string& path) {
    Texture to_delete;
    {
        std::lock_guard lock(mutex_);
        auto it = entries_.find(path);
        if (it == entries_.end()) {
            return;
        }
        to_delete = it->second.texture;
        entries_.erase(it);
    }
    if (to_delete.valid() && glfwGetCurrentContext() != nullptr) {
        destroy_texture(to_delete);
    }
}

void TextureCache::retry_failed() {
    std::lock_guard lock(mutex_);
    std::erase_if(entries_, [](const auto& kv) { return kv.second.state == State::Failed; });
}

void TextureCache::destroy_gl_resources() {
    std::vector<Texture> to_delete;
    {
        std::lock_guard lock(mutex_);
        for (auto& [_, entry] : entries_) {
            if (entry.texture.valid()) {
                to_delete.push_back(entry.texture);
                entry.texture = {};
                if (entry.state == State::Loaded) {
                    entry.state = State::Failed;
                }
            }
        }
    }
    for (auto& tex : to_delete) {
        destroy_texture(tex);
    }
}

void TextureCache::clear() {
    std::vector<Texture> to_delete;
    {
        std::lock_guard lock(mutex_);
        fetch_queue_.clear();
        ready_queue_.clear();
        for (auto& [_, entry] : entries_) {
            if (entry.texture.valid()) {
                to_delete.push_back(entry.texture);
            }
        }
        entries_.clear();
    }
    if (glfwGetCurrentContext() != nullptr) {
        for (auto& tex : to_delete) {
            destroy_texture(tex);
        }
    }
}

void TextureCache::shutdown() {
    {
        std::lock_guard lock(mutex_);
        if (stopping_) {
            return;
        }
        stopping_ = true;
        fetch_queue_.clear();
        ready_queue_.clear();
    }
    cv_.notify_all();
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers_.clear();
}

void TextureCache::worker_loop() {
    for (;;) {
        std::string path;
        std::uint64_t generation = 0;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this]() { return stopping_ || !fetch_queue_.empty(); });
            if (stopping_) {
                return;
            }
            path = std::move(fetch_queue_.front());
            fetch_queue_.pop_front();
            auto it = entries_.find(path);
            if (it == entries_.end() || it->second.state != State::Pending) {
                continue;
            }
            generation = it->second.generation;
        }

        const HttpResponse resp = client_.get(path);
        DecodedImage decoded;
        if (resp.ok()) {
            decoded = decode_image(resp.body);
        }

        std::function<void()> wake;
        {
            std::lock_guard lock(mutex_);
            if (stopping_) {
                return;
            }
            auto it = entries_.find(path);
            if (it == entries_.end() || it->second.generation != generation || it->second.state != State::Pending) {
                continue;
            }
            if (decoded.valid()) {
                it->second.decoded = std::move(decoded);
                it->second.state = State::Ready;
                ready_queue_.push_back(path);
                wake = wake_fn_;
            } else {
                it->second.state = State::Failed;
            }
        }
        if (wake) {
            wake();
        }
    }
}

Texture TextureCache::upload_entry_locked(std::unique_lock<std::mutex>& lock, const std::string& path) {
    auto it = entries_.find(path);
    if (it == entries_.end() || it->second.state != State::Ready) {
        return {};
    }
    DecodedImage img = std::move(it->second.decoded);
    it->second.decoded = {};
    const std::uint64_t generation = it->second.generation;
    lock.unlock();

    Texture tex = upload_texture(img);

    lock.lock();
    it = entries_.find(path);
    if (it != entries_.end() && it->second.generation == generation && it->second.state == State::Ready) {
        if (tex.valid()) {
            it->second.texture = tex;
            it->second.state = State::Loaded;
            return tex;
        }
        it->second.state = State::Failed;
        return {};
    }
    if (tex.valid()) {
        destroy_texture(tex);
    }
    return {};
}

} // namespace dgui
