// =============================================================================
// cp3/core/function_value.hpp - Fn<Sig>: 24-byte fat-pointer function value
// (list item #19, design (b), runtime-only groundwork).
//
// Layout (64-bit): { std::shared_ptr<void> env_; Ret (*tramp_)(void*, Args...); }
// = 16B + 8B = 24B, vs std::function's 32B on libstdc++ (16B SBO). No vtable,
// no small-buffer optimization: every lambda/callable conversion heap-allocates
// its environment via make_shared (stateless lambdas included); a
// function-pointer conversion allocates only the shared_ptr control block.
//
// STATUS: groundwork only. Nothing spells Fn<...> in generated code yet (the
// codegen spelling in type_classify.cpp is still std::function<...>); this
// header exists so the future switch lane can adopt the spelling deliberately.
//
// SEMANTIC DIVERGENCE from std::function (intended, JS-correct): copies of an
// Fn share one environment object, so mutable capture state is SHARED across
// copies - incrementing through one copy is visible through every other copy
// (and through a std::function converted from it, which captures an Fn copy).
// std::function instead snapshots the callable into each copy, so copies have
// independent mutable state. This is not a silent change today: nothing spells
// Fn yet. It takes effect only when the codegen spelling switches.
//
// Function pointers (JS identity): converting function pointers with the same
// address yields equal Fn values. The pointer's bits are stored directly as
// env_.get() (bit-copy via memcpy - the portable spelling of
// reinterpret_cast<void*>(fp), which is not portable to every compiler) in a
// shared_ptr<void> with an empty deleter: it owns nothing and never deletes,
// which is safe because function pointers have static storage duration. A
// single fnptr trampoline per signature recovers the pointer from the env bits,
// so same-address conversions also share the trampoline pointer. Equality is
// (env_.get(), tramp_) pair identity. Note the shared_ptr(ptr, deleter) form
// still allocates a control block per distinct conversion object.
//
// Not supported in v1: member pointers / member-function pointers (excluded by
// the converting constructor), noexcept signatures Fn<Ret(Args...) noexcept>
// (a distinct type that hits the primary-template static_assert), and
// std::function-style target<T>() introspection (the env is shared, so a
// target pointer would alias across copies anyway).
// =============================================================================
#ifndef CP3_RUNTIME_CORE_FUNCTION_VALUE_HPP
#define CP3_RUNTIME_CORE_FUNCTION_VALUE_HPP
#pragma once

#include <cstddef>
#include <cstring>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace cp3::runtime {

// Primary template: only a function signature Ret(Args...) is accepted.
// The dependent-false static_assert fires on any other instantiation
// (e.g. Fn<int>, Fn<void(int) const>, Fn<void(int) noexcept>).
template <class Sig>
class Fn {
    template <class T>
    struct always_false : std::false_type {};
    static_assert(always_false<Sig>::value,
                  "cp3::runtime::Fn<Sig> requires a function signature "
                  "Ret(Args...) (no const/noexcept qualifier in v1)");
};

template <class Ret, class... Args>
class Fn<Ret(Args...)> {
    // Layout is exactly env_ + tramp_ (no vtable, no extra members): 24B on
    // 64-bit. sizeof(Fn) cannot be asserted here (incomplete inside its own
    // body); external static_asserts verify the 24B size per instantiation.

    // A plain callable (lambda, functor, plain function via its pointer is
    // handled by the dedicated ctor) invocable as decay_t<F>& with Args...
    // returning a Ret-compatible value. Excludes Fn itself, nullptr_t,
    // member pointers, function pointers/types (dedicated ctor), and
    // anything not invocable.
    template <class F>
    using invocable_callable = std::bool_constant<
        !std::is_same_v<std::decay_t<F>, Fn> &&
        !std::is_same_v<std::decay_t<F>, std::nullptr_t> &&
        !std::is_member_pointer_v<std::decay_t<F>> &&
        !std::is_member_function_pointer_v<std::decay_t<F>> &&
        !std::is_function_v<std::decay_t<F>> &&
        !(std::is_pointer_v<std::decay_t<F>> &&
          std::is_function_v<std::remove_pointer_t<std::decay_t<F>>>) &&
        std::is_invocable_r_v<Ret, std::decay_t<F>&, Args...>>;

    // Callable trampoline: env_ points at the decayed callable object.
    // The cast yields a non-const pointer, so mutable lambdas work and their
    // state lives in the shared environment (see divergence note above).
    template <class Callable>
    static Ret callableTrampoline(void* env, Args... args) {
        auto* callable = static_cast<Callable*>(env);
        if constexpr (std::is_void_v<Ret>) {
            (*callable)(std::forward<Args>(args)...);
        } else {
            return (*callable)(std::forward<Args>(args)...);
        }
    }

    // Function-pointer trampoline: env_ holds the function pointer's bits.
    // One instantiation per signature, shared by every function pointer of
    // that signature (identity then rides entirely on the env bits).
    static Ret fnptrTrampoline(void* env, Args... args) {
        using FP = Ret (*)(Args...);
        static_assert(sizeof(FP) == sizeof(void*),
                      "Fn<Sig> function-pointer storage requires function "
                      "pointers and object pointers to have the same size");
        FP fp = nullptr;
        std::memcpy(&fp, &env, sizeof(fp));
        if constexpr (std::is_void_v<Ret>) {
            fp(std::forward<Args>(args)...);
        } else {
            return fp(std::forward<Args>(args)...);
        }
    }

public:
    Fn() noexcept = default;
    Fn(std::nullptr_t) noexcept {}

    // Function pointer: env_ holds the pointer bits under an empty deleter.
    Fn(Ret (*fp)(Args...)) : tramp_(fp ? &fnptrTrampoline : nullptr) {
        if (fp) {
            static_assert(sizeof(fp) == sizeof(void*),
                          "Fn<Sig> function-pointer storage requires function "
                          "pointers and object pointers to have the same size");
            void* bits = nullptr;
            std::memcpy(&bits, &fp, sizeof(bits));
            env_ = std::shared_ptr<void>(bits, [](void*) noexcept {});
        }
    }

    // Any plain callable: decayed and heap-stored via make_shared; the
    // converting constructor to shared_ptr<void> preserves the deleter.
    template <class F,
              std::enable_if_t<invocable_callable<F>::value, int> = 0>
    Fn(F&& f) : tramp_(&callableTrampoline<std::decay_t<F>>) {
        auto holder = std::make_shared<std::decay_t<F>>(std::forward<F>(f));
        env_ = std::shared_ptr<void>(holder);
    }

    Fn(const Fn&) = default;
    Fn& operator=(const Fn&) = default;

    // Moved-from is empty: both members are explicitly cleared (a scalar
    // tramp_ would otherwise survive a defaulted move unchanged).
    Fn(Fn&& other) noexcept
        : env_(std::move(other.env_)), tramp_(other.tramp_) {
        other.env_.reset();
        other.tramp_ = nullptr;
    }
    Fn& operator=(Fn&& other) noexcept {
        if (this != &other) {
            env_ = std::move(other.env_);
            tramp_ = other.tramp_;
            other.env_.reset();
            other.tramp_ = nullptr;
        }
        return *this;
    }

    Fn& operator=(std::nullptr_t) noexcept {
        env_.reset();
        tramp_ = nullptr;
        return *this;
    }

    Fn& operator=(Ret (*fp)(Args...)) {
        Fn tmp(fp);
        swap(tmp);
        return *this;
    }

    template <class F,
              std::enable_if_t<invocable_callable<F>::value, int> = 0>
    Fn& operator=(F&& f) {
        Fn tmp(std::forward<F>(f));
        swap(tmp);
        return *this;
    }

    Ret operator()(Args... args) const {
        if (!tramp_) throw std::bad_function_call();
        return tramp_(env_.get(), std::forward<Args>(args)...);
    }

    explicit operator bool() const noexcept { return tramp_ != nullptr; }

    // Cold path for stdlib boundaries that still spell std::function<Sig>.
    // Note: std::function's own templated constructor accepts any invocable,
    // Fn included, and wins direct-initialization over this operator (better
    // conversion sequence) - so std::function<Sig>(fn) wraps an Fn copy
    // directly (shared env preserved; an empty Fn becomes a non-empty
    // std::function whose call rethrows std::bad_function_call). This
    // operator serves contexts that select a user conversion explicitly
    // (member-call syntax, or a switch-lane helper that must preserve
    // emptiness as bool==false) and returns a truly empty std::function
    // for an empty Fn. Either path shares the environment.
    explicit operator std::function<Ret(Args...)>() const {
        if (!tramp_) return std::function<Ret(Args...)>{};
        return std::function<Ret(Args...)>(*this);
    }

    // Identity: env_.get() + trampoline pair. Same-address function-pointer
    // conversions are equal (bits + the one per-signature trampoline);
    // copies of a callable conversion are equal; distinct conversions of
    // equal-but-separate callables are not (same as std::function).
    bool operator==(const Fn& other) const noexcept {
        return tramp_ == other.tramp_ && env_.get() == other.env_.get();
    }
    bool operator!=(const Fn& other) const noexcept { return !(*this == other); }

    bool operator==(std::nullptr_t) const noexcept { return tramp_ == nullptr; }
    bool operator!=(std::nullptr_t) const noexcept { return tramp_ != nullptr; }

    friend bool operator==(std::nullptr_t, const Fn& fn) noexcept { return !fn; }
    friend bool operator!=(std::nullptr_t, const Fn& fn) noexcept {
        return static_cast<bool>(fn);
    }

    void swap(Fn& other) noexcept {
        using std::swap;
        swap(env_, other.env_);
        swap(tramp_, other.tramp_);
    }
    friend void swap(Fn& a, Fn& b) noexcept { a.swap(b); }

private:
    std::shared_ptr<void> env_;
    Ret (*tramp_)(void*, Args...) = nullptr;
};

}  // namespace cp3::runtime

#endif  // CP3_RUNTIME_CORE_FUNCTION_VALUE_HPP
