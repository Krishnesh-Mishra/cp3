#include "cp3/std/network.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>

#include <brotli/encode.h>
#define ZLIB_CONST
#include <zlib.h>

#include "runtime_server_internal.hpp"

namespace cp3::runtime::network {
namespace {

using detail::ResponseImpl;
using detail::ResponseWrite;

enum class Coding { Brotli, Gzip, Deflate, Identity };
constexpr std::array<std::string_view, 4> kNames{"br", "gzip", "deflate", "identity"};

std::string_view trim(std::string_view value) {
    const auto first = value.find_first_not_of(" \t");
    if (first == value.npos) return {};
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

bool equals(std::string_view left, std::string_view right) {
    return left.size() == right.size() &&
        std::equal(left.begin(), left.end(), right.begin(), [](char a, char b) {
            const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
            return lower(a) == lower(b);
        });
}

std::string_view token(std::string_view& list, char delimiter) {
    const auto end = list.find(delimiter);
    const auto value = trim(list.substr(0, end));
    list = end == list.npos ? std::string_view{} : list.substr(end + 1);
    return value;
}

std::size_t codingIndex(std::string_view name) {
    if (equals(name, "x-gzip")) return static_cast<std::size_t>(Coding::Gzip);
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        if (equals(name, kNames[i])) return i;
    }
    return kNames.size();
}

int quality(std::string_view params) {
    while (!params.empty()) {
        auto parameter = token(params, ';');
        if (!equals(token(parameter, '='), "q")) continue;
        parameter = trim(parameter);
        if (parameter.empty() || (parameter.front() != '0' && parameter.front() != '1')) return 0;
        const int whole = parameter.front() - '0';
        if (parameter.size() == 1) return whole * 1000;
        if (parameter[1] != '.' || parameter.size() > 5) return 0;
        int fraction = 0;
        int place = 100;
        for (const char digit : parameter.substr(2)) {
            if (digit < '0' || digit > '9') return 0;
            fraction += (digit - '0') * place;
            place /= 10;
        }
        return whole == 1 && fraction != 0 ? 0 : whole * 1000 + fraction;
    }
    return 1000;
}

Coding negotiate(std::string_view accept, bool present, const CompressionOptions& options) {
    if (!present) return static_cast<Coding>(codingIndex(options.enforceEncoding));
    std::array<int, kNames.size() + 1> ranks{};
    ranks.fill(-1);
    int implicitIdentity = 1000;
    while (!accept.empty()) {
        auto item = token(accept, ',');
        const auto name = token(item, ';');
        if (name.empty()) continue;
        const int q = quality(item);
        if (q > 0) implicitIdentity = std::min(implicitIdentity, q);
        const auto index = codingIndex(name);
        if (index < kNames.size() || name == "*") ranks[index] = std::max(ranks[index], q);
    }
    const int wildcard = ranks.back();
    int best = 0;
    Coding result = Coding::Identity;
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        const auto coding = static_cast<Coding>(i);
        const int q = ranks[i] >= 0 ? ranks[i]
            : wildcard >= 0 ? wildcard : coding == Coding::Identity ? implicitIdentity : 0;
        // An explicit identity preference can beat an encoding. Ties among
        // acceptable encodings use the server's Brotli, gzip, deflate order.
        if (q > best) {
            best = q;
            result = coding;
        }
    }
    return result;
}

std::string_view header(const ResponseImpl& impl, std::string_view name) {
    for (auto it = impl.headers.rbegin(); it != impl.headers.rend(); ++it) {
        if (equals(it->first, name)) return it->second;
    }
    return {};
}

bool compressible(std::string_view type) {
    type = token(type, ';');
    const auto slash = type.find('/');
    if (slash == type.npos) return false;
    const auto family = type.substr(0, slash);
    const auto subtype = type.substr(slash + 1);
    if (equals(family, "text")) return true;
    const auto suffix = subtype.rfind('+');
    if (suffix != subtype.npos &&
        (equals(subtype.substr(suffix), "+json") || equals(subtype.substr(suffix), "+xml"))) return true;
    if (!equals(family, "application")) return false;
    constexpr std::string_view types[] = {
        "json", "xml", "javascript", "ecmascript", "wasm", "graphql", "sql",
        "x-www-form-urlencoded", "x-ndjson", "rtf",
    };
    return std::any_of(std::begin(types), std::end(types),
                       [&](auto candidate) { return equals(subtype, candidate); });
}

bool containsToken(std::string_view list, std::string_view wanted) {
    while (!list.empty()) {
        if (equals(token(list, ','), wanted)) return true;
    }
    return false;
}

void varyEncoding(ResponseImpl& impl) {
    std::string* vary = nullptr;
    for (auto& [name, value] : impl.headers) {
        if (!equals(name, "vary")) continue;
        if (containsToken(value, "*") || containsToken(value, "accept-encoding")) return;
        vary = &value;
    }
    if (!vary) impl.headers.emplace_back("Vary", "Accept-Encoding");
    else {
        if (!vary->empty()) vary->append(", ");
        vary->append("Accept-Encoding");
    }
}

bool noTransform(const ResponseImpl& impl) {
    for (const auto& [name, value] : impl.headers) {
        if (equals(name, "cache-control") && containsToken(value, "no-transform")) return true;
    }
    return false;
}

[[noreturn]] void invalidOptions(const char* message) {
    throw Thrown::makeError(makeRef<RangeError>(std::string("compression: ") + message));
}

[[noreturn]] void encoderFailure() {
    throw Thrown::makeError(makeRef<Error>("HTTP response compression failed"));
}

class Compressor final : public detail::ResponseBodyFilter {
public:
    Compressor(std::shared_ptr<const CompressionOptions> options, HttpRequest& request,
               Coding coding)
        : options_(std::move(options)), request_(&request), coding_(coding) {}

    ~Compressor() override {
        if (zlib_.state) deflateEnd(&zlib_);
        if (brotli_) BrotliEncoderDestroyInstance(brotli_);
    }

    bool prepare(HttpResponse& response, ResponseImpl& impl,
                 std::optional<std::size_t> size) override {
        if (impl.status < 200 || impl.status == 204 || impl.status == 205 || impl.status == 304 ||
            impl.status == 206 || !header(impl, "content-range").empty() || noTransform(impl)) return false;
        if (options_->filter ? !options_->filter(*request_, response)
                             : !compressible(header(impl, "content-type"))) return false;
        varyEncoding(impl);
        const auto encoded = trim(header(impl, "content-encoding"));
        if (coding_ == Coding::Identity || equals(request_->method, "HEAD") ||
            (!encoded.empty() && !equals(encoded, "identity"))) return false;
        if (!size) {
            const auto value = trim(header(impl, "content-length"));
            if (!value.empty()) {
                std::size_t length = 0;
                const auto result = std::from_chars(value.data(), value.data() + value.size(), length);
                if (result.ec == std::errc{} && result.ptr == value.data() + value.size()) size = length;
            }
        }
        if (size && (*size == 0 || *size < options_->threshold)) return false;

        if (coding_ == Coding::Brotli) {
            brotli_ = BrotliEncoderCreateInstance(nullptr, nullptr, nullptr);
            if (!brotli_) encoderFailure();
            BrotliEncoderSetParameter(brotli_, BROTLI_PARAM_QUALITY, 4);
            if (size && *size <= std::numeric_limits<std::uint32_t>::max()) {
                BrotliEncoderSetParameter(brotli_, BROTLI_PARAM_SIZE_HINT,
                                          static_cast<std::uint32_t>(*size));
            }
            for (const auto& [parameter, value] : options_->brotliParams) {
                if (!BrotliEncoderSetParameter(brotli_, static_cast<BrotliEncoderParameter>(parameter), value)) {
                    invalidOptions("invalid Brotli encoder parameter");
                }
            }
        } else {
            // zlib accepts windowBits 8 for deflate by promoting it to 9.
            // Gzip requires the promoted value to be supplied explicitly.
            const int window = coding_ == Coding::Gzip ? 16 + std::max(9, options_->windowBits)
                                                      : options_->windowBits;
            if (deflateInit2(&zlib_, options_->level, Z_DEFLATED, window,
                             options_->memLevel, options_->strategy) != Z_OK) encoderFailure();
        }
        scratch_ = std::make_unique_for_overwrite<unsigned char[]>(options_->chunkSize);
        std::erase_if(impl.headers, [](const auto& entry) {
            return equals(entry.first, "content-encoding");
        });
        for (auto& [name, value] : impl.headers) {
            if (equals(name, "etag") && value.starts_with('"')) value.insert(0, "W/");
        }
        impl.headers.emplace_back("Content-Encoding", kNames[static_cast<std::size_t>(coding_)]);
        return true;
    }

    std::string_view encode(std::string_view input, ResponseWrite operation) override {
        output_.clear();
        if (brotli_) encodeBrotli(input, operation);
        else encodeZlib(input, operation);
        return output_;
    }

private:
    void encodeBrotli(std::string_view input, ResponseWrite operation) {
        const auto op = operation == ResponseWrite::Finish ? BROTLI_OPERATION_FINISH
            : operation == ResponseWrite::Flush ? BROTLI_OPERATION_FLUSH : BROTLI_OPERATION_PROCESS;
        const auto* next = reinterpret_cast<const std::uint8_t*>(input.data());
        std::size_t available = input.size();
        do {
            auto* dest = scratch_.get();
            auto remaining = options_->chunkSize;
            if (!BrotliEncoderCompressStream(brotli_, op, &available, &next,
                                             &remaining, &dest, nullptr)) encoderFailure();
            output_.append(reinterpret_cast<const char*>(scratch_.get()), options_->chunkSize - remaining);
        } while (available != 0 || BrotliEncoderHasMoreOutput(brotli_) ||
                 (op == BROTLI_OPERATION_FINISH && !BrotliEncoderIsFinished(brotli_)));
    }

    void encodeZlib(std::string_view input, ResponseWrite operation) {
        do {
            const auto size = std::min<std::size_t>(input.size(), std::numeric_limits<uInt>::max());
            zlib_.next_in = reinterpret_cast<const Bytef*>(input.data());
            zlib_.avail_in = static_cast<uInt>(size);
            input.remove_prefix(size);
            const int flush = !input.empty() ? Z_NO_FLUSH
                : operation == ResponseWrite::Finish ? Z_FINISH
                : operation == ResponseWrite::Flush ? Z_SYNC_FLUSH : Z_NO_FLUSH;
            int result;
            do {
                zlib_.next_out = scratch_.get();
                zlib_.avail_out = static_cast<uInt>(options_->chunkSize);
                result = deflate(&zlib_, flush);
                if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR) encoderFailure();
                output_.append(reinterpret_cast<const char*>(scratch_.get()),
                               options_->chunkSize - zlib_.avail_out);
            } while (result == Z_OK &&
                     (zlib_.avail_in != 0 || zlib_.avail_out == 0 || flush == Z_FINISH));
            if (flush == Z_FINISH && result != Z_STREAM_END) encoderFailure();
        } while (!input.empty());
    }

    std::shared_ptr<const CompressionOptions> options_;
    HttpRequest* request_;
    Coding coding_;
    z_stream zlib_{};
    BrotliEncoderState* brotli_ = nullptr;
    std::unique_ptr<unsigned char[]> scratch_;
    std::string output_;
};

}  // namespace

std::size_t compressionThreshold(std::string_view value) {
    value = trim(value);
    double number = 0;
    if (value.empty()) invalidOptions("threshold needs a byte count");
    const auto result = std::from_chars(value.data(), value.data() + value.size(), number);
    if (result.ec != std::errc{}) invalidOptions("invalid threshold");
    const auto unit = trim(value.substr(static_cast<std::size_t>(result.ptr - value.data())));
    double multiplier = 1;
    if (equals(unit, "kb")) multiplier = 1024;
    else if (equals(unit, "mb")) multiplier = 1024 * 1024;
    else if (equals(unit, "gb")) multiplier = 1024 * 1024 * 1024;
    else if (equals(unit, "tb")) multiplier = 1099511627776.0;
    else if (!unit.empty() && !equals(unit, "b")) invalidOptions("invalid threshold unit");
    return compressionByteCount(std::floor(number * multiplier));
}

std::size_t compressionByteCount(double value) {
    if (!std::isfinite(value) || value < 0 || value != std::floor(value) ||
        value >= std::ldexp(1.0, std::numeric_limits<std::size_t>::digits)) {
        invalidOptions("expected a nonnegative integer byte count");
    }
    return static_cast<std::size_t>(value);
}

int compressionInteger(double value) {
    if (!std::isfinite(value) || value != std::floor(value) ||
        value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) {
        invalidOptions("expected an integer encoder parameter");
    }
    return static_cast<int>(value);
}

std::uint32_t compressionBrotliValue(double value) {
    if (!std::isfinite(value) || value < 0 || value != std::floor(value) ||
        value > std::numeric_limits<std::uint32_t>::max()) {
        invalidOptions("expected an unsigned 32-bit Brotli parameter");
    }
    return static_cast<std::uint32_t>(value);
}

struct CompressionMiddleware {
    std::shared_ptr<const CompressionOptions> options;

    Promise<void> operator()(HttpRequest& req, HttpResponse& res, Next& next) const {
        if (res.impl_ && !res.impl_->finished && !res.impl_->headStarted && !res.impl_->bodyFilter) {
            const std::string key = "accept-encoding";
            const auto accept = req.headers ? req.headers->get(key) : std::nullopt;
            const auto coding = negotiate(accept ? std::string_view(*accept) : std::string_view{},
                                          accept.has_value(), *options);
            res.impl_->bodyFilter = std::make_unique<Compressor>(options, req, coding);
        }
        return next();
    }
};

MiddlewareFn makeCompressionMiddleware(CompressionOptions options) {
    if (options.chunkSize < 64 || options.chunkSize > std::numeric_limits<uInt>::max() ||
        options.level < -1 || options.level > 9 || options.memLevel < 1 || options.memLevel > 9 ||
        options.strategy < Z_DEFAULT_STRATEGY || options.strategy > Z_FIXED ||
        options.windowBits < 8 || options.windowBits > 15 ||
        codingIndex(options.enforceEncoding) == kNames.size()) {
        invalidOptions("invalid encoder options");
    }
    return CompressionMiddleware{std::make_shared<const CompressionOptions>(std::move(options))};
}

}  // namespace cp3::runtime::network
