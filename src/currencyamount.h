#pragma once

#include <cmath>
#include <optional>

namespace CurrencyAmount {

inline bool validRate(double rublesPerDollar)
{
    return std::isfinite(rublesPerDollar) && rublesPerDollar > 0.0;
}

inline std::optional<double> toDollars(double rubles, double rublesPerDollar)
{
    if (!std::isfinite(rubles) || !validRate(rublesPerDollar))
        return std::nullopt;
    const double usd = rubles / rublesPerDollar;
    return std::isfinite(usd) ? std::optional<double>(usd) : std::nullopt;
}

} // namespace CurrencyAmount
