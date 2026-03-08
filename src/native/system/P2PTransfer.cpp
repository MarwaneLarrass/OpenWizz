// ============================================================================
// P2PTransfer.cpp - P2P Direct Transfer Implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

#include "../include/P2PTransfer.hpp"
#include "../include/Logging.hpp"
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <bcrypt.h>
#include <atomic>
#include <mutex>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

    // =========================================================================
    // WinSock Initialization Helper (Thread-Safe)
    // =========================================================================

    namespace P2PUtils {
        static std::atomic<bool> g_wsaInitialized{false};
        static std::atomic<int> g_wsaRefCount{0};
        static std::mutex g_wsaMutex;

        bool InitializeWinSock() {
            std::lock_guard<std::mutex> lock(g_wsaMutex);
            
            if (g_wsaInitialized.load()) {
                g_wsaRefCount.fetch_add(1);
                return true;
            }

            WSADATA wsaData;
            int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
            if (result != 0) {
                OwLog::Error(L"WSAStartup failed: " + std::to_wstring(result), L"P2P");
                return false;
            }

            g_wsaInitialized.store(true);
            g_wsaRefCount.store(1);
            return true;
        }

        void CleanupWinSock() {
            std::lock_guard<std::mutex> lock(g_wsaMutex);
            
            int currentCount = g_wsaRefCount.load();
            if (currentCount > 0) {
                g_wsaRefCount.store(currentCount - 1);
            }
            if (g_wsaRefCount.load() == 0 && g_wsaInitialized.load()) {
                WSACleanup();
                g_wsaInitialized.store(false);
            }
        }

        std::wstring GetLocalIPAddress() {
            char hostname[256];
            if (gethostname(hostname, sizeof(hostname)) != 0) {
                return L"127.0.0.1";
            }

            struct addrinfo hints = {};
            hints.ai_family = AF_INET;
            hints.ai_socktype = SOCK_STREAM;

            struct addrinfo* result = nullptr;
            if (getaddrinfo(hostname, nullptr, &hints, &result) != 0) {
                return L"127.0.0.1";
            }

            std::wstring ipAddress = L"127.0.0.1";
            for (struct addrinfo* ptr = result; ptr != nullptr; ptr = ptr->ai_next) {
                if (ptr->ai_family == AF_INET) {
                    struct sockaddr_in* addr = (struct sockaddr_in*)ptr->ai_addr;
                    char ipStr[INET_ADDRSTRLEN];
                    inet_ntop(AF_INET, &(addr->sin_addr), ipStr, INET_ADDRSTRLEN);
                    
                    // Skip loopback
                    if (strcmp(ipStr, "127.0.0.1") != 0) {
                        ipAddress = std::wstring(ipStr, ipStr + strlen(ipStr));
                        break;
                    }
                }
            }

            freeaddrinfo(result);
            return ipAddress;
        }

        bool IsPortAvailable(uint16_t port) {
            SOCKET testSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (testSocket == INVALID_SOCKET) {
                return false;
            }

            struct sockaddr_in addr = {};
            addr.sin_family = AF_INET;
            addr.sin_addr.s_addr = INADDR_ANY;
            addr.sin_port = htons(port);

            int result = bind(testSocket, (struct sockaddr*)&addr, sizeof(addr));
            closesocket(testSocket);

            return result == 0;
        }

        std::wstring GeneratePassword(int length) {
            static const wchar_t chars[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
            constexpr size_t charsLen = (sizeof(chars) / sizeof(wchar_t)) - 1;
            std::wstring password;
            password.reserve(length);

            // Use cryptographically secure random number generator
            std::vector<uint8_t> randomBytes(length);
            NTSTATUS status = BCryptGenRandom(nullptr, randomBytes.data(), 
                static_cast<ULONG>(length), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
            
            if (!BCRYPT_SUCCESS(status)) {
                OwLog::Error(L"BCryptGenRandom failed for password generation", L"P2P");
                return L"";
            }

            for (int i = 0; i < length; i++) {
                password += chars[randomBytes[i] % charsLen];
            }

            // Zero the random bytes
            SecureZeroMemory(randomBytes.data(), randomBytes.size());

            return password;
        }
    }

    // =========================================================================
    // P2PTransferServer Implementation
    // =========================================================================

    P2PTransferServer::P2PTransferServer() {
        P2PUtils::InitializeWinSock();
    }

    P2PTransferServer::~P2PTransferServer() {
        Stop();
        P2PUtils::CleanupWinSock();
    }

    bool P2PTransferServer::Start(const P2PConfig& config) {
        if (m_running) {
            return false;
        }

        m_config = config;

        // Create listening socket
        m_listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (m_listenSocket == INVALID_SOCKET) {
            OwLog::Error(L"Failed to create socket", L"P2PServer");
            return false;
        }

        // Allow address reuse
        int yes = 1;
        setsockopt(m_listenSocket, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));

        // Bind
        struct sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(m_config.port);
        
        if (m_config.bindIP == L"0.0.0.0") {
            addr.sin_addr.s_addr = INADDR_ANY;
        } else {
            // Convert wstring to string properly for IP address
            std::string bindIPStr;
            bindIPStr.reserve(m_config.bindIP.size());
            for (wchar_t wc : m_config.bindIP) {
                bindIPStr.push_back(static_cast<char>(wc));
            }
            inet_pton(AF_INET, bindIPStr.c_str(), &addr.sin_addr);
        }

        if (bind(m_listenSocket, (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
            OwLog::Error(L"Failed to bind to port " + std::to_wstring(m_config.port), L"P2PServer");
            closesocket(m_listenSocket);
            m_listenSocket = INVALID_SOCKET;
            return false;
        }

        // Listen
        if (listen(m_listenSocket, 1) == SOCKET_ERROR) {
            OwLog::Error(L"Failed to listen", L"P2PServer");
            closesocket(m_listenSocket);
            m_listenSocket = INVALID_SOCKET;
            return false;
        }

        m_running = true;
        m_serverThread = std::thread(&P2PTransferServer::ServerLoop, this);

        OwLog::Success(L"P2P Server started on port " + std::to_wstring(m_config.port), L"P2PServer");
        return true;
    }

    void P2PTransferServer::Stop() {
        m_running = false;

        if (m_clientSocket != INVALID_SOCKET) {
            closesocket(m_clientSocket);
            m_clientSocket = INVALID_SOCKET;
        }

        if (m_listenSocket != INVALID_SOCKET) {
            closesocket(m_listenSocket);
            m_listenSocket = INVALID_SOCKET;
        }

        if (m_serverThread.joinable()) {
            m_serverThread.join();
        }

        OwLog::Info(L"P2P Server stopped", L"P2PServer");
    }

    bool P2PTransferServer::IsRunning() const {
        return m_running;
    }

    void P2PTransferServer::SetProgressCallback(ProgressCallback callback) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_progressCallback = callback;
    }

    std::wstring P2PTransferServer::GetServerIP() const {
        return P2PUtils::GetLocalIPAddress();
    }

    uint16_t P2PTransferServer::GetPort() const {
        return m_config.port;
    }

    std::wstring P2PTransferServer::GetConnectionString() const {
        return GetServerIP() + L":" + std::to_wstring(m_config.port);
    }

    void P2PTransferServer::ServerLoop() {
        while (m_running) {
            // Set socket timeout for accept
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(m_listenSocket, &readSet);

            struct timeval timeout;
            timeout.tv_sec = 1;
            timeout.tv_usec = 0;

            int selectResult = select(0, &readSet, nullptr, nullptr, &timeout);
            if (selectResult <= 0) {
                continue;  // Timeout or error
            }

            // Accept connection
            struct sockaddr_in clientAddr;
            int addrLen = sizeof(clientAddr);
            m_clientSocket = accept(m_listenSocket, (struct sockaddr*)&clientAddr, &addrLen);

            if (m_clientSocket == INVALID_SOCKET) {
                continue;
            }

            char clientIP[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &(clientAddr.sin_addr), clientIP, INET_ADDRSTRLEN);
            OwLog::Info(L"Client connected from " + std::wstring(clientIP, clientIP + strlen(clientIP)), L"P2PServer");

            UpdateProgress(L"Client connected", 5);

            // Handle client
            HandleClient(m_clientSocket);

            closesocket(m_clientSocket);
            m_clientSocket = INVALID_SOCKET;
        }
    }

    bool P2PTransferServer::HandleClient(SOCKET clientSocket) {
        // Send hello
        if (!SendCommand(clientSocket, P2PProtocol::HELLO)) {
            return false;
        }

        // Receive response
        std::string response = ReceiveCommand(clientSocket);
        if (response != P2PProtocol::OK) {
            OwLog::Error(L"Invalid client response", L"P2PServer");
            return false;
        }

        // Authenticate if password set
        if (!m_config.password.empty()) {
            if (!Authenticate(clientSocket)) {
                OwLog::Error(L"Authentication failed", L"P2PServer");
                SendCommand(clientSocket, P2PProtocol::AUTH_FAIL);
                return false;
            }
            SendCommand(clientSocket, P2PProtocol::AUTH_OK);
        }

        UpdateProgress(L"Authenticated", 10);

        // Wait for transfer request
        response = ReceiveCommand(clientSocket);
        if (response == P2PProtocol::START) {
            // Ready to receive profile path and start sending
            UpdateProgress(L"Ready to send", 15);
            return true;
        }

        return false;
    }

    bool P2PTransferServer::Authenticate(SOCKET clientSocket) {
        // Send auth request
        if (!SendCommand(clientSocket, P2PProtocol::AUTH)) {
            return false;
        }

        // Receive password
        std::string receivedPwd = ReceiveCommand(clientSocket);
        
        // Convert expected password from wstring to string properly
        std::string expectedPwd;
        expectedPwd.reserve(m_config.password.size());
        for (wchar_t wc : m_config.password) {
            expectedPwd.push_back(static_cast<char>(wc));
        }

        return receivedPwd == expectedPwd;
    }

    P2PResult P2PTransferServer::SendProfile(
        const std::wstring& username,
        const std::wstring& profilePath,
        const ExportOptions& /*options*/) {
        
        P2PResult result;
        result.success = false;

        if (m_clientSocket == INVALID_SOCKET) {
            result.message = L"No client connected";
            return result;
        }

        auto startTime = std::chrono::steady_clock::now();

        UpdateProgress(L"Starting transfer: " + username, 20);

        // Enumerate files to send
        std::vector<std::wstring> files;
        uint64_t totalSize = 0;

        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                profilePath, fs::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file()) {
                    files.push_back(entry.path().wstring());
                    totalSize += entry.file_size();
                }
            }
        }
        catch (const std::exception& /* e */) {
            result.message = L"Error scanning profile";
            return result;
        }

        m_progress.filesTotal = static_cast<int>(files.size());
        m_progress.bytesTotal = totalSize;
        m_progress.isRunning = true;

        // Send file count and total size
        std::wstringstream header;
        header << files.size() << L":" << totalSize;
        if (!SendString(m_clientSocket, header.str())) {
            result.message = L"Failed to send header";
            return result;
        }

        // Wait for acknowledgment
        std::string ack = ReceiveCommand(m_clientSocket);
        if (ack != P2PProtocol::OK) {
            result.message = L"Client not ready";
            return result;
        }

        // Send each file
        int fileIndex = 0;
        for (const auto& filePath : files) {
            if (!m_running) break;

            std::wstring relativePath = fs::relative(filePath, profilePath).wstring();
            
            if (!SendFile(m_clientSocket, filePath, relativePath)) {
                result.filesTransferred = fileIndex;
                result.message = L"Transfer failed at file: " + relativePath;
                return result;
            }

            fileIndex++;
            m_progress.filesTransferred = fileIndex;

            int percent = 20 + (fileIndex * 75 / m_progress.filesTotal);
            UpdateProgress(L"Sent: " + relativePath, percent);
        }

        // Send complete signal
        SendCommand(m_clientSocket, P2PProtocol::COMPLETE);

        auto endTime = std::chrono::steady_clock::now();
        result.elapsedSeconds = std::chrono::duration<double>(endTime - startTime).count();
        result.bytesTransferred = m_progress.bytesSent;
        result.filesTransferred = m_progress.filesTransferred;
        result.averageSpeedMBps = (result.bytesTransferred / 1024.0 / 1024.0) / result.elapsedSeconds;
        result.success = true;
        result.message = L"Transfer complete";

        m_progress.isRunning = false;
        UpdateProgress(L"Transfer complete", 100);

        return result;
    }

    bool P2PTransferServer::SendFile(SOCKET socket, const std::wstring& filePath, const std::wstring& relativePath) {
        // Open file
        HANDLE hFile = CreateFileW(
            filePath.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_SEQUENTIAL_SCAN,
            nullptr);

        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }

        LARGE_INTEGER fileSize;
        GetFileSizeEx(hFile, &fileSize);

        // Send file header: FILE_START|relativePath|size
        std::wstringstream header;
        header << relativePath << L"|" << fileSize.QuadPart;
        
        SendCommand(socket, P2PProtocol::FILE_START);
        SendString(socket, header.str());

        // Send file data in chunks
        std::vector<char> buffer(m_config.bufferSize);
        DWORD bytesRead;
        uint64_t totalSent = 0;

        while (ReadFile(hFile, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, nullptr) && bytesRead > 0) {
            if (!SendData(socket, buffer.data(), bytesRead)) {
                CloseHandle(hFile);
                return false;
            }

            totalSent += bytesRead;
            m_progress.bytesSent += bytesRead;

            // Calculate speed
            // (simplified - would use time delta in production)
        }

        CloseHandle(hFile);

        // Send file done
        SendCommand(socket, P2PProtocol::FILE_DONE);

        // Wait for ack
        std::string ack = ReceiveCommand(socket);
        return ack == P2PProtocol::CHUNK_ACK;
    }

    bool P2PTransferServer::SendData(SOCKET socket, const void* data, size_t length) {
        const char* ptr = static_cast<const char*>(data);
        size_t remaining = length;

        while (remaining > 0) {
            int sent = send(socket, ptr, static_cast<int>(remaining), 0);
            if (sent <= 0) {
                return false;
            }
            ptr += sent;
            remaining -= sent;
        }

        return true;
    }

    bool P2PTransferServer::SendCommand(SOCKET socket, const char* command) {
        std::string cmd = command;
        cmd += "\n";
        return SendData(socket, cmd.c_str(), cmd.length());
    }

    bool P2PTransferServer::SendString(SOCKET socket, const std::wstring& str) {
        // Convert wstring to UTF-8 string properly
        std::string utf8;
        utf8.reserve(str.size());
        for (wchar_t wc : str) {
            if (wc < 0x80) {
                utf8.push_back(static_cast<char>(wc));
            } else if (wc < 0x800) {
                utf8.push_back(static_cast<char>(0xC0 | (wc >> 6)));
                utf8.push_back(static_cast<char>(0x80 | (wc & 0x3F)));
            } else {
                utf8.push_back(static_cast<char>(0xE0 | (wc >> 12)));
                utf8.push_back(static_cast<char>(0x80 | ((wc >> 6) & 0x3F)));
                utf8.push_back(static_cast<char>(0x80 | (wc & 0x3F)));
            }
        }
        utf8 += "\n";
        return SendData(socket, utf8.c_str(), utf8.length());
    }

    std::string P2PTransferServer::ReceiveCommand(SOCKET socket) {
        std::string result;
        char ch;

        while (recv(socket, &ch, 1, 0) == 1) {
            if (ch == '\n') break;
            result += ch;
        }

        return result;
    }

    void P2PTransferServer::UpdateProgress(const std::wstring& status, int percent) {
        m_progress.status = status;
        m_progress.percentComplete = percent;

        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_progressCallback) {
            m_progressCallback(m_progress);
        }
    }

    // =========================================================================
    // P2PTransferClient Implementation
    // =========================================================================

    P2PTransferClient::P2PTransferClient() {
        P2PUtils::InitializeWinSock();
    }

    P2PTransferClient::~P2PTransferClient() {
        Disconnect();
        P2PUtils::CleanupWinSock();
    }

    bool P2PTransferClient::Connect(const std::wstring& serverIP, uint16_t port, const std::wstring& password) {
        if (m_connected) {
            Disconnect();
        }

        // Create socket
        m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (m_socket == INVALID_SOCKET) {
            OwLog::Error(L"Failed to create socket", L"P2PClient");
            return false;
        }

        // Connect
        struct sockaddr_in serverAddr = {};
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_port = htons(port);
        
        // Convert wstring to string properly for IP address
        std::string serverIPStr;
        serverIPStr.reserve(serverIP.size());
        for (wchar_t wc : serverIP) {
            serverIPStr.push_back(static_cast<char>(wc));
        }
        inet_pton(AF_INET, serverIPStr.c_str(), &serverAddr.sin_addr);

        if (connect(m_socket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
            OwLog::Error(L"Failed to connect to server", L"P2PClient");
            closesocket(m_socket);
            m_socket = INVALID_SOCKET;
            return false;
        }

        UpdateProgress(L"Connected to server", 5);

        // Receive hello
        std::string hello = ReceiveCommand(m_socket);
        if (hello != P2PProtocol::HELLO) {
            OwLog::Error(L"Invalid server response", L"P2PClient");
            closesocket(m_socket);
            m_socket = INVALID_SOCKET;
            return false;
        }

        // Send OK
        SendCommand(m_socket, P2PProtocol::OK);

        // Authenticate if needed
        std::string authMsg = ReceiveCommand(m_socket);
        if (authMsg == P2PProtocol::AUTH) {
            if (!Authenticate(password)) {
                OwLog::Error(L"Authentication failed", L"P2PClient");
                closesocket(m_socket);
                m_socket = INVALID_SOCKET;
                return false;
            }
        }

        m_connected = true;
        UpdateProgress(L"Authenticated", 10);
        OwLog::Success(L"Connected to P2P server", L"P2PClient");

        return true;
    }

    void P2PTransferClient::Disconnect() {
        if (m_socket != INVALID_SOCKET) {
            closesocket(m_socket);
            m_socket = INVALID_SOCKET;
        }
        m_connected = false;
    }

    bool P2PTransferClient::IsConnected() const {
        return m_connected;
    }

    void P2PTransferClient::SetProgressCallback(ProgressCallback callback) {
        m_progressCallback = callback;
    }

    bool P2PTransferClient::Authenticate(const std::wstring& password) {
        // Send password - convert wstring to string properly
        std::string pwd;
        pwd.reserve(password.size());
        for (wchar_t wc : password) {
            pwd.push_back(static_cast<char>(wc));
        }
        pwd += "\n";
        send(m_socket, pwd.c_str(), static_cast<int>(pwd.length()), 0);

        // Receive result
        std::string result = ReceiveCommand(m_socket);
        return result == P2PProtocol::AUTH_OK;
    }

    P2PResult P2PTransferClient::ReceiveProfile(const std::wstring& targetPath) {
        P2PResult result;
        result.success = false;

        if (!m_connected) {
            result.message = L"Not connected";
            return result;
        }

        m_targetPath = targetPath;

        auto startTime = std::chrono::steady_clock::now();

        // Signal ready to receive
        SendCommand(m_socket, P2PProtocol::START);

        UpdateProgress(L"Waiting for transfer...", 15);

        // Receive header (file count:total size)
        std::wstring header = ReceiveString(m_socket);
        size_t colonPos = header.find(L':');
        if (colonPos == std::wstring::npos) {
            result.message = L"Invalid header";
            return result;
        }

        m_progress.filesTotal = std::stoi(header.substr(0, colonPos));
        m_progress.bytesTotal = std::stoull(header.substr(colonPos + 1));
        m_progress.isRunning = true;

        // Send ready
        SendCommand(m_socket, P2PProtocol::OK);

        UpdateProgress(L"Receiving " + std::to_wstring(m_progress.filesTotal) + L" files", 20);

        // Create target directory
        fs::create_directories(targetPath);

        // Receive files
        while (m_connected) {
            std::string cmd = ReceiveCommand(m_socket);

            if (cmd == P2PProtocol::COMPLETE) {
                break;
            }
            else if (cmd == P2PProtocol::FILE_START) {
                if (!ReceiveFile(m_socket, targetPath)) {
                    result.message = L"Failed to receive file";
                    return result;
                }
                m_progress.filesTransferred++;

                int percent = 20 + (m_progress.filesTransferred * 75 / m_progress.filesTotal);
                UpdateProgress(m_progress.currentFile, percent);
            }
            else if (cmd == P2PProtocol::ERR) {
                result.message = L"Server error";
                return result;
            }
        }

        auto endTime = std::chrono::steady_clock::now();
        result.elapsedSeconds = std::chrono::duration<double>(endTime - startTime).count();
        result.bytesTransferred = m_progress.bytesReceived;
        result.filesTransferred = m_progress.filesTransferred;
        result.averageSpeedMBps = (result.bytesTransferred / 1024.0 / 1024.0) / result.elapsedSeconds;
        result.success = true;
        result.message = L"Transfer complete";

        m_progress.isRunning = false;
        UpdateProgress(L"Transfer complete", 100);

        return result;
    }

    bool P2PTransferClient::ReceiveFile(SOCKET socket, const std::wstring& basePath) {
        // Receive file header: relativePath|size
        std::wstring header = ReceiveString(socket);
        size_t pipePos = header.find(L'|');
        if (pipePos == std::wstring::npos) {
            return false;
        }

        std::wstring relativePath = header.substr(0, pipePos);
        uint64_t fileSize = std::stoull(header.substr(pipePos + 1));

        m_progress.currentFile = relativePath;

        // Create full path
        fs::path fullPath = fs::path(basePath) / relativePath;
        fs::create_directories(fullPath.parent_path());

        // Create file
        HANDLE hFile = CreateFileW(
            fullPath.wstring().c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);

        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }

        // Receive file data
        std::vector<char> buffer(1024 * 1024);  // 1 MB buffer
        uint64_t totalReceived = 0;

        while (totalReceived < fileSize) {
            uint64_t remaining = fileSize - totalReceived;
            size_t toReceive = static_cast<size_t>(std::min(remaining, static_cast<uint64_t>(buffer.size())));

            int received = recv(socket, buffer.data(), static_cast<int>(toReceive), 0);
            if (received <= 0) {
                CloseHandle(hFile);
                return false;
            }

            DWORD bytesWritten;
            WriteFile(hFile, buffer.data(), received, &bytesWritten, nullptr);

            totalReceived += received;
            m_progress.bytesReceived += received;
        }

        CloseHandle(hFile);

        // Receive FILE_DONE
        std::string endCmd = ReceiveCommand(socket);
        if (endCmd != P2PProtocol::FILE_DONE) {
            return false;
        }

        // Send acknowledgment
        SendCommand(socket, P2PProtocol::CHUNK_ACK);

        return true;
    }

    bool P2PTransferClient::ReceiveData(SOCKET socket, void* buffer, size_t length) {
        char* ptr = static_cast<char*>(buffer);
        size_t remaining = length;

        while (remaining > 0) {
            int received = recv(socket, ptr, static_cast<int>(remaining), 0);
            if (received <= 0) {
                return false;
            }
            ptr += received;
            remaining -= received;
        }

        return true;
    }

    std::string P2PTransferClient::ReceiveCommand(SOCKET socket) {
        std::string result;
        char ch;

        while (recv(socket, &ch, 1, 0) == 1) {
            if (ch == '\n') break;
            result += ch;
        }

        return result;
    }

    std::wstring P2PTransferClient::ReceiveString(SOCKET socket) {
        std::string utf8 = ReceiveCommand(socket);
        return std::wstring(utf8.begin(), utf8.end());
    }

    bool P2PTransferClient::SendCommand(SOCKET socket, const char* command) {
        std::string cmd = command;
        cmd += "\n";
        return send(socket, cmd.c_str(), static_cast<int>(cmd.length()), 0) > 0;
    }

    void P2PTransferClient::UpdateProgress(const std::wstring& status, int percent) {
        m_progress.status = status;
        m_progress.percentComplete = percent;

        if (m_progressCallback) {
            m_progressCallback(m_progress);
        }
    }

} // namespace MigrationTool
