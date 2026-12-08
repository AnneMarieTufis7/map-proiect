#ifndef MAP_PROJECT_APP_HPP_
#define MAP_PROJECT_APP_HPP_

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace map_project {

inline constexpr const char* kAppName = "grading_catalog";
inline constexpr const char* kAppVersion = "1.0.0";

inline constexpr int kMinGrade = 1;
inline constexpr int kMaxGrade = 10;
inline constexpr int kMaxSubjectLength = 100;
inline constexpr int kMaxGradesPerSubject = 5;

struct Student {
    int id{0};
    std::string name;
    std::string group;
};

inline void to_json(nlohmann::json& j, const Student& s) {
    j = nlohmann::json{
        {"id", s.id},
        {"name", s.name},
        {"group", s.group},
    };
}

struct Grade {
    int id{0};
    int student_id{0};
    std::string subject;
    int grade{0};
};

inline void to_json(nlohmann::json& j, const Grade& g) {
    j = nlohmann::json{
        {"id", g.id},
        {"student_id", g.student_id},
        {"subject", g.subject},
        {"grade", g.grade},
    };
}

inline std::string Env(const std::string& name, const std::string& fallback) {
    const char* val = std::getenv(name.c_str());
    if (val == nullptr || *val == '\0') {
        return fallback;
    }
    return std::string(val);
}

inline double RoundToTwoDecimals(double value) {
    if (value <= 0.0) {
        return 0.0;
    }
    return std::round(value * 100.0) / 100.0;
}

inline std::string Base64Encode(const std::string& input) {
    static const char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0;
    int valb = -6;
    for (unsigned char c : input) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(kTable[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) {
        out.push_back(kTable[((val << 8) >> (valb + 8)) & 0x3F]);
    }
    while (out.size() % 4 != 0) {
        out.push_back('=');
    }
    return out;
}

inline nlohmann::json HealthBody(std::chrono::steady_clock::time_point started_at) {
    const auto now = std::chrono::steady_clock::now();
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now - started_at).count();
    return nlohmann::json{
        {"status", "ok"},
        {"uptime_seconds", seconds},
    };
}

inline nlohmann::json VersionBody() {
    return nlohmann::json{
        {"app", kAppName},
        {"version", kAppVersion},
        {"commit", Env("APP_COMMIT", "dev")},
        {"built_at", Env("APP_BUILT_AT", "unknown")},
    };
}

inline nlohmann::json ErrorBody(const std::string& error_code, const std::string& message) {
    return nlohmann::json{
        {"error", error_code},
        {"message", message},
    };
}

inline std::string HomePage() {
    return "<!DOCTYPE html><html><head><title>" + std::string(kAppName) +
           "</title></head><body><h1>" + std::string(kAppName) +
           "</h1><p>Service is running.</p></body></html>";
}

class Store {
public:
    void Reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        students_.clear();
        grades_.clear();
        next_student_id_ = 1;
        next_grade_id_ = 1;
    }

    Student AddStudent(const std::string& name, const std::string& group) {
        std::lock_guard<std::mutex> lock(mutex_);
        Student s{next_student_id_++, name, group};
        students_.push_back(s);
        return s;
    }

    bool StudentExists(int student_id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return FindStudentUnlocked(student_id) != nullptr;
    }

    std::vector<Student> GetAllStudentsOrderedByName() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<Student> result = students_;
        std::sort(result.begin(), result.end(), [](const Student& a, const Student& b) {
            if (a.name != b.name) {
                return a.name < b.name;
            }
            return a.id < b.id;
        });
        return result;
    }

    Grade AddGrade(int student_id, const std::string& subject, int grade_val) {
        std::lock_guard<std::mutex> lock(mutex_);
        Grade g{next_grade_id_++, student_id, subject, grade_val};
        grades_.push_back(g);
        return g;
    }

    int CountGradesForSubject(int student_id, const std::string& subject) const {
        std::lock_guard<std::mutex> lock(mutex_);
        int count = 0;
        for (const auto& g : grades_) {
            if (g.student_id == student_id && g.subject == subject) {
                count++;
            }
        }
        return count;
    }

    std::vector<Grade> GetStudentGrades(int student_id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<Grade> result;
        for (const auto& g : grades_) {
            if (g.student_id == student_id) {
                result.push_back(g);
            }
        }
        return result;
    }

    std::optional<double> CalculateStudentAverage(int student_id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        int sum = 0;
        int count = 0;
        for (const auto& g : grades_) {
            if (g.student_id == student_id) {
                sum += g.grade;
                count++;
            }
        }
        if (count == 0) {
            return std::nullopt;
        }
        return RoundToTwoDecimals(static_cast<double>(sum) / static_cast<double>(count));
    }

    std::vector<int> GetGradesForSubject(const std::string& subject) const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<int> result;
        for (const auto& g : grades_) {
            if (g.subject == subject) {
                result.push_back(g.grade);
            }
        }
        return result;
    }

    nlohmann::json GetStats() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return nlohmann::json{
            {"total_students", static_cast<int>(students_.size())},
            {"total_grades", static_cast<int>(grades_.size())},
        };
    }

private:
    const Student* FindStudentUnlocked(int id) const {
        for (const auto& s : students_) {
            if (s.id == id) {
                return &s;
            }
        }
        return nullptr;
    }

    mutable std::mutex mutex_;
    std::vector<Student> students_;
    std::vector<Grade> grades_;
    int next_student_id_{1};
    int next_grade_id_{1};
};

}  // namespace map_project

#endif  // MAP_PROJECT_APP_HPP_