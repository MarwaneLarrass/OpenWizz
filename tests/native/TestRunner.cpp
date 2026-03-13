// ============================================================================
// TestRunner.cpp - Main Entry Point for Test Suite Execution
// OpenWizz Profile Migration Tool
//
// Usage:
//   TestRunner.exe                     - Run all tests
//   TestRunner.exe --category security - Run security tests only
//   TestRunner.exe --test E2E_CompleteRoundTrip - Run single test
//   TestRunner.exe --list              - List all available tests
//   TestRunner.exe --help              - Show help
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../../src/native/include/MigrationTestSuite.hpp"
#include "../../src/native/include/Logging.hpp"

#include <Windows.h>
#include <iostream>
#include <string>
#include <vector>
#include <iomanip>
#include <io.h>
#include <fcntl.h>
#include <algorithm>
#include <format>

using namespace MigrationTool;
using namespace MigrationTool::Tests;

// ============================================================================
// Console Helpers
// ============================================================================

void SetConsoleColor(WORD color) {
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(hConsole, color);
}

void ResetConsoleColor() {
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
}

void PrintColored(const std::wstring& text, WORD color) {
    SetConsoleColor(color);
    std::wcout << text;
    ResetConsoleColor();
}

void PrintHeader() {
    std::wcout << L"\n";
    PrintColored(L"??????????????????????????????????????????????????????????????????????????????\n", 
                 FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    PrintColored(L"?                     OPENWIZZ MIGRATION TEST SUITE                          ?\n",
                 FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    PrintColored(L"?                        Profile Migration Validator                         ?\n",
                 FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    PrintColored(L"??????????????????????????????????????????????????????????????????????????????\n",
                 FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    std::wcout << L"\n";
}

void PrintHelp() {
    std::wcout << L"Usage: TestRunner.exe [options]\n\n";
    std::wcout << L"Options:\n";
    std::wcout << L"  --help, -h              Show this help message\n";
    std::wcout << L"  --list, -l              List all available tests\n";
    std::wcout << L"  --category <cat>        Run tests of specific category\n";
    std::wcout << L"                          Categories: unit, integration, e2e, performance, security, stress\n";
    std::wcout << L"  --test <name>           Run a single test by name\n";
    std::wcout << L"  --tag <tag>             Run tests with specific tag\n";
    std::wcout << L"  --output <path>         Save report to file\n";
    std::wcout << L"  --html                  Generate HTML report (use with --output)\n";
    std::wcout << L"  --verbose, -v           Verbose output\n";
    std::wcout << L"  --no-cleanup            Don't cleanup test artifacts\n";
    std::wcout << L"  --e2e                   Include end-to-end tests (creates test users)\n";
    std::wcout << L"  --perf                  Include performance tests\n";
    std::wcout << L"  --stress                Include stress tests\n";
    std::wcout << L"  --all, -a               Run ALL tests (e2e + perf + stress)\n";
    std::wcout << L"\nExamples:\n";
    std::wcout << L"  TestRunner.exe                                  # Run all standard tests\n";
    std::wcout << L"  TestRunner.exe --e2e                            # Run standard + E2E tests\n";
    std::wcout << L"  TestRunner.exe --category security              # Run security tests\n";
    std::wcout << L"  TestRunner.exe --test E2E_CompleteRoundTrip     # Run specific test\n";
    std::wcout << L"  TestRunner.exe --tag export                     # Run tests tagged 'export'\n";
    std::wcout << L"  TestRunner.exe --output report.html --html      # Save HTML report\n";
}

void PrintTestList(const std::vector<TestCase>& tests) {
    std::wcout << L"\nAvailable Tests (" << tests.size() << L" total):\n";
    std::wcout << L"?????????????????????????????????????????????????????????????????????????????\n";

    std::wstring currentCategory;
    
    for (const auto& test : tests) {
        std::wstring category;
        switch (test.category) {
            case TestCategory::Unit: category = L"UNIT"; break;
            case TestCategory::Integration: category = L"INTEGRATION"; break;
            case TestCategory::EndToEnd: category = L"E2E"; break;
            case TestCategory::Performance: category = L"PERFORMANCE"; break;
            case TestCategory::Security: category = L"SECURITY"; break;
            case TestCategory::Stress: category = L"STRESS"; break;
        }

        if (category != currentCategory) {
            currentCategory = category;
            std::wcout << L"\n  [" << category << L"]\n";
        }

        std::wcout << L"    • " << test.name;
        
        // Print tags
        if (!test.tags.empty()) {
            std::wcout << L" (";
            for (size_t i = 0; i < test.tags.size(); i++) {
                if (i > 0) std::wcout << L", ";
                std::wcout << test.tags[i];
            }
            std::wcout << L")";
        }
        
        std::wcout << L"\n";
        std::wcout << L"      " << test.description << L"\n";
    }

    std::wcout << L"\n";
}

// Detect once whether stdout is a real console (supports \r progress bars)
static bool IsConsoleOutput() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    return (h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode));
}
static const bool s_isConsole = IsConsoleOutput();

void PrintProgressBar(int current, int total) {
    if (!s_isConsole) return;  // skip progress bars when redirected
    const int barWidth = 40;
    float progress = static_cast<float>(current) / total;
    int pos = static_cast<int>(barWidth * progress);

    std::wcout << L"[";
    for (int i = 0; i < barWidth; ++i) {
        if (i < pos) std::wcout << L"\u2588";
        else if (i == pos) std::wcout << L"\u2592";
        else std::wcout << L"\u2591";
    }
    std::wcout << L"] " << current << L"/" << total;
}

void PrintTestProgress(const std::wstring& testName, int index, int total, TestStatus status) {
    if (s_isConsole) {
        std::wcout << L"\r";
        PrintProgressBar(index, total);

        std::wcout << L" ";
        switch (status) {
            case TestStatus::Running:
                PrintColored(L"\u25B6 ", FOREGROUND_BLUE | FOREGROUND_INTENSITY);
                break;
            case TestStatus::Passed:
                PrintColored(L"\u2714 ", FOREGROUND_GREEN | FOREGROUND_INTENSITY);
                break;
            case TestStatus::Failed:
                PrintColored(L"\u2718 ", FOREGROUND_RED | FOREGROUND_INTENSITY);
                break;
            case TestStatus::Warning:
                PrintColored(L"\u26A0 ", FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
                break;
            case TestStatus::Skipped:
                PrintColored(L"\u23ED ", FOREGROUND_INTENSITY);
                break;
            default:
                std::wcout << L"  ";
                break;
        }

        // Truncate test name if too long
        std::wstring displayName = testName;
        if (displayName.length() > 30) {
            displayName = displayName.substr(0, 27) + L"...";
        }
        std::wcout << displayName;

        // Clear rest of line
        std::wcout << L"                    ";

        if (status != TestStatus::Running) {
            std::wcout << L"\n";
        }
    } else {
        // Redirected mode: simple one-line output per completed test
        if (status != TestStatus::Running) {
            const wchar_t* sym = L"?";
            switch (status) {
                case TestStatus::Passed:  sym = L"PASS"; break;
                case TestStatus::Failed:  sym = L"FAIL"; break;
                case TestStatus::Warning: sym = L"WARN"; break;
                case TestStatus::Skipped: sym = L"SKIP"; break;
                default: break;
            }
            std::wcout << L"[" << sym << L"] " << index << L"/" << total
                       << L" " << testName << L"\n";
        }
    }

    std::wcout.flush();
}

void PrintSummary(const TestSuiteSummary& summary) {
    std::wcout << L"\n";
    std::wcout << L"???????????????????????????????????????????????????????????????????????????????\n";
    std::wcout << L"                              TEST RESULTS SUMMARY\n";
    std::wcout << L"???????????????????????????????????????????????????????????????????????????????\n\n";

    // Status counts
    std::wcout << L"  Total Tests:  " << summary.totalTests << L"\n";
    
    PrintColored(L"  ? Passed:     ", FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    std::wcout << summary.passedTests << L"\n";
    
    if (summary.failedTests > 0) {
        PrintColored(L"  ? Failed:     ", FOREGROUND_RED | FOREGROUND_INTENSITY);
    } else {
        std::wcout << L"  ? Failed:     ";
    }
    std::wcout << summary.failedTests << L"\n";
    
    if (summary.warningTests > 0) {
        PrintColored(L"  ? Warnings:   ", FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    } else {
        std::wcout << L"  ? Warnings:   ";
    }
    std::wcout << summary.warningTests << L"\n";
    
    std::wcout << L"  ? Skipped:    " << summary.skippedTests << L"\n\n";

    // Pass rate
    std::wcout << L"  Pass Rate:    ";
    if (summary.passRate >= 90.0) {
        PrintColored(std::to_wstring(static_cast<int>(summary.passRate)) + L"%", 
                     FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    } else if (summary.passRate >= 70.0) {
        PrintColored(std::to_wstring(static_cast<int>(summary.passRate)) + L"%",
                     FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    } else {
        PrintColored(std::to_wstring(static_cast<int>(summary.passRate)) + L"%",
                     FOREGROUND_RED | FOREGROUND_INTENSITY);
    }
    std::wcout << L"\n";

    // Duration
    std::wcout << L"  Duration:     " << summary.totalDuration.count() << L" ms\n\n";

    // =========================================================================
    // Per-test timing breakdown (sorted by duration, slowest first)
    // =========================================================================
    std::wcout << L"  Per-Test Timing (slowest first):\n";
    std::wcout << L"  ?????????????????????????????????????????????????????????????????????????????\n";

    // Build sorted list of non-skipped results
    std::vector<const TestResult*> timedResults;
    for (const auto& r : summary.results) {
        if (r.status != TestStatus::Skipped && r.status != TestStatus::NotRun) {
            timedResults.push_back(&r);
        }
    }
    std::sort(timedResults.begin(), timedResults.end(),
              [](const TestResult* a, const TestResult* b) {
                  return a->duration.count() > b->duration.count();
              });

    constexpr int64_t SLOW_THRESHOLD_MS = 500;

    for (const auto* r : timedResults) {
        // Status icon
        std::wcout << L"    ";
        switch (r->status) {
            case TestStatus::Passed:  PrintColored(L"? ", FOREGROUND_GREEN | FOREGROUND_INTENSITY); break;
            case TestStatus::Failed:  PrintColored(L"? ", FOREGROUND_RED | FOREGROUND_INTENSITY); break;
            case TestStatus::Warning: PrintColored(L"? ", FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY); break;
            default: std::wcout << L"  "; break;
        }

        // Name (padded)
        std::wstring name = r->testName;
        if (name.length() > 40) name = name.substr(0, 37) + L"...";
        std::wcout << name;
        for (size_t pad = name.length(); pad < 42; pad++) std::wcout << L" ";

        // Duration with color for slow tests
        if (r->duration.count() >= SLOW_THRESHOLD_MS) {
            PrintColored(std::to_wstring(r->duration.count()) + L" ms",
                         FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
            std::wcout << L"  [SLOW]";
        } else {
            std::wcout << r->duration.count() << L" ms";
        }

        // Throughput if available
        if (r->throughputMBps > 0.01) {
            std::wcout << L"  (" << static_cast<int>(r->throughputMBps) << L" MB/s)";
        }

        std::wcout << L"\n";
    }

    std::wcout << L"\n";

    // =========================================================================
    // Performance insights
    // =========================================================================
    int slowCount = 0;
    int64_t totalTestTime = 0;
    for (const auto* r : timedResults) {
        totalTestTime += r->duration.count();
        if (r->duration.count() >= SLOW_THRESHOLD_MS) slowCount++;
    }

    if (slowCount > 0 || totalTestTime > 5000) {
        PrintColored(L"  Performance Insights:\n",
                     FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        if (slowCount > 0) {
            std::wcout << L"    ? " << slowCount << L" test(s) exceeded " 
                       << SLOW_THRESHOLD_MS << L" ms threshold\n";
        }
        std::wcout << L"    ? Total test execution time: " << totalTestTime << L" ms\n";
        std::wcout << L"    ? Overhead (setup/teardown): " 
                   << (summary.totalDuration.count() - totalTestTime) << L" ms\n\n";
    }

    // Critical failures
    if (!summary.criticalFailures.empty()) {
        PrintColored(L"  ?????????????????????????????????????????????????????????????????????????\n",
                     FOREGROUND_RED | FOREGROUND_INTENSITY);
        PrintColored(L"  ?                        CRITICAL FAILURES                              ?\n",
                     FOREGROUND_RED | FOREGROUND_INTENSITY);
        PrintColored(L"  ?????????????????????????????????????????????????????????????????????????\n",
                     FOREGROUND_RED | FOREGROUND_INTENSITY);
        
        for (const auto& failure : summary.criticalFailures) {
            PrintColored(L"    ? ", FOREGROUND_RED | FOREGROUND_INTENSITY);
            std::wcout << failure << L"\n";
        }
        std::wcout << L"\n";
    }

    // Failed tests details
    bool hasFailures = false;
    for (const auto& result : summary.results) {
        if (result.status == TestStatus::Failed) {
            if (!hasFailures) {
                std::wcout << L"  Failed Tests:\n";
                hasFailures = true;
            }
            PrintColored(L"    ? " + result.testName, FOREGROUND_RED | FOREGROUND_INTENSITY);
            std::wcout << L"\n";
            if (!result.errorMessage.empty()) {
                std::wcout << L"      Error: " << result.errorMessage << L"\n";
            }
        }
    }

    // Skipped tests summary
    int skippedCount = 0;
    for (const auto& result : summary.results) {
        if (result.status == TestStatus::Skipped) skippedCount++;
    }
    if (skippedCount > 0) {
        std::wcout << L"\n  Skipped Tests (" << skippedCount << L"):\n";
        for (const auto& result : summary.results) {
            if (result.status == TestStatus::Skipped) {
                std::wcout << L"    ? " << result.testName;
                if (!result.errorMessage.empty()) {
                    std::wcout << L" - " << result.errorMessage;
                }
                std::wcout << L"\n";
            }
        }
    }

    std::wcout << L"\n???????????????????????????????????????????????????????????????????????????????\n";

    // Final verdict
    std::wcout << L"\n  ";
    if (summary.failedTests == 0 && summary.criticalFailures.empty()) {
        PrintColored(L"? ALL TESTS PASSED ?", FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    } else if (summary.criticalFailures.empty()) {
        PrintColored(L"? SOME TESTS FAILED", FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    } else {
        PrintColored(L"? CRITICAL FAILURES DETECTED", FOREGROUND_RED | FOREGROUND_INTENSITY);
    }
    std::wcout << L"\n\n";
}

// ============================================================================
// Command Line Parsing
// ============================================================================

struct CommandLineArgs {
    bool showHelp = false;
    bool listTests = false;
    bool verbose = false;
    bool noCleanup = false;
    bool includePerf = false;
    bool includeStress = false;
    bool includeE2E = false;
    bool includeAll = false;
    bool htmlReport = false;
    std::wstring category;
    std::wstring singleTest;
    std::wstring tag;
    std::wstring outputPath;
};

CommandLineArgs ParseCommandLine(int argc, wchar_t* argv[]) {
    CommandLineArgs args;

    for (int i = 1; i < argc; i++) {
        std::wstring arg = argv[i];

        if (arg == L"--help" || arg == L"-h") {
            args.showHelp = true;
        }
        else if (arg == L"--list" || arg == L"-l") {
            args.listTests = true;
        }
        else if (arg == L"--verbose" || arg == L"-v") {
            args.verbose = true;
        }
        else if (arg == L"--no-cleanup") {
            args.noCleanup = true;
        }
        else if (arg == L"--perf") {
            args.includePerf = true;
        }
        else if (arg == L"--stress") {
            args.includeStress = true;
        }
        else if (arg == L"--e2e") {
            args.includeE2E = true;
        }
        else if (arg == L"--all" || arg == L"-a") {
            args.includeAll = true;
            args.includePerf = true;
            args.includeStress = true;
            args.includeE2E = true;
        }
        else if (arg == L"--html") {
            args.htmlReport = true;
        }
        else if (arg == L"--category" && i + 1 < argc) {
            args.category = argv[++i];
        }
        else if (arg == L"--test" && i + 1 < argc) {
            args.singleTest = argv[++i];
        }
        else if (arg == L"--tag" && i + 1 < argc) {
            args.tag = argv[++i];
        }
        else if (arg == L"--output" && i + 1 < argc) {
            args.outputPath = argv[++i];
        }
    }

    return args;
}

TestCategory ParseCategory(const std::wstring& cat) {
    if (_wcsicmp(cat.c_str(), L"unit") == 0) return TestCategory::Unit;
    if (_wcsicmp(cat.c_str(), L"integration") == 0) return TestCategory::Integration;
    if (_wcsicmp(cat.c_str(), L"e2e") == 0) return TestCategory::EndToEnd;
    if (_wcsicmp(cat.c_str(), L"performance") == 0) return TestCategory::Performance;
    if (_wcsicmp(cat.c_str(), L"security") == 0) return TestCategory::Security;
    if (_wcsicmp(cat.c_str(), L"stress") == 0) return TestCategory::Stress;
    return TestCategory::Integration; // Default
}

// ============================================================================
// Main Entry Point
// ============================================================================

int wmain(int argc, wchar_t* argv[]) {
    // Enable Unicode console output only when attached to a real console.
    // _O_U16TEXT on a redirected pipe causes the reader to receive raw UTF-16
    // bytes interpreted as ASCII/UTF-8 → pipe buffer fills → deadlock.
    if (s_isConsole) {
        (void)_setmode(_fileno(stdout), _O_U16TEXT);
        (void)_setmode(_fileno(stderr), _O_U16TEXT);
    }

    // Set console title
    SetConsoleTitleW(L"OpenWizz Test Runner");

    // Parse command line
    CommandLineArgs args = ParseCommandLine(argc, argv);

    // Print header
    PrintHeader();

    // Handle help
    if (args.showHelp) {
        PrintHelp();
        return 0;
    }

    // Create test suite
    MigrationTestSuite testSuite;

    // Handle list
    if (args.listTests) {
        PrintTestList(testSuite.GetRegisteredTests());
        return 0;
    }

    // Configure tests
    TestConfig config;
    config.verboseOutput = args.verbose;
    config.cleanupAfterTests = !args.noCleanup;
    config.runPerformanceTests = args.includePerf;
    config.runStressTests = args.includeStress;
    config.runEndToEndTests = args.includeE2E;

    // Set progress callback
    testSuite.SetProgressCallback(PrintTestProgress);

    // Initialize logging — use %TEMP% (user-writable) with fallback
    wchar_t tempBuf[MAX_PATH]{};
    DWORD tempLen = GetTempPathW(MAX_PATH, tempBuf);
    std::wstring logPath = (tempLen > 0) 
        ? std::wstring(tempBuf, tempLen) + L"OpenWizz_TestRunner.log"
        : L"OpenWizz_TestRunner.log";
    OwLog::Initialize(logPath, false, false, true);

    // Log configuration
    OwLog::Info(L"========== TEST RUNNER CONFIGURATION ==========", L"TestRunner");
    OwLog::Info(L"Unit tests: enabled", L"TestRunner");
    OwLog::Info(L"Integration tests: enabled", L"TestRunner");
    OwLog::Info(L"Security tests: enabled", L"TestRunner");
    OwLog::Info(std::wstring(L"E2E tests: ") + (config.runEndToEndTests ? L"enabled" : L"disabled"), L"TestRunner");
    OwLog::Info(std::wstring(L"Performance tests: ") + (config.runPerformanceTests ? L"enabled" : L"disabled"), L"TestRunner");
    OwLog::Info(std::wstring(L"Stress tests: ") + (config.runStressTests ? L"enabled" : L"disabled"), L"TestRunner");
    OwLog::Info(std::wstring(L"Verbose: ") + (config.verboseOutput ? L"yes" : L"no"), L"TestRunner");
    OwLog::Info(std::wstring(L"Cleanup: ") + (config.cleanupAfterTests ? L"yes" : L"no"), L"TestRunner");

    std::wcout << L"Running tests...\n";
    std::wcout << L"  Log file: " << logPath << L"\n\n";

    // Run tests based on arguments
    TestSuiteSummary summary;

    if (!args.singleTest.empty()) {
        // Run single test
        std::wcout << L"Running single test: " << args.singleTest << L"\n\n";
        TestResult result = testSuite.RunSingleTest(args.singleTest, config);
        
        summary.totalTests = 1;
        summary.results.push_back(result);
        
        switch (result.status) {
            case TestStatus::Passed: summary.passedTests = 1; break;
            case TestStatus::Failed: summary.failedTests = 1; break;
            case TestStatus::Warning: summary.warningTests = 1; break;
            case TestStatus::Skipped: summary.skippedTests = 1; break;
            default: break;
        }
        summary.passRate = (summary.passedTests * 100.0) / summary.totalTests;
    }
    else if (!args.category.empty()) {
        // Run by category
        std::wcout << L"Running category: " << args.category << L"\n\n";
        summary = testSuite.RunTestsByCategory(ParseCategory(args.category), config);
    }
    else if (!args.tag.empty()) {
        // Run by tag
        std::wcout << L"Running tests with tag: " << args.tag << L"\n\n";
        summary = testSuite.RunTestsByTag(args.tag, config);
    }
    else {
        // Run all tests
        std::wcout << L"Running all standard tests...\n\n";
        summary = testSuite.RunAllTests(config);
    }

    // Print summary
    PrintSummary(summary);

    // Log detailed results to file
    OwLog::Info(L"========== DETAILED TEST RESULTS ==========", L"TestRunner");
    for (const auto& r : summary.results) {
        std::wstring statusStr;
        switch (r.status) {
            case TestStatus::Passed:  statusStr = L"PASSED"; break;
            case TestStatus::Failed:  statusStr = L"FAILED"; break;
            case TestStatus::Skipped: statusStr = L"SKIPPED"; break;
            case TestStatus::Warning: statusStr = L"WARNING"; break;
            default: statusStr = L"UNKNOWN"; break;
        }
        
        std::wstring logLine = std::format(L"[{}] {} - {}ms", statusStr, r.testName, r.duration.count());
        if (r.throughputMBps > 0.01) {
            logLine += std::format(L" ({} MB/s)", static_cast<int>(r.throughputMBps));
        }
        if (!r.output.empty()) {
            logLine += L" | " + r.output;
        }
        if (!r.errorMessage.empty()) {
            logLine += L" | ERROR: " + r.errorMessage;
        }
        
        if (r.status == TestStatus::Failed) {
            OwLog::Error(logLine, L"TestRunner");
        } else if (r.status == TestStatus::Warning) {
            OwLog::Warn(logLine, L"TestRunner");
        } else {
            OwLog::Info(logLine, L"TestRunner");
        }
    }

    OwLog::Info(std::format(L"========== FINAL: {} total, {} passed, {} failed, {} skipped, {}% pass rate, {}ms ==========",
        summary.totalTests, summary.passedTests, summary.failedTests, summary.skippedTests,
        static_cast<int>(summary.passRate), summary.totalDuration.count()), L"TestRunner");

    // Save report if requested
    if (!args.outputPath.empty()) {
        std::wstring outputPath = args.outputPath;
        if (args.htmlReport && outputPath.find(L".html") == std::wstring::npos) {
            outputPath += L".html";
        }
        
        if (testSuite.WriteReport(summary, outputPath)) {
            std::wcout << L"Report saved to: " << outputPath << L"\n";
        } else {
            PrintColored(L"Failed to save report!\n", FOREGROUND_RED | FOREGROUND_INTENSITY);
        }
    }

    // Shutdown logging
    OwLog::Shutdown();

    // Return exit code
    int exitCode = 0;
    if (!summary.criticalFailures.empty()) {
        exitCode = 2;  // Critical failures
    } else if (summary.failedTests > 0) {
        exitCode = 1;  // Some failures
    }

    return exitCode;
}

// ============================================================================
// Alternative main for non-Unicode builds
// ============================================================================

#ifndef UNICODE
int main(int argc, char* argv[]) {
    // Convert to wide strings
    std::vector<std::wstring> wideArgs;
    std::vector<wchar_t*> wideArgv;
    
    for (int i = 0; i < argc; i++) {
        int len = MultiByteToWideChar(CP_ACP, 0, argv[i], -1, nullptr, 0);
        std::wstring wideArg(len, L'\0');
        MultiByteToWideChar(CP_ACP, 0, argv[i], -1, &wideArg[0], len);
        wideArgs.push_back(wideArg);
    }
    
    for (auto& arg : wideArgs) {
        wideArgv.push_back(&arg[0]);
    }
    
    return wmain(argc, wideArgv.data());
}
#endif
