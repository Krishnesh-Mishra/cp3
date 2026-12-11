// =============================================================================
// cp3/src/core/error.cpp - thrown-value boxing and unhandled-rejection reporting.
// =============================================================================
#include "cp3/core/error.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace cp3::runtime {

Thrown Thrown::makeError(Ref<::cp3::Error> error) {
    if (!error) error = makeRef<::cp3::Error>();
    Thrown t;
    // Store the handle directly: no `new Ref<Error>` heap box and no separate
    // `shared_ptr<void>` control block on the throw path. `type_` keeps the
    // historical `typeid(Ref<Error>)` so `type()`/`get<T>()` dispatch is
    // unchanged, and the erased `render_`/`copy_` hooks are not needed --
    // `toString()`/`deepCopy()` dispatch on `Kind::Error` instead.
    // Sharing is unchanged from the former boxed form (see the `copy_`
    // lambda this replaces, and `deepCopy()` in error.hpp): copying a thrown
    // Error copies the handle and shares the Error object, keeping the
    // dynamic subclass and the handle's identity intact.
    t.storeError(std::move(error));
    t.type_ = &typeid(Ref<::cp3::Error>);
    return t;
}

Ref<::cp3::Error> Thrown::asError() const {
    // `get<Ref<Error>>()` dispatches both kinds: the direct Error handle and
    // a legacy erased box holding a `Ref<Error>`, unchanged.
    if (const auto* boxed = get<Ref<::cp3::Error>>()) {
        if (*boxed) return *boxed;
    }
    // A native exception / legacy boxed value has no Error object yet. Give it
    // the closest honest representation instead of losing the message.
    std::string message = toString();
    if (message == "undefined" || message == "null" || message == "<value>") {
        message.clear();
    }
    return makeRef<::cp3::Error>(std::move(message));
}

Thrown Thrown::fromCurrentException() {
    try {
        throw;
    } catch (const Thrown& thrown) {
        return thrown;
    } catch (const ::cp3::Error& error) {
        return Thrown::makeError(makeRef<::cp3::Error>(error));
    } catch (const std::exception& ex) {
        return Thrown::makeError(makeRef<::cp3::Error>(std::string(ex.what())));
    } catch (...) {
        return Thrown::makeError(
            makeRef<::cp3::Error>(std::string("unknown exception")));
    }
}

std::string Thrown::toString() const {
    if (const auto* boxed = get<Ref<::cp3::Error>>()) {
        if (*boxed) return (*boxed)->toString();
    }
    if (isEmpty()) {
        return "undefined";
    }
    if (isNull()) {
        return "null";
    }
    // Only the generic boxed kind carries an erased box to render; the
    // `kind_` check short-circuits before `storage_.box_` is touched, so the
    // Error member is never read through the inactive union arm.
    if (kind_ == Kind::Boxed && render_ != nullptr && storage_.box_) {
        return render_(storage_.box_.get());
    }
    return "<value>";
}

void fatalUnhandledRejection(const Thrown& reason) {
    // C stdio, not std::cerr: see the print/println note in core/runtime.cpp.
    // stderr is unbuffered by default and is flushed explicitly anyway, which
    // is exactly std::cerr's contract.
    const std::string line =
        "cp3: error: unhandled promise rejection: " + reason.toString() + '\n';
    std::fwrite(line.data(), 1, line.size(), stderr);
    std::fflush(stderr);
    std::exit(kFailureExitCode);
}

}  // namespace cp3::runtime
