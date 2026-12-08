// HTTP server wiring the common contract and Theme 3 (Grading Catalog) routes.
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include <httplib.h>

#include "app.hpp"

namespace {

bool ParsePositiveId(const std::string& raw, int& out_id) {
    if (raw.empty()) {
        return false;
    }
    for (char c : raw) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    try {
        long val = std::stol(raw);
        if (val <= 0 || val > 2000000000L) {
            return false;
        }
        out_id = static_cast<int>(val);
        return true;
    } catch (...) {
        return false;
    }
}

void SendJsonError(httplib::Response& res, int status, const std::string& code, const std::string& msg) {
    res.status = status;
    res.set_content(map_project::ErrorBody(code, msg).dump(), "application/json; charset=utf-8");
}

bool ReadRequiredEnv(const char* name, std::string& out_val) {
    const char* raw = std::getenv(name);
    if (raw == nullptr || *raw == '\0') {
        return false;
    }
    out_val = raw;
    return true;
}

bool IsValidBasicAdminAuth(const httplib::Request& req) {
    std::string admin_user;
    std::string admin_password;
    if (!ReadRequiredEnv("ADMIN_USER", admin_user) || !ReadRequiredEnv("ADMIN_PASSWORD", admin_password)) {
        return false;
    }

    if (!req.has_header("Authorization")) {
        return false;
    }

    const std::string auth_header = req.get_header_value("Authorization");
    const std::string expected_header = "Basic " + map_project::Base64Encode(admin_user + ":" + admin_password);
    return auth_header == expected_header;
}

}  // namespace

int main() {
    using namespace map_project;

    const auto started_at = std::chrono::steady_clock::now();
    Store store;
    httplib::Server server;

    // Common contract routes
    server.Get("/health", [&](const httplib::Request&, httplib::Response& response) {
        response.set_content(HealthBody(started_at).dump(), "application/json; charset=utf-8");
    });

    server.Get("/version", [](const httplib::Request&, httplib::Response& response) {
        response.set_content(VersionBody().dump(), "application/json; charset=utf-8");
    });

    server.Post("/reset", [&](const httplib::Request&, httplib::Response& response) {
        store.Reset();
        response.status = 204;
    });

    server.Get("/", [](const httplib::Request&, httplib::Response& response) {
        response.set_content(HomePage(), "text/html; charset=utf-8");
    });

    // 4.2 Protected admin route: GET /admin/stats
    server.Get("/admin/stats", [&](const httplib::Request& req, httplib::Response& response) {
        if (!IsValidBasicAdminAuth(req)) {
            SendJsonError(response, 401, "unauthorized", "invalid or missing admin credentials");
            return;
        }
        response.status = 200;
        response.set_content(store.GetStats().dump(), "application/json; charset=utf-8");
    });

    // Theme 3: POST /students
    server.Post("/students", [&](const httplib::Request& req, httplib::Response& response) {
        nlohmann::json body;
        try {
            body = nlohmann::json::parse(req.body);
        } catch (...) {
            SendJsonError(response, 400, "validation", "invalid JSON payload");
            return;
        }

        if (!body.is_object() || !body.contains("name") || !body.contains("group") ||
            !body["name"].is_string() || !body["group"].is_string()) {
            SendJsonError(response, 400, "validation", "fields 'name' and 'group' are required strings");
            return;
        }

        std::string name = body["name"].get<std::string>();
        std::string group = body["group"].get<std::string>();
        if (name.empty() || group.empty()) {
            SendJsonError(response, 400, "validation", "fields 'name' and 'group' must not be empty");
            return;
        }

        Student created = store.AddStudent(name, group);
        response.status = 201;
        response.set_content(nlohmann::json(created).dump(), "application/json; charset=utf-8");
    });

    // Theme 3: GET /students
    server.Get("/students", [&](const httplib::Request&, httplib::Response& response) {
        std::vector<Student> students = store.GetAllStudentsOrderedByName();
        response.set_content(nlohmann::json(students).dump(), "application/json; charset=utf-8");
    });

    // Theme 3: POST /grades
    server.Post("/grades", [&](const httplib::Request& req, httplib::Response& response) {
        nlohmann::json body;
        try {
            body = nlohmann::json::parse(req.body);
        } catch (...) {
            SendJsonError(response, 400, "validation", "invalid JSON payload");
            return;
        }

        if (!body.is_object() || !body.contains("student_id") || !body.contains("subject") || !body.contains("grade") ||
            !body["student_id"].is_number_integer() || body["student_id"].is_boolean() ||
            !body["subject"].is_string() ||
            !body["grade"].is_number_integer() || body["grade"].is_boolean()) {
            SendJsonError(response, 400, "validation", "fields 'student_id' (int), 'subject' (string), and 'grade' (int) are required");
            return;
        }

        int student_id = body["student_id"].get<int>();
        std::string subject = body["subject"].get<std::string>();
        int grade_val = body["grade"].get<int>();

        if (subject.empty() || static_cast<int>(subject.size()) > kMaxSubjectLength) {
            SendJsonError(response, 400, "validation", "field 'subject' must be between 1 and 100 characters");
            return;
        }

        if (grade_val < kMinGrade || grade_val > kMaxGrade) {
            SendJsonError(response, 400, "validation", "field 'grade' must be an integer between 1 and 10");
            return;
        }

        if (!store.StudentExists(student_id)) {
            SendJsonError(response, 404, "not_found", "student does not exist");
            return;
        }

        if (store.CountGradesForSubject(student_id, subject) >= kMaxGradesPerSubject) {
            SendJsonError(response, 409, "conflict", "maximum 5 grades per subject allowed for a student");
            return;
        }

        Grade created = store.AddGrade(student_id, subject, grade_val);
        response.status = 201;
        response.set_content(nlohmann::json(created).dump(), "application/json; charset=utf-8");
    });

    // Theme 3: GET /students/{id}/grades
    server.Get(R"(/students/([^/]+)/grades)", [&](const httplib::Request& req, httplib::Response& response) {
        int student_id = 0;
        if (!ParsePositiveId(req.matches[1].str(), student_id)) {
            SendJsonError(response, 400, "validation", "invalid student id");
            return;
        }

        if (!store.StudentExists(student_id)) {
            SendJsonError(response, 404, "not_found", "student does not exist");
            return;
        }

        std::vector<Grade> grades = store.GetStudentGrades(student_id);
        std::optional<double> avg = store.CalculateStudentAverage(student_id);

        nlohmann::json payload = {
            {"grades", grades},
            {"average", avg.has_value() ? nlohmann::json(avg.value()) : nlohmann::json(nullptr)},
        };
        response.set_content(payload.dump(), "application/json; charset=utf-8");
    });

    // Theme 3: GET /report?subject=...
    server.Get("/report", [&](const httplib::Request& req, httplib::Response& response) {
        if (!req.has_param("subject")) {
            SendJsonError(response, 400, "validation", "missing required query parameter 'subject'");
            return;
        }

        std::string subject = req.get_param_value("subject");
        if (subject.empty() || static_cast<int>(subject.size()) > kMaxSubjectLength) {
            SendJsonError(response, 400, "validation", "query parameter 'subject' must be between 1 and 100 characters");
            return;
        }

        std::vector<int> grades = store.GetGradesForSubject(subject);
        if (grades.empty()) {
            nlohmann::json report = {
                {"subject", subject},
                {"average", nullptr},
                {"min", nullptr},
                {"max", nullptr},
                {"count", 0},
            };
            response.set_content(report.dump(), "application/json; charset=utf-8");
            return;
        }

        int sum = 0;
        int min_val = grades.front();
        int max_val = grades.front();
        for (int g : grades) {
            sum += g;
            if (g < min_val) {
                min_val = g;
            }
            if (g > max_val) {
                max_val = g;
            }
        }

        double avg = RoundToTwoDecimals(static_cast<double>(sum) / static_cast<double>(grades.size()));
        nlohmann::json report = {
            {"subject", subject},
            {"average", avg},
            {"min", min_val},
            {"max", max_val},
            {"count", static_cast<int>(grades.size())},
        };
        response.set_content(report.dump(), "application/json; charset=utf-8");
    });

    server.set_error_handler([](const httplib::Request&, httplib::Response& response) {
        if (response.status == 404) {
            response.set_content(ErrorBody("not_found", "route does not exist").dump(),
                                   "application/json; charset=utf-8");
        }
    });

    std::cout << kAppName << " " << kAppVersion << " starting on port 8080" << std::endl;
    if (!server.listen("0.0.0.0", 8080)) {
        std::cerr << "failed to bind port 8080" << std::endl;
        return 1;
    }
    return 0;
}