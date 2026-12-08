// Pure application logic and in-memory store for Theme 3 (Grading Catalog).
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace map_project {

inline constexpr const char* kAppName = "map-project";
inline constexpr const char* kAppVersion = "0.1.0";
inline constexpr int kMaxGrade = 10;
inline constexpr int kMinGrade = 1;
inline constexpr int kMaxSubjectLength = 100;
inline constexpr int kMaxGradesPerSubject = 5;

inline std::string Env(const char* key, const std::string& fallback) {
    const char* value = std::getenv(key);
    return (value == nullptr || *value == '\0') ? fallback : std::string(value);
}

struct Student {
    int id = 0;
    std::string name;
    std::string group;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Student, id, name, group)

struct Grade {
    int id = 0;
    int student_id = 0;
    std::string subject;
    int grade = 0;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Grade, id, student_id, subject, grade)

// Rounds a non-negative value to 2 decimal places using half-up rounding.
inline double RoundToTwoDecimals(double value) {
    if (value <= 0.0) {
        return 0.0;
    }
    constexpr double kEps = 1e-9;
    return std::floor(value * 100.0 + 0.5 + kEps) / 100.0;
}

class Store {
public:
    void Reset() {
        std::lock_guard<std::mutex> guard(mutex_);
        next_student_id_ = 1;
        next_grade_id_ = 1;
        students_.clear();
        grades_.clear();
    }

    Student AddStudent(const std::string& name, const std::string& group) {
        std::lock_guard<std::mutex> guard(mutex_);
        Student student;
        student.id = next_student_id_++;
        student.name = name;
        student.group = group;
        students_[student.id] = student;
        return student;
    }

    bool StudentExists(int id) {
        std::lock_guard<std::mutex> guard(mutex_);
        return students_.find(id) != students_.end();
    }

    std::vector<Student> GetAllStudentsOrderedByName() {
        std::lock_guard<std::mutex> guard(mutex_);
        std::vector<Student> result;
        result.reserve(students_.size());
        for (const auto& pair : students_) {
            result.push_back(pair.second);
        }
        std::sort(result.begin(), result.end(), [](const Student& a, const Student& b) {
            if (a.name == b.name) {
                return a.id < b.id;
            }
            return a.name < b.name;
        });
        return result;
    }

    int CountGradesForSubject(int student_id, const std::string& subject) {
        std::lock_guard<std::mutex> guard(mutex_);
        int count = 0;
        for (const auto& g : grades_) {
            if (g.student_id == student_id && g.subject == subject) {
                ++count;
            }
        }
        return count;
    }

    Grade AddGrade(int student_id, const std::string& subject, int grade_value) {
        std::lock_guard<std::mutex> guard(mutex_);
        Grade item;
        item.id = next_grade_id_++;
        item.student_id = student_id;
        item.subject = subject;
        item.grade = grade_value;
        grades_.push_back(item);
        return item;
    }

    std::vector<Grade> GetStudentGrades(int student_id) {
        std::lock_guard<std::mutex> guard(mutex_);
        std::vector<Grade> result;
        for (const auto& g : grades_) {
            if (g.student_id == student_id) {
                result.push_back(g);
            }
        }
        return result;
    }

    std::optional<double> CalculateStudentAverage(int student_id) {
        std::lock_guard<std::mutex> guard(mutex_);
        double sum = 0.0;
        int count = 0;
        for (const auto& g : grades_) {
            if (g.student_id == student_id) {
                sum += static_cast<double>(g.grade);
                ++count;
            }
        }
        if (count == 0) {
            return std::nullopt;
        }
        return RoundToTwoDecimals(sum / static_cast<double>(count));
    }

    std::vector<int> GetGradesForSubject(const std::string& subject) {
        std::lock_guard<std::mutex> guard(mutex_);
        std::vector<int> result;
        for (const auto& g : grades_) {
            if (g.subject == subject) {
                result.push_back(g.grade);
            }
        }
        return result;
    }

private:
    std::mutex mutex_;
    int next_student_id_ = 1;
    int next_grade_id_ = 1;
    std::map<int, Student> students_;
    std::vector<Grade> grades_;
};

inline long UptimeSeconds(std::chrono::steady_clock::time_point started_at) {
    const auto elapsed = std::chrono::steady_clock::now() - started_at;
    return std::chrono::duration_cast<std::chrono::seconds>(elapsed).count();
}

inline nlohmann::json HealthBody(std::chrono::steady_clock::time_point started_at) {
    return {{"status", "ok"}, {"uptime_seconds", UptimeSeconds(started_at)}};
}

inline nlohmann::json VersionBody() {
    return {
        {"app", kAppName},
        {"version", kAppVersion},
        {"commit", Env("APP_COMMIT", "dev")},
        {"built_at", Env("APP_BUILT_AT", "unknown")},
    };
}

inline nlohmann::json ErrorBody(const std::string& code, const std::string& message) {
    return {{"error", code}, {"message", message}};
}

inline std::string HomePage() {
    return std::string(R"(<!DOCTYPE html>
<html lang="ro"><head><meta charset="utf-8"><title>)") + kAppName + R"(</title></head>
<body>
<h1>)" + kAppName + R"(</h1>
<p>Author: Tufis Anne-Marie, group 2.2</p>
<p>Theme: 3</p>
<p>Version: )" + kAppVersion + ", commit " + Env("APP_COMMIT", "dev") + R"(</p>
</body></html>)";
}

}  // namespace map_project