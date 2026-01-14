$cryptoFile = "main\crypto\CryptoEngine.cpp"
$content = Get-Content $cryptoFile -Raw

$oldIncludes = '#include <Windows.h>
#include <bcrypt.h>
#include <ntstatus.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <random>
#include <iomanip>

#pragma comment(lib, "bcrypt.lib")'

$newIncludes = '#include <Windows.h>
#include <bcrypt.h>
#include <ntstatus.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <random>
#include <iomanip>
#include <cstring>

// Undefine Windows macros that conflict with our method names
#ifdef EncryptFile
#undef EncryptFile
#endif
#ifdef DecryptFile
#undef DecryptFile
#endif

#pragma comment(lib, "bcrypt.lib")'

$content = $content.Replace($oldIncludes, $newIncludes)
[System.IO.File]::WriteAllText($cryptoFile, $content, [System.Text.UTF8Encoding]::new($false))
Write-Host "Updated CryptoEngine.cpp with undef macros"
