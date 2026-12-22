#pragma once
#include <array>
#include <cmath>
#include <iomanip>
#include <locale>
#include <regex>
#include <sstream>
#include <string>

namespace TaskVariant {
struct Input {
    double revenue{}, years{}, royalty{}, discount{}, risk{};
    std::string parse_error;
};
struct Output {
    double value{}, royalty_percent{}, npv{};
    int years{};
};

inline Input parse(const std::string& body) {
    Input in;
    const std::array<std::string, 5> names = {
        "additional_revenue", "useful_life", "royalty_rate",
        "discount_rate", "risk_factor"};
    std::array<double*, 5> dest = {&in.revenue, &in.years,
        &in.royalty, &in.discount, &in.risk};
    std::array<bool, 5> seen{};
    size_t p = 0;
    auto ws = [&]() {
        while (p < body.size() &&
               std::string(" \t\r\n").find(body[p]) !=
                   std::string::npos) ++p;
    };
    auto take = [&](char ch) {
        ws();
        if (p < body.size() && body[p] == ch) {
            ++p; return true;
        }
        return false;
    };
    auto fail = [&](const std::string& msg) {
        in.parse_error = msg; return in;
    };
    static const std::regex number(
        R"(-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?)");
    if (!take('{')) return fail("JSON object required");
    if (!take('}')) {
        for (;;) {
            if (!take('"')) return fail("field name required");
            auto end = body.find('"', p);
            if (end == std::string::npos)
                return fail("unterminated field name");
            auto key = body.substr(p, end - p);
            p = end + 1;
            size_t i = 0;
            while (i < names.size() && names[i] != key) ++i;
            if (i == names.size()) return fail("unknown field");
            if (seen[i]) return fail("duplicate field: " + key);
            if (!take(':')) return fail("colon required");
            ws();
            // Limit the numeric token before regex processing.
            auto last = body.find_first_of(" \t\r\n,}", p);
            if (last == std::string::npos) last = body.size();
            if (last - p > 128) return fail(key + " number is too long");
            auto token = body.substr(p, last - p);
            if (!std::regex_match(token, number))
                return fail(key + " must be a number");
            std::istringstream s(token);
            s.imbue(std::locale::classic());
            double x{};
            if (!(s >> x) || !std::isfinite(x))
                return fail(key + " must be finite");
            p = last;
            *dest[i] = x;
            seen[i] = true;
            if (take('}')) break;
            if (!take(',')) return fail("comma required");
        }
    }
    ws();
    if (p != body.size()) return fail("trailing characters");
    for (size_t i = 0; i < names.size(); ++i)
        if (!seen[i]) return fail("missing field: " + names[i]);
    return in;
}

inline std::string validate(const Input& in) {
    if (!in.parse_error.empty()) return in.parse_error;
    auto range = [](double x, double lo, double hi) {
        return std::isfinite(x) && x >= lo && x <= hi;
    };
    if (!range(in.revenue, 0, 1e12))
        return "additional_revenue must be in [0, 1e12]";
    if (!range(in.years, 1, 50) || std::floor(in.years) != in.years)
        return "useful_life must be an integer in [1, 50]";
    if (!range(in.royalty, .01, .5))
        return "royalty_rate must be in [0.01, 0.5]";
    if (!range(in.discount, .01, 1))
        return "discount_rate must be in [0.01, 1]";
    if (!range(in.risk, .1, 1))
        return "risk_factor must be in [0.1, 1]";
    return {};
}

inline Output calculate(const Input& in) {
    const double annual = in.revenue * in.royalty * (1 - in.risk);
    Output out{};
    out.years = static_cast<int>(in.years);
    out.royalty_percent = 100 * in.royalty;
    double factor = 1;
    for (int t = 1; t <= out.years; ++t) {
        factor /= 1 + in.discount;
        out.npv += annual * factor;
    }
    out.value = out.npv * (1 - in.risk);
    return out;
}

inline std::string to_json(const Output& out) {
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s << std::fixed << std::setprecision(2)
      << "{\"ip_value\":\"Стоимость ИС: " << out.value
      << "\",\"royalty_rate\":\"Ставка роялти: "
      << std::setprecision(1) << out.royalty_percent
      << "%\",\"valuation_period\":\"Период оценки: "
      << out.years << " лет\",\"npv\":\"Чистая приведенная стоимость: "
      << std::setprecision(2) << out.npv << "\"}";
    return s.str();
}
} // namespace TaskVariant
