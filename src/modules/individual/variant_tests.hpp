#pragma once
#include <string>
#include <vector>
#include <cmath>
#include "variant_mine.hpp"

namespace TaskVariant {
struct TestCase {
    std::string name, group;
    bool ok;
};

inline std::vector<TestCase> run_variant_tests() {
    std::vector<TestCase> tests;
    auto body = [](const std::string& rev, const std::string& years,
                   const std::string& roy, const std::string& disc,
                   const std::string& risk) {
        return "{\"additional_revenue\":" + rev + ",\"useful_life\":" + years +
               ",\"royalty_rate\":" + roy + ",\"discount_rate\":" + disc +
               ",\"risk_factor\":" + risk + "}";
    };
    auto check = [&](const std::string& name, const std::string& group,
                     const std::string& json, bool valid) {
        auto in = parse(json);
        bool ok = validate(in).empty() == valid;
        if (ok && valid) {
            auto out = calculate(in);
            // Independent closed-form annuity formula.
            long double a = in.revenue * in.royalty * (1 - in.risk);
            long double n = a * (1 - std::pow(1.L + in.discount,
                                           -in.years)) / in.discount;
            auto near = [](long double a, long double b) {
                return std::fabs(a-b) <= .011L + std::fabs(b)*1e-14L;
            };
            ok = near(out.npv,n) && near(out.value,n*(1-in.risk)) &&
                 near(out.royalty_percent,100*in.royalty) &&
                 out.years == in.years;
            if (name == "control_1")
                ok = ok && to_json(out) ==
                    "{\"ip_value\":\"Стоимость ИС: 278622.83\","
                    "\"royalty_rate\":\"Ставка роялти: 15.0%\","
                    "\"valuation_period\":\"Период оценки: 5 лет\","
                    "\"npv\":\"Чистая приведенная стоимость: 398032.61\"}";
        }
        tests.push_back({name,group,ok});
    };
    // All JSON decimal literals use a leading zero.
    const std::string base = body("1000000","5","0.15","0.1","0.3");
    check("control_1","correct",base,true);
    check("control_2","correct",body("500000","7","0.12","0.08","0.25"),true);
    check("zero_revenue","boundary",body("0","5","0.15","0.1","0.3"),true);
    check("max_revenue","boundary",body("1e12","5","0.15","0.1","0.3"),true);
    check("min_years","boundary",body("1000000","1","0.15","0.1","0.3"),true);
    check("max_years","boundary",body("1000000","50","0.15","0.1","0.3"),true);
    check("min_royalty","boundary",body("1000000","5","0.01","0.1","0.3"),true);
    check("max_royalty","boundary",body("1000000","5","0.5","0.1","0.3"),true);
    check("min_discount","boundary",body("1000000","5","0.15","0.01","0.3"),true);
    check("max_discount","boundary",body("1000000","5","0.15","1","0.3"),true);
    check("min_risk","boundary",body("1000000","5","0.15","0.1","0.1"),true);
    check("max_risk","boundary",body("1000000","5","0.15","0.1","1"),true);
    check("negative_revenue","invalid",body("-1","5","0.15","0.1","0.3"),false);
    check("fractional_years","invalid",body("1000000","2.5","0.15","0.1","0.3"),false);
    check("invalid_royalty","invalid",body("1000000","5","0.51","0.1","0.3"),false);
    check("invalid_discount","invalid",body("1000000","5","0.15","0","0.3"),false);
    check("invalid_risk","invalid",body("1000000","5","0.15","0.1","0.09"),false);
    check("missing_field","incomplete",
          "{\"additional_revenue\":1000000,\"useful_life\":5,"
          "\"royalty_rate\":0.15,\"discount_rate\":0.1}",false);
    check("string_number","invalid",body("1000000","5","\"0.15\"","0.1","0.3"),false);
    check("malformed_json","incomplete",base.substr(0,base.size()-1),false);
    return tests;
}
} // namespace TaskVariant
