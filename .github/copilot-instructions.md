# OPENWIZZ AI PERSISTENT MEMORY & SYSTEM CONTEXT

## 📌 1. PROJECT IDENTIFICATION
**Project Name:** OpenWizz (Open Source User Profile Migration Tool - GNU GPLv3)  
**Concept:** A portable, "Transwiz-like" utility to capture (Export) and restore (Import) Windows User Profiles.  
**Goal:** Enable seamless profile migration between machines (e.g., Windows 10 to Windows 11) without requiring installation or pre-existing dependencies on the target system.

## 🏗 2. TECHNICAL ARCHITECTURE
The solution follows a strictly decoupled Hybrid Architecture:

### A. The "Core" (Native Backend)
- **Language:** C++ (Modern Standards: C++17/20).
- **Format:** Dynamic Link Library (dll\dll.vcxproj) & Static Lib (lib\OpenWizz.Core.vcxproj). Console app for debugging (app\main.vcxproj).
- **Responsibilities:**
  - **High-Performance I/O:** Reading/Writing gigabytes of small files efficiently.
  - **System Privileges:** Interacting with Win32 APIs (NetUserAdd, LsaAddAccountRights, AdjustTokenPrivileges) that require elevated Administrator rights.
  - **Compression Engine:** Wrapper logic for ar.exe (native) and 7z.exe (embedded/portable) to handle archiving.
  - **VSS (Volume Shadow Copy):** To capture locked files (registry hives like NTUSER.DAT) during export.

### B. The "Interface" (Frontend)
- **Language:** C# (.NET / WPF).
- **Format:** Windows Executable (src\dotnet\OpenWizz.UI).
- **Responsibilities:** User Interaction (Wizard-style UI), Dependency Injection (Checking for 7z.exe), Process Orchestration (Calling DLL via P/Invoke), Progress Visualization (Parsing callbacks/logs from C++).

## 🚀 3. OPERATIONAL CONSTRAINTS & CODING RULES (STRICT)
1. **The PowerShell / Scripting Rule:** If a script, command chain, or configuration step is > 3 lines, DO NOT suggest pasting it into the terminal. Instruct to create a .ps1 or .bat file (e.g., setup.ps1) and provide a single execution command.
2. **Portable Mode (Zero-Install):** Must run from a USB stick. Must handle missing 3rd-party tools gracefully. Do not require VC++ Redistributables if they can be avoided or detected properly.
3. **Never Hide Errors (Silent Failure Intolerance):** Any external process call must capture Exit Codes AND Standard Error. Interop errors must bubble up structurally to the UI as structured data or specific error codes (never just bool). Ensure all file I/O operations log to disk (export.log, import.log). Validate sizes via "Zero-Byte Check".
4. **C++ Standards:** Use RAII, smart pointers, std::filesystem. No raw malloc/free. Maintain strict type safety across boundaries. Export using extern "C". Resolve SonarQube & compiler warnings properly, don't just hide them.
5. **C# Standards:** Enforce safe P/Invoke patterns. Use MVVM for WPF. Ensure QueueManager concurrency hardening: guard immediate operations when processing is active, keep lifecycle symmetry with QueueCompleted events, avoid side effects in LINQ projections, and prefer async dispatcher calls over synchronous UI invocation. **Avoid duplication of methods in large files (e.g., QueueManager) and ensure uniqueness of definitions before finalization.**
6. **File Size Limit:** Refactor code into semantic files rather than creating source files > 800 lines (unless splitting causes severe perf issues). 
7. **User Profile Removal:** Always delete `.bak` backup registry keys in `ProfileList` and `ProfileGuid`, along with additional registry caches (Search Index, Group Policy cache, Identity Store) when explicitly attempting to fully remove a user profile from Windows.
8. **If you are looking for more context about the solution, don't forget to check the "OpenWizz/docs/ai" folder in the root directory. It contains a high-level overview of the project, its goals, and its architecture.

## 🧠 4. CORE FUNCTIONALITIES & DEEP TECHNICAL DETAILS

### Export (Backup)
- Identify all local user profiles (exclude System/Network).
- Use VSS to snapshot C:\Users\username.
- Stream data to compressed archive (.wizz, .zip, .7z), handling Long Paths & Unicode.

### Import (Restore)
- Extract archive directly to target C:\Users\ path or temp directory.
- Create user via NetUserAdd if missing. Ensure Local Admin rights if requested.
- **Security Translation (ACL/Permissions):** Read DACL of restored folders. Remove old SID and replace with the new SID. Propagate inheritance.
- **Account Management:**
  - *Local:* PrincipalContext(ContextType.Machine).
  - *Domain (AD):* PrincipalContext(ContextType.Domain) to validate account & fetch SID.
  - *Azure AD (Entra ID):* Support cloud-joined Microsoft accounts (AzureAD\NomUtilisateur), requiring Windows Entra ID SID generation logic.

### ⚠️ Pitfalls to Avoid (Crucial)
- **UWP / Appx Packages:** Modern apps store data in AppData\Local\Packages. Permissions are managed by the ALL APPLICATION PACKAGES SID. Breaking these ACLs ruins the Start Menu and default apps on the target.
- **DPAPI (AppData\Roaming\Microsoft\Protect):** Contains encryption keys (Chrome passwords, EFS). DPAPI is tied to the user's password. It must be migrated carefully; otherwise, saved passwords will be unreadable.
- **Long Paths (MAX_PATH):** AppData heavily exceeds 260 chars. Use modern libs or prepend \\?\ to paths.
- **Registry Modification (The Core Engine):**
  - Use RegLoadKey, RegSaveKey, RegUnLoadKey (from Advapi32.dll) to mount NTUSER.DAT into HKEY_USERS\TEMP_MIGRATE.
  - Recursively parse keys/values.
  - Replace REG_SZ strings containing old path (C:\Users\OldUser -> C:\Users\NewUser).
  - Replace REG_BINARY and Key Permissions containing old SID with new SID.

### 💡 Advanced Modern Features
- Direct Network/Cloud backup (SMB/SSH to NAS, S3).
- Live Migration (Peer-to-Peer TCP + TLS).
- Comprehensive CLI (e.g., ModernMigrate.exe /backup "Jean" /out "\\nas" /quiet).
- HTML/JSON reports post-migration.

## 🎯 5. DEFINITION OF DONE (DoD)
- No warnings (Level 1-3 in Release).
- Accurate Log Output (verifiable, detailed trace).
- Validated "Zero-Byte Check" files.
- Portable tests continue to pass without a local 7z environment.
