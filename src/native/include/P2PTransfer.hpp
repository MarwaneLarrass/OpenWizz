// ============================================================================
// P2PTransfer.hpp - P2P Direct Transfer Module
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

#pragma once

// Prevent Windows macro conflicts
#ifdef ERROR
#undef ERROR
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <thread>
#include <mutex>
#include <cstdint>
#include <WinSock2.h>
#include <WS2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

namespace MigrationTool {

    // Forward declarations
    struct ExportOptions;

    // =========================================================================
    // P2P Structures
    // =========================================================================

    struct P2PConfig {
        std::wstring bindIP = L"0.0.0.0";
        uint16_t port = 58888;
        std::wstring password;
        bool useTLS = false;  // Future: TLS support
        int bufferSize = 1024 * 1024;  // 1 MB
        int connectionTimeout = 30000;  // 30 seconds
    };

    struct P2PProgress {
        uint64_t bytesSent = 0;
        uint64_t bytesReceived = 0;
        uint64_t bytesTotal = 0;
        int filesTransferred = 0;
        int filesTotal = 0;
        double speedMBps = 0;
        std::wstring currentFile;
        std::wstring status;
        int percentComplete = 0;
        bool isRunning = false;
    };

    struct P2PResult {
        bool success = false;
        std::wstring message;
        uint64_t bytesTransferred = 0;
        int filesTransferred = 0;
        double elapsedSeconds = 0;
        double averageSpeedMBps = 0;
    };

    // =========================================================================
    // Protocol Constants
    // =========================================================================

    namespace P2PProtocol {
        const char* const HELLO = "OPENWIZZ_HELLO";
        const char* const OK = "OPENWIZZ_OK";
        const char* const AUTH = "OPENWIZZ_AUTH";
        const char* const AUTH_OK = "OPENWIZZ_AUTH_OK";
        const char* const AUTH_FAIL = "OPENWIZZ_AUTH_FAIL";
        const char* const START = "OPENWIZZ_START";
        const char* const CHUNK = "OPENWIZZ_CHUNK";
        const char* const CHUNK_ACK = "OPENWIZZ_CHUNK_ACK";
        const char* const FILE_START = "OPENWIZZ_FILE_START";
        const char* const FILE_DONE = "OPENWIZZ_FILE_END";  // Renamed to avoid macro conflict
        const char* const COMPLETE = "OPENWIZZ_COMPLETE";
        const char* const ERR = "OPENWIZZ_ERROR";  // Renamed to avoid macro conflict
        const char* const CANCEL = "OPENWIZZ_CANCEL";
        
        const uint32_t PROTOCOL_VERSION = 1;
        const uint32_t MAX_CHUNK_SIZE = 1024 * 1024;  // 1 MB
    }

    // =========================================================================
    // P2P Transfer Server (Source PC)
    // =========================================================================

    class P2PTransferServer {
    public:
        P2PTransferServer();
        ~P2PTransferServer();

        // Server lifecycle
        bool Start(const P2PConfig& config);
        void Stop();
        bool IsRunning() const;

        // Transfer
        P2PResult SendProfile(
            const std::wstring& username,
            const std::wstring& profilePath,
            const ExportOptions& options);

        // Progress callback
        using ProgressCallback = std::function<void(const P2PProgress&)>;
        void SetProgressCallback(ProgressCallback callback);

        // Connection info
        std::wstring GetServerIP() const;
        uint16_t GetPort() const;
        std::wstring GetConnectionString() const;

    private:
        SOCKET m_listenSocket = INVALID_SOCKET;
        SOCKET m_clientSocket = INVALID_SOCKET;
        std::atomic<bool> m_running{false};
        std::thread m_serverThread;
        std::mutex m_mutex;
        P2PConfig m_config;
        P2PProgress m_progress;
        ProgressCallback m_progressCallback;

        void ServerLoop();
        bool HandleClient(SOCKET clientSocket);
        bool Authenticate(SOCKET clientSocket);
        bool SendFile(SOCKET socket, const std::wstring& filePath, const std::wstring& relativePath);
        bool SendData(SOCKET socket, const void* data, size_t length);
        bool SendCommand(SOCKET socket, const char* command);
        bool SendString(SOCKET socket, const std::wstring& str);
        std::string ReceiveCommand(SOCKET socket);
        void UpdateProgress(const std::wstring& status, int percent);
        std::wstring GetLocalIP();
    };

    // =========================================================================
    // P2P Transfer Client (Target PC)
    // =========================================================================

    class P2PTransferClient {
    public:
        P2PTransferClient();
        ~P2PTransferClient();

        // Connection
        bool Connect(const std::wstring& serverIP, uint16_t port, const std::wstring& password);
        void Disconnect();
        bool IsConnected() const;

        // Receive profile
        P2PResult ReceiveProfile(const std::wstring& targetPath);

        // Progress callback
        using ProgressCallback = std::function<void(const P2PProgress&)>;
        void SetProgressCallback(ProgressCallback callback);

    private:
        SOCKET m_socket = INVALID_SOCKET;
        std::atomic<bool> m_connected{false};
        P2PProgress m_progress;
        ProgressCallback m_progressCallback;
        std::wstring m_targetPath;

        bool Authenticate(const std::wstring& password);
        bool ReceiveFile(SOCKET socket, const std::wstring& basePath);
        bool ReceiveData(SOCKET socket, void* buffer, size_t length);
        std::string ReceiveCommand(SOCKET socket);
        std::wstring ReceiveString(SOCKET socket);
        bool SendCommand(SOCKET socket, const char* command);
        void UpdateProgress(const std::wstring& status, int percent);
    };

    // =========================================================================
    // Utility Functions
    // =========================================================================

    namespace P2PUtils {
        bool InitializeWinSock();
        void CleanupWinSock();
        std::wstring GetLocalIPAddress();
        bool IsPortAvailable(uint16_t port);
        std::wstring GeneratePassword(int length = 6);
    }

} // namespace MigrationTool
