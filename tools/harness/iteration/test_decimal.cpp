#include "decimal.hpp"
#include <cassert>
#include <string>

/// <summary>Compare the consumed bytes, error and exact IEEE result with host libstdc++.</summary>
void CheckDecimal(const std::string& text) {
    const char* first = text.data();
    const char* last = first + text.size();
    double expected = 42.5;
    double actual = expected;
    auto host = std::from_chars(first, last, expected, std::chars_format::general);
    auto ee = ee_decimal::ParseDecimalDoubleWithoutFromChars(first, last, actual);
    assert(host.ptr == ee.ptr);
    assert(host.ec == ee.ec);
    assert(std::memcmp(&expected, &actual, sizeof(double)) == 0);
}

/// <summary>Cover syntax, rounding, subnormal boundaries and extreme exponents.</summary>
int main() {
    for (const char* text : {"", ".", "-", "+2", "1e+", "-0.00", ".5", "20.", "15.7xyz",
            "-1.9e9999", "1e-9999", "9007199254740993", "9007199254740995",
            "5e-324", "2.4703282292062327e-324", "2.2250738585072014e-308",
            "1.7976931348623157e308", "1.7976931348623159e308"}) {
        CheckDecimal(text);
    }
    CheckDecimal("1." + std::string(1000, '0') + "1");
    for (int exponent = -350; exponent <= 330; ++exponent) {
        CheckDecimal("-3.141592653589793238462e" + std::to_string(exponent));
    }
}
