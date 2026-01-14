$sanitizationFile = "main\privacy\SanitizationFilter.cpp"
$content = Get-Content $sanitizationFile -Raw

$oldIncludes = '#include <Windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <algorithm>
#include <random>
#include <sstream>
#include <iomanip>

#pragma comment(lib, "bcrypt.lib")'

$newIncludes = '#include <Windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <algorithm>
#include <random>
#include <sstream>
#include <iomanip>

// Undefine Windows macros that conflict with our method names
#ifdef DeleteFile
#undef DeleteFile
#endif

#pragma comment(lib, "bcrypt.lib")'

$content = $content.Replace($oldIncludes, $newIncludes)
[System.IO.File]::WriteAllText($sanitizationFile, $content, [System.Text.UTF8Encoding]::new($false))
Write-Host "Updated SanitizationFilter.cpp with undef macros"
