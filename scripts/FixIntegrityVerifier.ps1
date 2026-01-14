$integrityFile = "main\integrity\IntegrityVerifier.cpp"
$content = Get-Content $integrityFile -Raw

$oldIncludes = '#include <Windows.h>
#include <bcrypt.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <algorithm>
#include <stack>

#pragma comment(lib, "bcrypt.lib")'

$newIncludes = '#include <Windows.h>
#include <bcrypt.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <algorithm>
#include <stack>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")'

$content = $content.Replace($oldIncludes, $newIncludes)
[System.IO.File]::WriteAllText($integrityFile, $content, [System.Text.UTF8Encoding]::new($false))
Write-Host "Updated IntegrityVerifier.cpp with cstring include"
