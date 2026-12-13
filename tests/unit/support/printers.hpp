#pragma once

// Teaches Catch2 how to print fauxchange value types, so a failed assertion shows
// "100.50000000 == 100.51000000" instead of "{?} == {?}".

#include "common/clock.hpp"
#include "common/fixed_point.hpp"

#include <catch2/catch_tostring.hpp>

#include <string>

namespace Catch {

template <class Tag>
struct StringMaker<fauxchange::Fixed<Tag>> {
  static std::string convert(fauxchange::Fixed<Tag> value) { return value.to_string(); }
};

template <>
struct StringMaker<fauxchange::Timestamp> {
  static std::string convert(fauxchange::Timestamp value) {
    return std::to_string(value.micros) + "us";
  }
};

template <>
struct StringMaker<fauxchange::DecimalError> {
  static std::string convert(fauxchange::DecimalError value) {
    return std::string(fauxchange::to_string(value));
  }
};

}  // namespace Catch
