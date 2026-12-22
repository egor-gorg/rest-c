#pragma once
// REST adapter for variant 111.
#include <algorithm>
#include <string>
#include "../../lib/httplib.h"
#include "../../database.hpp"
#include "../../json.hpp"
#include "../../routes/auth.hpp"
#include "variant_mine.hpp"
#include "variant_tests.hpp"

namespace Individual {
    using namespace std;
    using namespace httplib;

    inline string test_report() {
        auto tests = TaskVariant::run_variant_tests();
        int passed = 0;
        JArr cases;
        for (size_t i = 0; i < tests.size(); ++i) {
            if (tests[i].ok) ++passed;
            JObj o;
            o.int_("tc_id", static_cast<long long>(i + 1));
            o.str("group", tests[i].group);
            o.str("name", tests[i].name);
            o.str("status", tests[i].ok ? "PASSED" : "FAILED");
            cases.add(o.str());
        }
        int total = static_cast<int>(tests.size());
        JObj rep;
        rep.str("module", "Variant 111: Intellectual property valuation");
        rep.str("status", passed == total ? "success" : "failed");
        rep.int_("total_tests", total);
        rep.int_("passed", passed);
        rep.int_("failed", total - passed);
        rep.raw("test_cases", cases.str());
        return rep.str();
    }

    inline void init_routes(Server& svr) {
        svr.Post("/api/v1.1/works/calc-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }
            auto in = TaskVariant::parse(req.body);
            string err = TaskVariant::validate(in);
            if (!err.empty()) {
                write_log("VALIDATION", "calc-individual: " + err);
                JObj o; o.str("error", err);
                res.status = 400;
                res.set_content(o.str(), "application/json; charset=utf-8");
                return;
            }
            string result = TaskVariant::to_json(TaskVariant::calculate(in));
            if (!db_run("INSERT INTO works (user_id,datetime,input_json,result_json) "
                        "VALUES (?,?,?,?);",
                        {to_string(uid), now_iso(), req.body, result})) {
                res.status = 500; return;
            }
            res.set_content(result, "application/json; charset=utf-8");
        });

        svr.Get("/api/v1.1/works/history-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }
            int limit = MAX_HISTORY_LIMIT;
            if (req.has_param("limit")) {
                try { limit = clamp(stoi(req.get_param_value("limit")), 1, limit); }
                catch (...) { res.status = 400; return; }
            }
            JArr arr;
            for (auto& r : db_all(
                "SELECT id,datetime,input_json,result_json FROM works "
                "WHERE user_id=? AND result_json LIKE '%\"ip_value\"%' "
                "ORDER BY id DESC LIMIT ?;", {to_string(uid), to_string(limit)})) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("datetime", r[1]);
                o.raw("input", r[2]);
                o.raw("result", r[3]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json; charset=utf-8");
        });

        svr.Get("/api/v1.1/admin/run-tests-individual", [](const Request& req, Response& res) {
            string role, name;
            if (!Auth::auth(req, role, name)) { res.status = 401; return; }
            if (!Auth::admin(role)) { res.status = 403; return; }
            res.set_content(test_report(), "application/json; charset=utf-8");
        });
    }
}
