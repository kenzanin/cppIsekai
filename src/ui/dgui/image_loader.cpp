#include <vips/vips.h>
#include "image_loader.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

// AVIF and JPEG-XL decode through libvips (already linked for the cache
// transcode): stb has no AVIF and no JPEG-XL, so a cache set to avif|jxl would
// otherwise render as a broken cover.
#include "core/cache/transcode.hpp"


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

// ISO-BMFF: bytes 4..8 spell "ftyp", then the major brand and compatible
// brands follow. libvips writes major brand "avif", but encoders may declare
// "mif1" and list avif later, so scan the brand box instead of one slot.
bool is_avif_magic(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() < 16 || std::memcmp(bytes.data() + 4, "ftyp", 4) != 0) {
        return false;
    }
    const std::size_t limit = std::min<std::size_t>(bytes.size(), 64);
    for (std::size_t i = 8; i + 4 <= limit; ++i) {
        if (std::memcmp(bytes.data() + i, "avif", 4) == 0 || std::memcmp(bytes.data() + i, "avis", 4) == 0) {
            return true;
        }
    }
    return false;
}

// JPEG-XL: vips_jxlsave_buffer writes the ISO-BMFF container (signature box
// "JXL " + 0D0A870A), while foreign files may be the bare codestream
// (FF0AFF0A). Both must route here -- the container is what our own cache
// produces, so matching only the codestream would miss every cached page.
bool is_jxl_magic(std::span<const std::uint8_t> bytes) noexcept {
    static constexpr std::uint8_t kContainer[12] = {0x00, 0x00, 0x00, 0x0C, 0x4A, 0x58,
                                                    0x4C, 0x20, 0x0D, 0x0A, 0x87, 0x0A};
    static constexpr std::uint8_t kCodestream[12] = {0xFF, 0x0A, 0xFF, 0x0A, 0x00, 0x00,
                                                     0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    return bytes.size() >= 12 && (std::memcmp(bytes.data(), kContainer, 12) == 0 ||
                                  std::memcmp(bytes.data(), kCodestream, 12) == 0);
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

DecodedImage decode_vips(std::span<const std::uint8_t> bytes) {
    if (!cache::vips_ready() || bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return {};
    }
    VipsImage* img = vips_image_new_from_buffer(reinterpret_cast<const char*>(bytes.data()), bytes.size(), "", nullptr);
    if (img == nullptr) {
        return {};
    }
    VipsImage* rgba = nullptr;
    if (vips_colourspace(img, &rgba, VIPS_INTERPRETATION_sRGB, nullptr) != 0) {
        g_object_unref(img);
        return {};
    }
    g_object_unref(img);
    VipsImage* opaque = rgba;
    if (vips_image_get_bands(rgba) == 3 && vips_addalpha(rgba, &opaque, nullptr) == 0) {
        g_object_unref(rgba);
    }
    DecodedImage out;
    if (vips_image_get_bands(opaque) == 4) {
        void* buf = vips_image_write_to_memory(opaque, nullptr);
        if (buf != nullptr) {
            out.width = vips_image_get_width(opaque);
            out.height = vips_image_get_height(opaque);
            if (out.width > 0 && out.height > 0) {
                const auto count = static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4U;
                const auto* bytes_out = static_cast<const std::uint8_t*>(buf);
                out.rgba.assign(bytes_out, bytes_out + count);
            }
            g_free(buf);
        }
    }
    g_object_unref(opaque);
    return out;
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
    if (is_avif_magic(bytes) || is_jxl_magic(bytes)) {
        return decode_vips(bytes);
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
