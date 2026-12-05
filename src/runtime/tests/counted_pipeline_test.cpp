#include "harness.hpp"

#include <cstdint>
#include <limits>
#include <string>

#include "cp3/core/checked.hpp"
#include "cp3/typed_array.hpp"

namespace {

using cp3::runtime::Thrown;
using cp3::runtime::rangeMapFilterReduce;
namespace checked = cp3::runtime::checked;

template <class Body>
std::string thrownMessage(Body body) {
    try {
        body();
        return {};
    } catch (const Thrown& error) {
        return error.asError()->message;
    }
}

void testEarlierPhasesWin() {
    const auto divide = [](std::int64_t value) {
        return checked::div<std::int64_t>(10, 2 - value);
    };
    const auto keep = [](std::int64_t value) { return value > 0; };
    const auto add = [](std::int64_t acc, std::int64_t value) {
        return checked::add<std::int64_t>(acc, value);
    };
    constexpr std::int64_t max = (std::numeric_limits<std::int64_t>::max)();
    CP3_CHECK_EQ(thrownMessage([&] {
        rangeMapFilterReduce<std::int64_t>(1, 3, divide, keep, add, max);
    }), std::string("integer division by zero"));
    CP3_CHECK_EQ(thrownMessage([&] {
        rangeMapFilterReduce<std::int64_t>(1, 3,
            [](std::int64_t value) { return value; },
            [&](std::int64_t value) { return divide(value) > 0; }, add, max);
    }), std::string("integer division by zero"));
    CP3_CHECK_EQ(thrownMessage([&] {
        rangeMapFilterReduce<std::int64_t>(1, 3, divide,
            [&](std::int64_t value) { return checked::mul<std::int64_t>(value, max) > 0; },
            add, max);
    }), std::string("integer division by zero"));
}

}  // namespace

int main() {
    testEarlierPhasesWin();
    return cp3test::summary("counted_pipeline");
}
