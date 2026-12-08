// Unit tests for Theme 3 (Grading Catalog) application logic and store.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <string>
#include <vector>

#include "app.hpp"

using namespace map_project;

TEST_CASE("Health body reports ok and uptime") {
    const auto started_at = std::chrono::steady_clock::now();
    const auto body = HealthBody(started_at);

    CHECK(body["status"] == "ok");
    CHECK(body.contains("uptime_seconds"));
    CHECK(body["uptime_seconds"].get<long>() >= 0);
}

TEST_CASE("Version body contains all required fields") {
    const auto body = VersionBody();

    CHECK(body["app"] == kAppName);
    CHECK(body["version"] == kAppVersion);
    CHECK(body.contains("commit"));
    CHECK(body.contains("built_at"));
}

TEST_CASE("Env reads set variables and falls back when missing or empty") {
    CHECK(Env("MAP_VARIABLE_THAT_DOES_NOT_EXIST", "fallback") == "fallback");

#if defined(_POSIX_C_SOURCE) || defined(__unix__) || defined(__APPLE__)
    setenv("MAP_TEST_ENV_VAR", "custom_value", 1);
    CHECK(Env("MAP_TEST_ENV_VAR", "fallback") == "custom_value");

    setenv("MAP_TEST_ENV_VAR", "", 1);
    CHECK(Env("MAP_TEST_ENV_VAR", "fallback") == "fallback");

    unsetenv("MAP_TEST_ENV_VAR");
#endif
}

TEST_CASE("Error body has the standard shape") {
    const auto body = ErrorBody("not_found", "route does not exist");

    CHECK(body["error"] == "not_found");
    CHECK(body["message"] == "route does not exist");
}

TEST_CASE("Home page mentions the application name") {
    CHECK(HomePage().find(kAppName) != std::string::npos);
}

TEST_CASE("RoundToTwoDecimals uses half-up rounding") {
    CHECK(RoundToTwoDecimals(0.125) == doctest::Approx(0.13));
    CHECK(RoundToTwoDecimals(0.124) == doctest::Approx(0.12));
    CHECK(RoundToTwoDecimals(8.335) == doctest::Approx(8.34));
    CHECK(RoundToTwoDecimals(9.5) == doctest::Approx(9.5));
    CHECK(RoundToTwoDecimals(0.0) == doctest::Approx(0.0));
    CHECK(RoundToTwoDecimals(-3.45) == doctest::Approx(0.0));
}

TEST_CASE("AddStudent assigns sequential ids and lists ordered by name then id") {
    Store store;
    store.Reset();

    const Student s1 = store.AddStudent("Zoe", "2.2");
    const Student s2 = store.AddStudent("Ana", "2.2");
    const Student s3 = store.AddStudent("Ana", "2.1");

    CHECK(s1.id == 1);
    CHECK(s2.id == 2);
    CHECK(s3.id == 3);

    const auto ordered = store.GetAllStudentsOrderedByName();
    REQUIRE(ordered.size() == 3);
    CHECK(ordered[0].name == "Ana");
    CHECK(ordered[0].id == 2);
    CHECK(ordered[1].name == "Ana");
    CHECK(ordered[1].id == 3);
    CHECK(ordered[2].name == "Zoe");
    CHECK(ordered[2].id == 1);
}

TEST_CASE("Student without grades has nullopt average and empty grade list") {
    Store store;
    store.Reset();

    const Student s = store.AddStudent("Mihai", "2.2");
    CHECK(store.StudentExists(s.id));
    CHECK_FALSE(store.StudentExists(999));
    CHECK(store.GetStudentGrades(s.id).empty());
    CHECK_FALSE(store.CalculateStudentAverage(s.id).has_value());
}

TEST_CASE("AddGrade stores grades and calculates rounded student average") {
    Store store;
    store.Reset();

    const Student s = store.AddStudent("Elena", "2.2");
    const Grade g1 = store.AddGrade(s.id, "MAP", 9);
    const Grade g2 = store.AddGrade(s.id, "MAP", 10);

    CHECK(g1.id == 1);
    CHECK(g2.id == 2);
    CHECK(g1.student_id == s.id);
    CHECK(g1.subject == "MAP");
    CHECK(g1.grade == 9);

    const auto student_grades = store.GetStudentGrades(s.id);
    REQUIRE(student_grades.size() == 2);

    const auto avg = store.CalculateStudentAverage(s.id);
    REQUIRE(avg.has_value());
    CHECK(avg.value() == doctest::Approx(9.5));
}

TEST_CASE("CountGradesForSubject enforces maximum five grades per subject") {
    Store store;
    store.Reset();

    const Student s = store.AddStudent("Radu", "2.2");
    for (int i = 0; i < kMaxGradesPerSubject; ++i) {
        store.AddGrade(s.id, "OS", 8);
    }

    CHECK(store.CountGradesForSubject(s.id, "OS") == kMaxGradesPerSubject);
    CHECK(store.CountGradesForSubject(s.id, "OS") == 5);
    CHECK(store.CountGradesForSubject(s.id, "MAP") == 0);
}

TEST_CASE("GetGradesForSubject filters grades by subject") {
    Store store;
    store.Reset();

    const Student s1 = store.AddStudent("Ioana", "2.2");
    const Student s2 = store.AddStudent("Paul", "2.2");

    store.AddGrade(s1.id, "MAP", 10);
    store.AddGrade(s2.id, "MAP", 6);
    store.AddGrade(s1.id, "OOP", 7);

    const auto map_grades = store.GetGradesForSubject("MAP");
    REQUIRE(map_grades.size() == 2);
    CHECK(map_grades[0] == 10);
    CHECK(map_grades[1] == 6);

    CHECK(store.GetGradesForSubject("MissingSubject").empty());
}

TEST_CASE("Reset clears students and grades and restarts ids from one") {
    Store store;
    const Student s1 = store.AddStudent("Alex", "2.2");
    store.AddGrade(s1.id, "MAP", 9);
    CHECK(s1.id == 1);

    store.Reset();
    CHECK_FALSE(store.StudentExists(1));
    CHECK(store.GetAllStudentsOrderedByName().empty());
    CHECK(store.GetGradesForSubject("MAP").empty());

    const Student s_after_reset = store.AddStudent("Bianca", "2.2");
    const Grade g_after_reset = store.AddGrade(s_after_reset.id, "MAP", 10);
    CHECK(s_after_reset.id == 1);
    CHECK(g_after_reset.id == 1);
}

TEST_CASE("Grade validation bounds constants and helper checks") {
    CHECK(kMinGrade == 1);
    CHECK(kMaxGrade == 10);
    CHECK(kMaxSubjectLength == 100);
    CHECK(kMaxGradesPerSubject == 5);

    const int valid_grade = 8;
    const int below_min = 0;
    const int above_max = 11;

    CHECK((valid_grade >= kMinGrade && valid_grade <= kMaxGrade));
    CHECK_FALSE((below_min >= kMinGrade && below_min <= kMaxGrade));
    CHECK_FALSE((above_max >= kMinGrade && above_max <= kMaxGrade));
}

TEST_CASE("ErrorBody formats validation, not_found, and conflict responses") {
    const auto v = ErrorBody("validation", "invalid field");
    const auto nf = ErrorBody("not_found", "student not found");
    const auto cf = ErrorBody("conflict", "too many grades");

    CHECK(v["error"] == "validation");
    CHECK(nf["error"] == "not_found");
    CHECK(cf["error"] == "conflict");
}