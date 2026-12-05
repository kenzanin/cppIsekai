#pragma once

#include <httplib.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace dgui {

/**
 * \brief HTTP response status code and body returned by HttpClient calls.
 */
struct HttpResponse {
    int status = 0;
    std::string body;

    /**
     * \brief Return true if the HTTP status code is in the 2xx success range.
     */
    [[nodiscard]] bool ok() const noexcept { return status >= 200 && status < 300; }
};

/**
 * \brief Thread-safe wrapper around httplib::Client targeting a single daemon base URL.
 */
class HttpClient {
public:
    /**
     * \brief Construct a client targeting the given base URL (e.g. "http://127.0.0.1:8090").
     */
    explicit HttpClient(std::string base_url = "http://127.0.0.1:8090") {
        endpoint_->url = normalize_base_url(std::move(base_url));
    }

    /**
     * \brief Configure connection, read, and write timeouts for future requests.
     */
    void set_timeouts(std::chrono::seconds connect_timeout, std::chrono::seconds read_timeout,
                      std::chrono::seconds write_timeout) noexcept {
        connect_timeout_ = connect_timeout;
        read_timeout_ = read_timeout;
        write_timeout_ = write_timeout;
    }

    /**
     * \brief Return the normalized base URL configured for this client.
     */
    [[nodiscard]] std::string base_url() const {
        std::lock_guard lock(endpoint_->mutex);
        return endpoint_->url;
    }

    /**
     * \brief Retarget this client at a new daemon base URL (safe while requests run).
     */
    void set_base_url(std::string url) {
        std::lock_guard lock(endpoint_->mutex);
        endpoint_->url = normalize_base_url(std::move(url));
    }

    /**
     * \brief Perform an HTTP GET request for the given request path (including query string).
     */
    [[nodiscard]] HttpResponse get(const std::string& path) const {
        httplib::Client cli(base_url());
        configure(cli);
        return to_response(cli.Get(path));
    }

    /**
     * \brief Perform an HTTP POST request with an application/json body.
     */
    [[nodiscard]] HttpResponse post_json(const std::string& path, const std::string& body) const {
        httplib::Client cli(base_url());
        configure(cli);
        return to_response(cli.Post(path, body, "application/json"));
    }

    /**
     * \brief Perform an HTTP POST request with URL-encoded form parameters.
     */
    [[nodiscard]] HttpResponse post_form(const std::string& path, const httplib::Params& params) const {
        httplib::Client cli(base_url());
        configure(cli);
        return to_response(cli.Post(path, params));
    }

private:
    static std::string normalize_base_url(std::string url) {
        while (url.size() > 1 && url.back() == '/') {
            url.pop_back();
        }
        return url;
    }

    void configure(httplib::Client& cli) const {
        cli.set_connection_timeout(connect_timeout_.count(), 0);
        cli.set_read_timeout(read_timeout_.count(), 0);
        cli.set_write_timeout(write_timeout_.count(), 0);
    }

    static HttpResponse to_response(httplib::Result&& res) {
        if (!res) {
            return {};
        }
        return HttpResponse{res->status, std::move(res->body)};
    }

    // Copies share one endpoint, so a retarget is visible to every worker thread
    // already holding a client (no torn std::string, no rebuild of the cache).
    struct Endpoint {
        std::mutex mutex;
        std::string url;
    };

    std::shared_ptr<Endpoint> endpoint_ = std::make_shared<Endpoint>();
    std::chrono::seconds connect_timeout_{5};
    std::chrono::seconds read_timeout_{30};
    std::chrono::seconds write_timeout_{10};
};

} // namespace dgui
