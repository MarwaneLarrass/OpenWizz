// ============================================================================
// Compression.cpp
// Module de compression/décompression pour MigrationTool DLL
// 
// Responsabilités:
// - Création d'archives (ZIP via tar.exe, extensible à 7z)
// - Extraction d'archives
// - Gestion robuste des erreurs et validation
// - Support de fichiers volumineux via liste temporaire
// - Export DLL avec convention C pour compatibilité
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#include "../header/Compression.hpp"
#include "../header/Common.hpp"
#include "../header/ErrorHandling.hpp"
#include <windows.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <algorithm>
#include <locale>
#include <cstring>
#include <filesystem>

namespace MigrationTool {

    // =========================================================================
    // Constantes
    // ==========================================================================

    constexpr DWORD COMPRESSION_TIMEOUT_MS = 600000;  // 10 minutes
    constexpr size_t MAX_COMMAND_LINE_LENGTH = 8000;  // Sécurité avant 32k
    constexpr wchar_t LOG_PREFIX_INFO[] = L"[COMPRESSION]";
    constexpr wchar_t LOG_PREFIX_ERROR[] = L"[COMPRESSION-ERROR]";
    constexpr wchar_t LOG_PREFIX_WARNING[] = L"[COMPRESSION-WARN]";

    // =========================================================================
    // Classe RAII pour gestion des handles Windows
    // =========================================================================

    class ScopedHandle {
    public:
        explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE)
            : m_handle(h) {
        }

        ~ScopedHandle() {
            if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                CloseHandle(m_handle);
            }
        }

        ScopedHandle(const ScopedHandle&) = delete;
        ScopedHandle& operator=(const ScopedHandle&) = delete;

        HANDLE get() const { return m_handle; }

    private:
        HANDLE m_handle;
    };

    // =========================================================================
    // Classe RAII pour gestion des fichiers temporaires
    // =========================================================================

    class TemporaryFile {
    public:
        explicit TemporaryFile(const std::wstring& path)
            : m_path(path), m_shouldDelete(true) {
        }

        ~TemporaryFile() {
            if (m_shouldDelete && !m_path.empty()) {
                DeleteFileW(m_path.c_str());
            }
        }

        TemporaryFile(const TemporaryFile&) = delete;
        TemporaryFile& operator=(const TemporaryFile&) = delete;

        const std::wstring& path() const { return m_path; }
        void keepFile() { m_shouldDelete = false; }

    private:
        std::wstring m_path;
        bool m_shouldDelete;
    };

    // =========================================================================
    // Fonctions utilitaires de conversion
    // =========================================================================

    /// <summary>
    /// Convertit un std::string en std::wstring (UTF-8 -> UTF-16)
    /// </summary>
    std::wstring StringToWString(const std::string& str) {
        if (str.empty()) return std::wstring();

        int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, str.c_str(),
            static_cast<int>(str.size()), NULL, 0);
        if (sizeNeeded <= 0) return std::wstring();

        std::wstring result(sizeNeeded, 0);
        MultiByteToWideChar(CP_UTF8, 0, str.c_str(),
            static_cast<int>(str.size()), &result[0], sizeNeeded);
        return result;
    }

    // =========================================================================
    // Fonctions utilitaires pour les chaînes de caractères
    // =========================================================================

    /// <summary>
    /// Vérifie si une chaîne se termine par un suffixe donné (compatible C++17)
    /// </summary>
    bool StringEndsWith(const std::wstring& str, const std::wstring& suffix) {
        if (suffix.size() > str.size()) return false;
        return str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    // =========================================================================
    // Fonctions de logging
    // =========================================================================

    inline void LogInfoInternal(const std::wstring& msg) {
        std::wcout << LOG_PREFIX_INFO << L" " << msg << std::endl;
    }

    inline void LogWarningInternal(const std::wstring& msg) {
        std::wcout << LOG_PREFIX_WARNING << L" " << msg << std::endl;
    }

    inline void LogErrorInternal(const std::wstring& msg) {
        std::wcerr << LOG_PREFIX_ERROR << L" " << msg << std::endl;
    }

    void LogVerbose(const std::wstring& msg, bool verbose) {
        if (verbose) {
            std::wcout << LOG_PREFIX_INFO << L" [VERBOSE] " << msg << std::endl;
        }
    }

    // =========================================================================
    // Fonctions utilitaires
    // =========================================================================

    /// <summary>
    /// Génère un chemin de fichier temporaire unique
    /// </summary>
    std::wstring GetTempFilePath(const std::wstring& prefix = L"MIG") {
        wchar_t tempPath[MAX_PATH];
        wchar_t tempFile[MAX_PATH];

        if (GetTempPathW(MAX_PATH, tempPath) == 0) {
            throw std::runtime_error("Failed to get temp path");
        }

        if (GetTempFileNameW(tempPath, prefix.c_str(), 0, tempFile) == 0) {
            throw std::runtime_error("Failed to generate temp file name");
        }

        return std::wstring(tempFile);
    }

    /// <summary>
    /// Échappe les caractères spéciaux dans un chemin pour la ligne de commande
    /// </summary>
    std::wstring EscapePath(const std::wstring& path) {
        std::wstring escaped = path;
        size_t pos = 0;

        // Échapper les guillemets doubles
        while ((pos = escaped.find(L'"', pos)) != std::wstring::npos) {
            escaped.replace(pos, 1, L"\\\"");
            pos += 2;
        }

        return escaped;
    }

    /// <summary>
    /// Calcule la taille totale des fichiers sources
    /// </summary>
    uint64_t CalculateInputSize(const std::vector<std::wstring>& sourcePaths) {
        uint64_t totalSize = 0;

        for (const auto& path : sourcePaths) {
            if (!std::filesystem::exists(path)) {
                continue;
            }

            try {
                if (std::filesystem::is_directory(path)) {
                    // Parcours récursif du répertoire
                    for (const auto& entry : std::filesystem::recursive_directory_iterator(
                        path,
                        std::filesystem::directory_options::skip_permission_denied)) {

                        if (std::filesystem::is_regular_file(entry.status())) {
                            totalSize += std::filesystem::file_size(entry);
                        }
                    }
                }
                else if (std::filesystem::is_regular_file(path)) {
                    totalSize += std::filesystem::file_size(path);
                }
            }
            catch (const std::filesystem::filesystem_error& e) {
                LogWarningInternal(L"Cannot access: " + path + L" - " +
                    StringToWString(e.what()));
            }
        }

        return totalSize;
    }

    /// <summary>
    /// Valide les chemins sources et retourne uniquement les chemins valides
    /// </summary>
    std::vector<std::wstring> ValidateSourcePaths(
        const std::vector<std::wstring>& sourcePaths) {

        std::vector<std::wstring> validPaths;
        validPaths.reserve(sourcePaths.size());

        for (const auto& path : sourcePaths) {
            if (path.empty()) {
                LogWarningInternal(L"Skipping empty path");
                continue;
            }

            if (!std::filesystem::exists(path)) {
                LogWarningInternal(L"Path does not exist: " + path);
                continue;
            }

            validPaths.push_back(path);
        }

        return validPaths;
    }

    /// <summary>
    /// Valide le chemin d'archive selon le format
    /// </summary>
    bool ValidateArchivePath(
        const std::wstring& archivePath,
        OwCompressionFormat format) {

        if (archivePath.empty()) {
            LogErrorInternal(L"Archive path is empty");
            return false;
        }

        // Vérification de l'extension
        switch (format) {
        case OwCompressionFormat::Zip:
            if (!StringEndsWith(archivePath, L".zip")) {
                LogWarningInternal(L"Archive path should end with .zip for ZIP format");
            }
            break;

        case OwCompressionFormat::SevenZip:
            if (!StringEndsWith(archivePath, L".7z")) {
                LogWarningInternal(L"Archive path should end with .7z for 7-Zip format");
            }
            break;

        case OwCompressionFormat::TarGz:
            if (!StringEndsWith(archivePath, L".tar.gz") &&
                !StringEndsWith(archivePath, L".tgz")) {
                LogWarningInternal(L"Archive path should end with .tar.gz or .tgz");
            }
            break;
        }

        return true;
    }

    /// <summary>
    /// Crée un fichier liste temporaire contenant tous les chemins sources
    /// Utilise UTF-8 pour compatibilité maximale
    /// </summary>
    std::wstring CreateFileList(
        const std::vector<std::wstring>& sourcePaths,
        bool verbose) {

        std::wstring listFilePath = GetTempFilePath(L"TAR");

        try {
            // Ouverture en mode binaire
            std::ofstream listFile(listFilePath, std::ios::binary);
            if (!listFile.is_open()) {
                throw std::runtime_error("Cannot open file list for writing");
            }

            // Écriture UTF-8 BOM
            listFile.put(static_cast<char>(0xEF));
            listFile.put(static_cast<char>(0xBB));
            listFile.put(static_cast<char>(0xBF));

            // Écriture des chemins en UTF-8
            for (const auto& path : sourcePaths) {
                int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, path.c_str(),
                    static_cast<int>(path.length()), NULL, 0, NULL, NULL);

                if (sizeNeeded > 0) {
                    std::string utf8Path(sizeNeeded, 0);
                    WideCharToMultiByte(CP_UTF8, 0, path.c_str(),
                        static_cast<int>(path.length()), &utf8Path[0],
                        sizeNeeded, NULL, NULL);
                    listFile.write(utf8Path.c_str(), utf8Path.size());
                    listFile.put('\n');
                }

                LogVerbose(L"Added to archive list: " + path, verbose);
            }

            listFile.close();

            if (!listFile.good()) {
                throw std::runtime_error("Error writing file list");
            }

            LogVerbose(L"File list created: " + listFilePath, verbose);

        }
        catch (const std::exception& e) {
            DeleteFileW(listFilePath.c_str());
            throw std::runtime_error(
                std::string("Failed to create file list: ") + e.what());
        }

        return listFilePath;
    }

    /// <summary>
    /// Exécute une commande externe avec capture de sortie pour débogage
    /// </summary>
    DWORD ExecuteSilentCommand(
        const std::wstring& commandLine,
        DWORD timeoutMs = COMPRESSION_TIMEOUT_MS) {

        SECURITY_ATTRIBUTES sa;
        sa.nLength = sizeof(SECURITY_ATTRIBUTES);
        sa.bInheritHandle = TRUE;
        sa.lpSecurityDescriptor = NULL;

        // Create pipes for stdout/stderr
        HANDLE hStdOutRead = NULL, hStdOutWrite = NULL;
        HANDLE hStdErrRead = NULL, hStdErrWrite = NULL;

        if (!CreatePipe(&hStdOutRead, &hStdOutWrite, &sa, 0)) {
            LogErrorInternal(L"Failed to create stdout pipe");
            return GetLastError();
        }
        if (!CreatePipe(&hStdErrRead, &hStdErrWrite, &sa, 0)) {
            CloseHandle(hStdOutRead);
            CloseHandle(hStdOutWrite);
            LogErrorInternal(L"Failed to create stderr pipe");
            return GetLastError();
        }

        // Ensure read handles are not inherited
        SetHandleInformation(hStdOutRead, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(hStdErrRead, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hStdOutWrite;
        si.hStdError = hStdErrWrite;
        si.hStdInput = NULL;

        ZeroMemory(&pi, sizeof(pi));

        // Copie modifiable de la commande
        std::vector<wchar_t> cmdBuf(commandLine.begin(), commandLine.end());
        cmdBuf.push_back(0);

        if (!CreateProcessW(
            NULL,
            cmdBuf.data(),
            NULL,
            NULL,
            TRUE, // Inherit handles
            CREATE_NO_WINDOW,
            NULL,
            NULL,
            &si,
            &pi)) {

            DWORD error = GetLastError();
            LogErrorInternal(L"CreateProcess failed with error: " +
                std::to_wstring(error));
            CloseHandle(hStdOutRead);
            CloseHandle(hStdOutWrite);
            CloseHandle(hStdErrRead);
            CloseHandle(hStdErrWrite);
            return error;
        }

        // Close write ends of pipes in parent
        CloseHandle(hStdOutWrite);
        CloseHandle(hStdErrWrite);

        ScopedHandle hProcess(pi.hProcess);
        ScopedHandle hThread(pi.hThread);

        // Attente avec timeout
        DWORD waitResult = WaitForSingleObject(pi.hProcess, timeoutMs);

        if (waitResult == WAIT_TIMEOUT) {
            LogErrorInternal(L"Command execution timeout after " +
                std::to_wstring(timeoutMs / 1000) + L" seconds");
            TerminateProcess(pi.hProcess, ERROR_TIMEOUT);
            CloseHandle(hStdOutRead);
            CloseHandle(hStdErrRead);
            return ERROR_TIMEOUT;
        }

        if (waitResult != WAIT_OBJECT_0) {
            DWORD error = GetLastError();
            LogErrorInternal(L"WaitForSingleObject failed with error: " +
                std::to_wstring(error));
            CloseHandle(hStdOutRead);
            CloseHandle(hStdErrRead);
            return error;
        }

        // Read output
        char buffer[4096];
        DWORD bytesRead;
        std::string stdoutData, stderrData;

        while (ReadFile(hStdOutRead, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0) {
            buffer[bytesRead] = '\0';
            stdoutData.append(buffer, bytesRead);
        }

        while (ReadFile(hStdErrRead, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0) {
            buffer[bytesRead] = '\0';
            stderrData.append(buffer, bytesRead);
        }

        CloseHandle(hStdOutRead);
        CloseHandle(hStdErrRead);

        DWORD exitCode = 0;
        if (!GetExitCodeProcess(pi.hProcess, &exitCode)) {
            DWORD error = GetLastError();
            LogErrorInternal(L"GetExitCodeProcess failed with error: " +
                std::to_wstring(error));
            return error;
        }

        // Log output if there was an error
        if (exitCode != 0) {
            if (!stdoutData.empty()) {
                LogErrorInternal(L"STDOUT: " + StringToWString(stdoutData));
            }
            if (!stderrData.empty()) {
                LogErrorInternal(L"STDERR: " + StringToWString(stderrData));
            }
        }

        return exitCode;
    }

    /// <summary>
    /// Construit la ligne de commande pour tar.exe
    /// </summary>
    std::wstring BuildTarCommand(
        const std::wstring& archivePath,
        const std::wstring& listFilePath,
        bool isExtraction,
        const std::wstring& destinationFolder = L"") {

        std::wstringstream cmd;

        if (isExtraction) {
            // Extraction: tar -x -f "archive.zip" -C "destination"
            cmd << L"tar.exe -x -f \"" << EscapePath(archivePath) << L"\"";
            if (!destinationFolder.empty()) {
                cmd << L" -C \"" << EscapePath(destinationFolder) << L"\"";
            }
        }
        else {
            // Création: tar -a -c -f "archive.zip" -T "listfile.txt"
            // Removed --force-local flag for compatibility with Windows tar 3.8.2
            cmd << L"tar.exe -a -c -f \"" << EscapePath(archivePath)
                << L"\" -T \"" << EscapePath(listFilePath) << L"\"";
        }

        return cmd.str();
    }

    /// <summary>
    /// Construit la ligne de commande pour 7z.exe (support futur)
    /// </summary>
    std::wstring Build7zCommand(
        const std::wstring& archivePath,
        const std::wstring& listFilePath,
        int compressionLevel,
        bool solidArchive,
        bool isExtraction,
        const std::wstring& password = L"") {

        std::wstringstream cmd;

        if (isExtraction) {
            // Extraction: 7z x "archive.7z" -o"destination" -y
            cmd << L"7z.exe x \"" << EscapePath(archivePath) << L"\" -y";
            
            // Add password if provided
            if (!password.empty()) {
                cmd << L" -p\"" << EscapePath(password) << L"\"";
            }
        }
        else {
            // Création: 7z a -t7z -mx=9 "archive.7z" @"listfile.txt"
            cmd << L"7z.exe a -t7z";

            // Niveau de compression (0-9)
            if (compressionLevel >= 0 && compressionLevel <= 9) {
                cmd << L" -mx=" << compressionLevel;
            }

            // Archive solide
            if (solidArchive) {
                cmd << L" -ms=on";
            }

            // Add password encryption if provided
            if (!password.empty()) {
                cmd << L" -p\"" << EscapePath(password) << L"\"";
                cmd << L" -mhe=on";  // Encrypt file headers (stronger security)
            }

            cmd << L" \"" << EscapePath(archivePath)
                << L"\" @\"" << EscapePath(listFilePath) << L"\"";
        }

        return cmd.str();
    }

    // =========================================================================
    // Implémentation des fonctions publiques
    // =========================================================================

    CompressionResult CreateArchive(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& archivePath,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.message = L"";

        try {
            // ─────────────────────────────────────────────────────────────
            // 1. Validations initiales
            // ─────────────────────────────────────────────────────────────

            if (sourcePaths.empty()) {
                result.message = L"No source paths provided";
                LogErrorInternal(result.message);
                return result;
            }

            if (!ValidateArchivePath(archivePath, options.format)) {
                result.message = L"Invalid archive path";
                return result;
            }

            // Validation et filtrage des chemins sources
            std::vector<std::wstring> validPaths =
                ValidateSourcePaths(sourcePaths);

            if (validPaths.empty()) {
                result.message = L"No valid source paths found";
                LogErrorInternal(result.message);
                return result;
            }

            LogInfoInternal(L"Creating archive: " + archivePath);
            LogInfoInternal(L"Valid source items: " +
                std::to_wstring(validPaths.size()) + L"/" +
                std::to_wstring(sourcePaths.size()));

            // ─────────────────────────────────────────────────────────────
            // 2. Calcul de la taille d'entrée
            // ─────────────────────────────────────────────────────────────

            LogInfoInternal(L"Calculating input size...");
            result.inputBytes = CalculateInputSize(validPaths);
            LogInfoInternal(L"Total input size: " +
                std::to_wstring(result.inputBytes / 1024 / 1024) + L" MB");

            // ─────────────────────────────────────────────────────────────
            // 3. Préparation du répertoire de destination
            // ─────────────────────────────────────────────────────────────

            std::filesystem::path destPath(archivePath);
            if (destPath.has_parent_path()) {
                try {
                    std::filesystem::create_directories(destPath.parent_path());
                    LogVerbose(L"Destination directory ensured",
                        options.verbose);
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.message = L"Failed to create destination directory: " +
                        StringToWString(e.what());
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 4. Création de la liste de fichiers temporaire
            // ─────────────────────────────────────────────────────────────

            std::wstring listFilePath;
            try {
                listFilePath = CreateFileList(validPaths, options.verbose);
            }
            catch (const std::exception& e) {
                result.message = L"Failed to create file list: " +
                    StringToWString(e.what());
                LogErrorInternal(result.message);
                return result;
            }

            // Gestion RAII du fichier temporaire
            TemporaryFile tempFile(listFilePath);

            // ─────────────────────────────────────────────────────────────
            // 5. Construction de la commande
            // ─────────────────────────────────────────────────────────────

            std::wstring command;

            // If password is provided, we must use 7z (tar doesn't support encryption)
            if (!options.password.empty()) {
                if (options.format != OwCompressionFormat::SevenZip) {
                    LogWarningInternal(L"Password protection requires 7z format, switching to 7z");
                }
                
                // Check if 7z.exe is available
                WCHAR path7z[MAX_PATH];
                if (SearchPathW(NULL, L"7z.exe", NULL, MAX_PATH, path7z, NULL) == 0) {
                    result.message = L"7z.exe not found in PATH. Password protection requires 7-Zip.";
                    LogErrorInternal(result.message);
                    return result;
                }
                
                command = Build7zCommand(
                    archivePath,
                    listFilePath,
                    options.level,
                    options.solidArchive,
                    false,
                    options.password);
            }
            else {
                // No password - use tar or 7z based on format
                switch (options.format) {
                case OwCompressionFormat::Zip:
                case OwCompressionFormat::TarGz:
                    {
                        // For tar, use a different approach: cd to parent and archive subdirectories
                        // This avoids issues with absolute paths
                        std::filesystem::path firstPath(validPaths[0]);
                        std::wstring workingDir = firstPath.parent_path().wstring();
                        
                        // Build list of relative names
                        std::wstringstream tarCmd;
                        tarCmd << L"cmd.exe /c cd /d \"" << EscapePath(workingDir) 
                               << L"\" && tar.exe -a -c -f \"" << EscapePath(archivePath) << L"\"";
                        
                        for (const auto& path : validPaths) {
                            std::filesystem::path p(path);
                            tarCmd << L" \"" << EscapePath(p.filename().wstring()) << L"\"";
                        }
                        
                        command = tarCmd.str();
                    }
                    break;

                case OwCompressionFormat::SevenZip:
                    command = Build7zCommand(
                        archivePath,
                        listFilePath,
                        options.level,
                        options.solidArchive,
                        false,
                        L"");
                    break;

                default:
                    result.message = L"Unsupported compression format";
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            LogVerbose(L"Command: " + command, options.verbose);

            // Vérification de la longueur de la commande
            if (command.length() > MAX_COMMAND_LINE_LENGTH) {
                LogWarningInternal(L"Command line length: " +
                    std::to_wstring(command.length()) + L" characters");
            }

            // ─────────────────────────────────────────────────────────────
            // 6. Mode Dry-Run
            // ─────────────────────────────────────────────────────────────

            if (options.dryRun) {
                LogInfoInternal(L"[DRY-RUN] Would execute: " + command);
                LogInfoInternal(L"[DRY-RUN] Input size: " +
                    std::to_wstring(result.inputBytes) + L" bytes");
                result.success = true;
                result.message = L"Dry run completed successfully";
                return result;
            }

            // ─────────────────────────────────────────────────────────────
            // 7. Exécution de la compression
            // ─────────────────────────────────────────────────────────────

            LogInfoInternal(L"Compressing " + std::to_wstring(validPaths.size()) +
                L" items...");

            DWORD exitCode = ExecuteSilentCommand(command);

            // ─────────────────────────────────────────────────────────────
            // 8. Vérification du résultat
            // ─────────────────────────────────────────────────────────────

            if (exitCode == 0) {
                result.success = true;
                result.message = L"Archive created successfully";

                // Calcul de la taille de sortie
                try {
                    if (std::filesystem::exists(destPath)) {
                        result.outputBytes = std::filesystem::file_size(destPath);

                        double ratio = result.inputBytes > 0
                            ? (100.0 * result.outputBytes / result.inputBytes)
                            : 0.0;

                        LogInfoInternal(L"Archive size: " +
                            std::to_wstring(result.outputBytes / 1024 / 1024) +
                            L" MB");
                        LogInfoInternal(L"Compression ratio: " +
                            std::to_wstring(static_cast<int>(ratio)) + L"%");
                    }
                }
                catch (const std::filesystem::filesystem_error& e) {
                    LogWarningInternal(L"Could not determine archive size: " +
                        StringToWString(e.what()));
                }

            }
            else {
                result.success = false;
                result.message = L"Compression failed with exit code: " +
                    std::to_wstring(exitCode);
                LogErrorInternal(result.message);

                // Nettoyage de l'archive partielle
                try {
                    if (std::filesystem::exists(destPath)) {
                        std::filesystem::remove(destPath);
                        LogInfoInternal(L"Removed partial archive after failure");
                    }
                }
                catch (const std::filesystem::filesystem_error& e) {
                    LogWarningInternal(L"Could not remove partial archive: " +
                        StringToWString(e.what()));
                }
            }

        }
        catch (const std::filesystem::filesystem_error& e) {
            result.success = false;
            result.message = L"Filesystem error: " + StringToWString(e.what());
            LogErrorInternal(result.message);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = L"Unexpected error: " + StringToWString(e.what());
            LogErrorInternal(result.message);
        }
        catch (...) {
            result.success = false;
            result.message = L"Unknown error occurred during compression";
            LogErrorInternal(result.message);
        }

        return result;
    }

    CompressionResult ExtractArchive(
        const std::wstring& archivePath,
        const std::wstring& destinationFolder,
        const CompressionOptions& options) {

        CompressionResult result;
        result.success = false;
        result.inputBytes = 0;
        result.outputBytes = 0;
        result.message = L"";

        try {
            // ─────────────────────────────────────────────────────────────
            // 1. Validations
            // ─────────────────────────────────────────────────────────────

            if (archivePath.empty()) {
                result.message = L"Archive path is empty";
                LogErrorInternal(result.message);
                return result;
            }

            if (destinationFolder.empty()) {
                result.message = L"Destination folder is empty";
                LogErrorInternal(result.message);
                return result;
            }

            if (!options.dryRun && !std::filesystem::exists(archivePath)) {
                result.message = L"Archive not found: " + archivePath;
                LogErrorInternal(result.message);
                return result;
            }

            LogInfoInternal(L"Extracting archive: " + archivePath);
            LogInfoInternal(L"Destination: " + destinationFolder);

            // ─────────────────────────────────────────────────────────────
            // 2. Auto-detect format from extension
            // ─────────────────────────────────────────────────────────────
            
            OwCompressionFormat detectedFormat = options.format;
            std::wstring lowerArchivePath = archivePath;
            std::transform(lowerArchivePath.begin(), lowerArchivePath.end(), 
                          lowerArchivePath.begin(), ::towlower);
            
            // Detect format from extension if not explicitly set
            if (StringEndsWith(lowerArchivePath, L".wizz.zip") || 
                StringEndsWith(lowerArchivePath, L".wizz") ||
                StringEndsWith(lowerArchivePath, L".zip")) {
                detectedFormat = OwCompressionFormat::Zip;
                LogInfoInternal(L"Detected ZIP format");
            }
            else if (StringEndsWith(lowerArchivePath, L".wizz.7z") ||
                     StringEndsWith(lowerArchivePath, L".7z")) {
                detectedFormat = OwCompressionFormat::SevenZip;
                LogInfoInternal(L"Detected 7z format");
            }
            else if (StringEndsWith(lowerArchivePath, L".tar.gz") ||
                     StringEndsWith(lowerArchivePath, L".tgz")) {
                detectedFormat = OwCompressionFormat::TarGz;
                LogInfoInternal(L"Detected tar.gz format");
            }

            // ─────────────────────────────────────────────────────────────
            // 3. Taille de l'archive
            // ─────────────────────────────────────────────────────────────

            if (!options.dryRun) {
                try {
                    result.inputBytes = std::filesystem::file_size(archivePath);
                    LogInfoInternal(L"Archive size: " +
                        std::to_wstring(result.inputBytes / 1024 / 1024) +
                        L" MB");
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.success = false;
                    result.message = L"Filesystem error: " + StringToWString(e.what());
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 4. Préparation du répertoire de destination
            // ─────────────────────────────────────────────────────────────

            if (!options.dryRun) {
                try {
                    std::filesystem::create_directories(destinationFolder);
                    LogVerbose(L"Destination directory ensured",
                        options.verbose);
                }
                catch (const std::filesystem::filesystem_error& e) {
                    result.message = L"Failed to create destination: " +
                        StringToWString(e.what());
                    LogErrorInternal(result.message);
                    return result;
                }
            }

            // ─────────────────────────────────────────────────────────────
            // 5. Construction de la commande
            // ─────────────────────────────────────────────────────────────

            std::wstring command;
            bool requiresPassword = detectedFormat == OwCompressionFormat::SevenZip;

            switch (detectedFormat) {
            case OwCompressionFormat::Zip:
            case OwCompressionFormat::TarGz:
                // For ZIP files (including .wizz.zip), tar extracts directly
                // Removed --force-local flag for compatibility with Windows tar 3.8.2
                command = L"tar.exe -x -f \"" + EscapePath(archivePath) + L"\"";
                command += L" -C \"" + EscapePath(destinationFolder) + L"\"";
                
                if (!options.password.empty()) {
                    LogWarningInternal(L"Password provided but ZIP format doesn't support passwords. Ignoring password.");
                }
                break;

            case OwCompressionFormat::SevenZip:
                // Check if 7z.exe is available
                {
                    WCHAR path7z[MAX_PATH];
                    if (SearchPathW(NULL, L"7z.exe", NULL, MAX_PATH, path7z, NULL) == 0) {
                        result.message = L"7z.exe not found in PATH. 7-Zip is required for .7z archives.\n\n"
                                        L"Please install 7-Zip from: https://www.7-zip.org/\n"
                                        L"After installation, restart the application.";
                        LogErrorInternal(result.message);
                        return result;
                    }
                }
                
                // 7z extraction with password support
                command = L"7z.exe x \"" + EscapePath(archivePath) + L"\" -y";
                command += L" -o\"" + EscapePath(destinationFolder) + L"\"";
                
                // Add password if provided
                if (!options.password.empty()) {
                    command += L" -p\"" + EscapePath(options.password) + L"\"";
                    LogInfoInternal(L"Using password-protected extraction");
                } else {
                    // Try without password first
                    LogInfoInternal(L"Attempting extraction without password");
                }
                break;

            default:
                result.message = L"Unsupported archive format";
                LogErrorInternal(result.message);
                return result;
            }

            LogVerbose(L"Command: " + command, options.verbose);

            // ─────────────────────────────────────────────────────────────
            // 6. Mode Dry-Run
            // ─────────────────────────────────────────────────────────────

            if (options.dryRun) {
                LogInfoInternal(L"[DRY-RUN] Would execute: " + command);
                result.success = true;
                result.message = L"Dry run completed successfully";
                return result;
            }

            // ─────────────────────────────────────────────────────────────
            // 7. Exécution de l'extraction
            // ─────────────────────────────────────────────────────────────

            LogInfoInternal(L"Extracting...");
            DWORD exitCode = ExecuteSilentCommand(command);

            // ─────────────────────────────────────────────────────────────
            // 8. Vérification du résultat
            // ─────────────────────────────────────────────────────────────

            if (exitCode == 0) {
                result.success = true;
                result.message = L"Extraction completed successfully";

                // Calcul de la taille extraite
                try {
                    result.outputBytes = CalculateInputSize({ destinationFolder });
                    LogInfoInternal(L"Extracted size: " +
                        std::to_wstring(result.outputBytes / 1024 / 1024) +
                        L" MB");
                }
                catch (const std::exception& e) {
                    LogWarningInternal(L"Could not calculate extracted size: " +
                        StringToWString(e.what()));
                }

            }
            else {
                result.success = false;
                
                // Provide detailed error message based on exit code and format
                std::wstring detailedError = L"Extraction failed with exit code: " + std::to_wstring(exitCode);
                
                if (exitCode == 1) {
                    detailedError += L"\n\nMost common causes:\n";
                    
                    if (detectedFormat == OwCompressionFormat::SevenZip) {
                        detailedError += L"1. Wrong password - The password doesn't match the one used during export\n";
                        detailedError += L"2. No password provided - The archive was created with a password but none was entered\n";
                        detailedError += L"3. Archive is corrupted\n\n";
                        detailedError += L"SOLUTION:\n";
                        detailedError += L"- If you used a password during export, enter the SAME password when importing\n";
                        detailedError += L"- If you left the password empty during export, leave it empty during import\n";
                        detailedError += L"- To avoid password issues, re-export WITHOUT a password (leave password field empty)\n";
                    } else {
                        detailedError += L"1. Archive file is corrupted or incomplete\n";
                        detailedError += L"2. Insufficient disk space for extraction\n";
                        detailedError += L"3. Invalid archive format\n\n";
                        detailedError += L"SOLUTION:\n";
                        detailedError += L"- Verify the archive file is complete (check file size)\n";
                        detailedError += L"- Ensure you have enough free disk space (at least 2x archive size)\n";
                        detailedError += L"- Try opening the archive in 7-Zip manually to verify it's valid\n";
                    }
                } else if (exitCode == 2) {
                    detailedError += L"\n\nThis usually means:\n";
                    detailedError += L"- Fatal error during extraction\n";
                    detailedError += L"- Archive is severely corrupted\n";
                } else if (exitCode == 7) {
                    detailedError += L"\n\nCommand line error:\n";
                    detailedError += L"- Invalid command line syntax (internal error)\n";
                } else if (exitCode == 8) {
                    detailedError += L"\n\nNot enough memory to complete extraction\n";
                    detailedError += L"- Close other applications and try again\n";
                }
                
                detailedError += L"\n\nFor detailed diagnostics, run the DiagnoseImportIssue.ps1 script.";
                
                result.message = detailedError;
                LogErrorInternal(result.message);
            }

        }
        catch (const std::filesystem::filesystem_error& e) {
            result.success = false;
            result.message = L"Filesystem error: " + StringToWString(e.what());
            LogErrorInternal(result.message);
        }
        catch (const std::exception& e) {
            result.success = false;
            result.message = L"Unexpected error: " + StringToWString(e.what());
            LogErrorInternal(result.message);
        }
        catch (...) {
            result.success = false;
            result.message = L"Unknown error occurred during extraction";
            LogErrorInternal(result.message);
        }

        return result;
    }

} // namespace MigrationTool