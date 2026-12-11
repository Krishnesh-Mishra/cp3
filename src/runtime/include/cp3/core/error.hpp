// =============================================================================
// cp3/core/error.hpp - thrown Error handles and unhandled-rejection reporting.
//
// OWNERSHIP: runtime module. This header is part of the generated-code ABI.
//
// cp3 (v0.2+) follows TypeScript's Error model with one deliberate restriction:
// only `Error` and its subclasses may be thrown. `catch (e)` therefore binds a
// `Ref<Error>` directly; `e.message`, `e.name`, `e.stack` and `e.cause` all
// work without narrowing. The type-erased `Thrown` wrapper remains for Promise
// rejections and for native C++ exceptions crossing the runtime boundary.
//
// CODEGEN CONTRACT (try/catch/throw):
//   * `throw expr`      -> `throw ::cp3::runtime::Thrown::makeError(expr);`
//     (sema has already proved `expr` is an Error handle);
//   * `try { } catch (e) { }`
//        -> `try { ... }
//            catch (...) {
//                 auto e = ::cp3::runtime::Thrown::fromCurrentException()
//                              .asError();
//                 ...
//            }`
//     (a `catch { }` with no binding -- and a binding the handler body
//     provably never references -- omits the `asError` line);
//   * a `catch (...)` for native C++ exceptions from `cpp/` interop should
//     box via `::cp3::runtime::Thrown::fromCurrentException()`.
//
// `finally` is a codegen concern (scope guard, spec §07) - the runtime offers
// no finally primitive.
// =============================================================================
#pragma once

#include <exception>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>

#include "cp3/core/runtime.hpp"
#include "cp3/core/value.hpp"

namespace cp3::runtime {

// Renders a value of any cp3-representable type. Prefers an ADL/overload
// `toString(v)` (the generated classes can provide one), falls back to a
// generic placeholder for un-renderable user types.
template <class T>
std::string renderThrownValue(const T& value) {
    if constexpr (requires { toString(value); }) {
        return toString(value);
    } else {
        return std::string("<value>");
    }
}

// A type-erased thrown value. Copyable, handle-like (copying a `Thrown` copies
// the reference to the boxed value, exactly like a cp3 reference handle).
//
// `Thrown` is what a rejected `Promise` carries (see cp3/async/promise.hpp) and what
// `await` re-throws on a rejected promise, so a plain cp3 `try`/`catch` around
// `await` works unchanged.
class Thrown {
public:
    // The zero/empty case is cp3 `undefined` (throws of `undefined`).
    Thrown() = default;
    explicit Thrown(std::nullptr_t) : kind_(Kind::Null) {}

    // Storage is a manually managed union (see `Storage` below): exactly one
    // member is alive at a time, selected by `kind_` -- the erased
    // `shared_ptr<void>` box, or, for `Kind::Error`, the `Ref<Error>` itself.
    // A thrown `Error` therefore pays no heap box and no separate void
    // control block, and `sizeof(Thrown)` is unchanged (the two handles are
    // the same size, so the union adds no bytes beside the erased box).
    // These special members are the only places that start or end a union
    // member's lifetime; every other member function touches only the member
    // `kind_` selects, under a kind check that short-circuits first. The
    // copy/move ctors start from `Storage`'s default state (an empty boxed
    // member) and destroy it before placement when the source is an Error.
    // `shared_ptr` copies/moves and the member destructors are noexcept, so
    // destroy-then-placement below cannot leave a dead member behind.
    Thrown(const Thrown& other) noexcept
        : kind_(other.kind_), type_(other.type_), render_(other.render_),
          copy_(other.copy_) {
        if (kind_ == Kind::Error) {
            std::destroy_at(&storage_.box_);
            new (&storage_.error_)
                Ref<::cp3::Error>(other.storage_.error_);
        } else {
            storage_.box_ = other.storage_.box_;
        }
    }
    Thrown(Thrown&& other) noexcept
        : kind_(other.kind_), type_(other.type_), render_(other.render_),
          copy_(other.copy_) {
        if (kind_ == Kind::Error) {
            std::destroy_at(&storage_.box_);
            new (&storage_.error_)
                Ref<::cp3::Error>(std::move(other.storage_.error_));
        } else {
            storage_.box_ = std::move(other.storage_.box_);
        }
    }
    Thrown& operator=(const Thrown& other) noexcept {
        if (this == &other) return *this;
        destroyStorage();
        kind_ = other.kind_;
        type_ = other.type_;
        render_ = other.render_;
        copy_ = other.copy_;
        if (kind_ == Kind::Error) {
            new (&storage_.error_)
                Ref<::cp3::Error>(other.storage_.error_);
        } else {
            new (&storage_.box_) std::shared_ptr<void>(other.storage_.box_);
        }
        return *this;
    }
    Thrown& operator=(Thrown&& other) noexcept {
        if (this == &other) return *this;
        destroyStorage();
        kind_ = other.kind_;
        type_ = other.type_;
        render_ = other.render_;
        copy_ = other.copy_;
        if (kind_ == Kind::Error) {
            new (&storage_.error_)
                Ref<::cp3::Error>(std::move(other.storage_.error_));
        } else {
            new (&storage_.box_)
                std::shared_ptr<void>(std::move(other.storage_.box_));
        }
        return *this;
    }
    ~Thrown() { destroyStorage(); }

    // Box a copy of `value`. `T` must be cloneable by `cp3::runtime::clone`.
    template <class T>
    static Thrown make(T value) {
        Thrown t;
        t.kind_ = Kind::Boxed;
        t.type_ = &typeid(T);
        T* raw = new T(std::move(value));
        t.storage_.box_ =
            std::shared_ptr<void>(raw, [](void* p) { delete static_cast<T*>(p); });
        t.render_ = [](const void* p) -> std::string {
            return renderThrownValue(*static_cast<const T*>(p));
        };
        t.copy_ = [](const void* p) -> std::shared_ptr<void> {
            T* copy = new T(cp3::runtime::clone(*static_cast<const T*>(p)));
            return std::shared_ptr<void>(copy, [](void* q) { delete static_cast<T*>(q); });
        };
        return t;
    }

    // Box the current C++ exception (`std::current_exception`), for catch-all
    // sites bridging native exceptions into cp3.
    static Thrown fromCurrentException();

    // Box an Error handle. Every cp3 `throw` uses this entry point, so the box
    // always carries `Ref<::cp3::Error>` and a catch can bind it directly. The
    // handle is stored directly (`Kind::Error`, no heap box/control block);
    // `type()` still reports `typeid(Ref<::cp3::Error>)` and `get<Ref<Error>>()`
    // still yields the stored handle, exactly as the boxed form did.
    static Thrown makeError(Ref<::cp3::Error> error);

    // Normalize whatever this box carries into an Error. A native exception or
    // a legacy boxed string becomes a fresh `Error`; an already-boxed Error
    // handle passes through unchanged. This is what `catch (e)` calls.
    Ref<::cp3::Error> asError() const;

    // True when this carries a boxed value (not the empty/undefined default).
    // Each union member is read only when `kind_` selects it (the `&&`s
    // short-circuit), so the inactive member is never touched.
    bool hasValue() const noexcept {
        return (kind_ == Kind::Boxed && static_cast<bool>(storage_.box_)) ||
               (kind_ == Kind::Error && static_cast<bool>(storage_.error_));
    }

    // True for the empty `Thrown` (cp3 `undefined`).
    bool isEmpty() const noexcept { return !hasValue() && kind_ != Kind::Null; }

    // True when this carries cp3 `null`.
    bool isNull() const noexcept { return kind_ == Kind::Null; }

    // The dynamic type of the boxed value; `typeid(void)` when empty.
    const std::type_info& type() const noexcept {
        return hasValue() && type_ != nullptr ? *type_ : typeid(void);
    }

    // Typed access. Returns nullptr on a type mismatch (so generated code can
    // narrow a union-typed catch binding without a hard failure).
    template <class T>
    const std::remove_cv_t<T>* get() const noexcept {
        using U = std::remove_cv_t<T>;
        if (!hasValue() || type_ == nullptr) {
            return nullptr;
        }
        if (*type_ != typeid(U)) {
            return nullptr;
        }
        if (kind_ == Kind::Error) {
            // The handle lives directly in this object; there is no erased
            // box to point into. Only `Ref<Error>` can match here (the
            // `typeid` check above already passed), and every other `U`
            // is a mismatch -- exactly as the boxed `typeid` dispatch did.
            if constexpr (std::is_same_v<U, Ref<::cp3::Error>>) {
                return &storage_.error_;
            } else {
                return nullptr;
            }
        }
        return static_cast<const U*>(storage_.box_.get());
    }

    // Typed access that never returns null: on a mismatch it throws
    // `std::bad_cast` (an internal codegen bug, not a cp3-level condition).
    template <class T>
    const T& getOrThrow() const {
        const T* p = get<std::remove_cvref_t<T>>();
        if (p == nullptr) {
            throw std::bad_cast();
        }
        return *p;
    }

    // A deep copy of the thrown value (used when a rejection crosses a `worker`
    // boundary; spec §13 requires genuine copies, never shared handles).
    Thrown deepCopy() const {
        if (!hasValue()) {
            Thrown t;
            if (kind_ == Kind::Error) {
                // Keep the storage member matching `kind_` (an empty Error
                // handle), as `type()`/`get()` gate on `hasValue()` first.
                t.storeError(Ref<::cp3::Error>{});
            } else {
                t.kind_ = kind_;
            }
            return t;
        }
        Thrown t;
        t.type_ = type_;
        if (kind_ == Kind::Error) {
            // Documented sharing, preserved from the former erased-box
            // `copy_` lambda in error.cpp: a thrown Error is a reference
            // handle, so a copy copies the handle and shares the Error
            // object -- never a clone -- keeping the dynamic subclass and
            // the handle's identity (`.message`/`.name`/`.stack` reads and
            // `get<Ref<Error>>()` observe the very same Error). The erased
            // `render_`/`copy_` hooks stay null: Error-kind rendering and
            // copying dispatch on `kind_` alone (see `toString()`).
            t.storeError(storage_.error_);
            return t;
        }
        t.kind_ = Kind::Boxed;
        t.storage_.box_ = copy_ ? copy_(storage_.box_.get()) : storage_.box_;
        t.render_ = render_;
        t.copy_ = copy_;
        return t;
    }

    // Human-readable rendering of the thrown value, for diagnostics and for the
    // unhandled-rejection message.
    std::string toString() const;

private:
    enum class Kind { Undefined, Null, Boxed, Error };

    // Manually managed storage: `box_` is alive unless `kind_ == Kind::Error`,
    // in which case `error_` is alive instead. `Storage`'s default ctor
    // starts life as an empty `box_`; its destructor is intentionally empty
    // because `Thrown`'s special members end the active member's lifetime
    // (`destroyStorage`) before the enclosing object (or a reassignment)
    // proceeds. Both members are `shared_ptr`s (16 bytes, 8-byte aligned),
    // so the union is exactly the size of the erased box it replaces.
    union Storage {
        std::shared_ptr<void> box_;
        Ref<::cp3::Error> error_;
        Storage() : box_() {}
        ~Storage() {}
    };

    void destroyStorage() noexcept {
        if (kind_ == Kind::Error) {
            std::destroy_at(&storage_.error_);
        } else {
            std::destroy_at(&storage_.box_);
        }
    }

    // Replace whatever storage currently holds with an Error handle and
    // select the Error kind. Used by `makeError` and `deepCopy`.
    void storeError(Ref<::cp3::Error> error) noexcept {
        destroyStorage();
        new (&storage_.error_) Ref<::cp3::Error>(std::move(error));
        kind_ = Kind::Error;
    }

    Kind kind_ = Kind::Undefined;
    Storage storage_;
    const std::type_info* type_ = nullptr;
    std::string (*render_)(const void*) = nullptr;
    std::shared_ptr<void> (*copy_)(const void*) = nullptr;
};

// Terminate the process because a rejected Promise was never handled
// (DECISIONS D43). Prints a diagnostic-style line to stderr and exits with
// `kUnhandledRejectionExitCode` (declared in cp3/async/promise.hpp).
[[noreturn]] void fatalUnhandledRejection(const Thrown& reason);

// The exit code used for both unhandled rejections and worker failures.
// DECISIONS D43/D36 defer the exact value; this is the single place to change.
inline constexpr int kFailureExitCode = 1;

}  // namespace cp3::runtime
