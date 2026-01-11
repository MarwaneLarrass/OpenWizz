# OpenWizz Unit Test Plan - Phase 3

## Overview
This document outlines the comprehensive unit test strategy for OpenWizz after completing Phase 1 (Hardening & Advanced Features) and Phase 2 (P2P Implementation).

## Test Categories

### 1. Core API Tests (C++)

#### 1.1 ProfileManager Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| PM-001 | EnumerateProfiles | Verify all user profiles are detected | High |
| PM-002 | ExportProfileBasic | Export profile without compression | High |
| PM-003 | ExportProfileCompressed | Export profile with ZIP compression | High |
| PM-004 | ExportProfileWithPassword | Export with password protection | Medium |
| PM-005 | ImportProfileBasic | Import profile to new user | High |
| PM-006 | ImportProfileMerge | Import and merge with existing user | Medium |
| PM-007 | ExportProgressCallback | Verify progress callbacks fire correctly | Medium |
| PM-008 | CancelExportOperation | Verify export cancellation works | Medium |

#### 1.2 AsyncFileOperations Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| AFO-001 | CopyDirectory | Copy directory tree with verification | High |
| AFO-002 | CopyLargeFiles | Copy files > 1GB correctly | High |
| AFO-003 | SHA256Checksum | Verify checksum calculation | High |
| AFO-004 | ParallelCopy | Verify multi-threaded copy works | Medium |
| AFO-005 | PauseResume | Pause and resume operation | Medium |
| AFO-006 | ExcludePatterns | Verify pattern exclusion works | Medium |
| AFO-007 | ProgressReporting | Verify speed and ETA accuracy | Low |

#### 1.3 SmartFilter Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| SF-001 | ScanProfile | Scan profile and build folder tree | High |
| SF-002 | ApplyMinimalProfile | Apply Minimal filter profile | High |
| SF-003 | ApplyStandardProfile | Apply Standard filter profile | High |
| SF-004 | ApplyCompleteProfile | Apply Complete filter profile | High |
| SF-005 | ApplyNoCacheProfile | Apply NoCache filter profile | High |
| SF-006 | ExcludeFolder | Exclude specific folder | Medium |
| SF-007 | ExcludeLargeFiles | Exclude files above size threshold | Medium |
| SF-008 | CalculateSelectedSize | Calculate selected size correctly | High |
| SF-009 | DetectJunctions | Detect and skip junction points | Medium |

#### 1.4 DeadDiskRecovery Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| DDR-001 | ListDisks | List all available disks | High |
| DDR-002 | DetectWindowsInstall | Detect Windows installation on disk | High |
| DDR-003 | ScanOfflineProfiles | Scan profiles on offline disk | High |
| DDR-004 | ExportOfflineProfile | Export profile from offline disk | High |
| DDR-005 | LoadOfflineRegistry | Load offline registry hive | Medium |
| DDR-006 | ExtractWiFiProfiles | Extract WiFi profiles from offline disk | Medium |

#### 1.5 P2PTransfer Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| P2P-001 | ServerStart | Start P2P server on port | High |
| P2P-002 | ClientConnect | Client connect to server | High |
| P2P-003 | Authentication | Verify password authentication | High |
| P2P-004 | TransferSmallFile | Transfer small file (<1MB) | High |
| P2P-005 | TransferLargeFile | Transfer large file (>100MB) | Medium |
| P2P-006 | TransferDirectory | Transfer full directory | High |
| P2P-007 | TransferProgress | Verify progress callbacks | Medium |
| P2P-008 | TransferCancel | Cancel transfer mid-stream | Medium |
| P2P-009 | ReconnectOnError | Handle network errors gracefully | Low |

### 2. C# Interop Tests

#### 2.1 CoreApiService Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| CAS-001 | Initialize | Initialize CoreApiService | High |
| CAS-002 | GetProfiles | Get list of profiles | High |
| CAS-003 | ExportProfile | Export profile via interop | High |
| CAS-004 | ImportProfile | Import profile via interop | High |
| CAS-005 | DisposeCleanup | Verify proper resource cleanup | High |

#### 2.2 AdvancedInterop Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| AI-001 | SmartFilterCreate | Create SmartFilter instance | High |
| AI-002 | SmartFilterScan | Scan profile via interop | High |
| AI-003 | SmartFilterDispose | Dispose SmartFilter properly | High |
| AI-004 | DeadDiskCreate | Create DeadDiskRecovery instance | High |
| AI-005 | DeadDiskListDisks | List disks via interop | High |
| AI-006 | DeadDiskDispose | Dispose DeadDiskRecovery properly | High |

#### 2.3 ManagedSmartFilter Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| MSF-001 | ScanProfileAsync | Async scan profile | High |
| MSF-002 | ApplyFilterProfile | Apply filter profile | High |
| MSF-003 | CalculateSize | Calculate selected size | High |
| MSF-004 | ExcludeFolder | Exclude folder via managed API | Medium |
| MSF-005 | CancellationToken | Cancel scan via token | Medium |

#### 2.4 ManagedDeadDiskRecovery Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| MDDR-001 | ListDisksAsync | Async list disks | High |
| MDDR-002 | ScanProfilesAsync | Async scan profiles | High |
| MDDR-003 | ExportProfileAsync | Async export profile | High |
| MDDR-004 | ValidateWindowsInstall | Validate Windows installation | Medium |

### 3. Integration Tests

#### 3.1 End-to-End Export/Import
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| E2E-001 | ExportImportRoundtrip | Full export then import cycle | Critical |
| E2E-002 | ExportWithSmartFilter | Export with filtering enabled | High |
| E2E-003 | ImportToNewUser | Import to newly created user | High |
| E2E-004 | ExportProgressToUI | Export with progress to UI | Medium |

#### 3.2 UI Integration Tests
| Test ID | Test Name | Description | Priority |
|---------|-----------|-------------|----------|
| UI-001 | ProfileListDisplay | Display profiles in UI | High |
| UI-002 | ExportQueueProcessing | Queue manager processes exports | High |
| UI-003 | ImportQueueProcessing | Queue manager processes imports | High |
| UI-004 | ProgressBarUpdates | Progress bar updates correctly | Medium |
| UI-005 | CancelFromUI | Cancel operation from UI | Medium |

## Test Environment Requirements

### Hardware
- Windows 10/11 x64 machine
- Minimum 8GB RAM
- SSD for performance tests
- Secondary disk or USB drive for Dead Disk tests
- Two machines on same network for P2P tests

### Software
- Visual Studio 2024 with C++ and .NET workloads
- .NET 10 SDK
- Windows SDK 10.0.26100 or later

## Test Data Setup

### Profile Test Data
```
TestProfiles/
??? SmallProfile/     (< 100 MB)
?   ??? Desktop/
?   ??? Documents/
?   ??? NTUSER.DAT
??? MediumProfile/    (500 MB - 2 GB)
?   ??? Desktop/
?   ??? Documents/
?   ??? Downloads/
?   ??? Pictures/
?   ??? AppData/
??? LargeProfile/     (> 5 GB)
    ??? (all folders)
    ??? Videos/       (large files)
```

### Mock Offline Disk
Create a folder structure mimicking offline Windows:
```
MockOfflineDisk/
??? Windows/
?   ??? System32/
?       ??? config/
?           ??? SOFTWARE
??? Users/
?   ??? TestUser1/
?   ?   ??? NTUSER.DAT
?   ??? TestUser2/
?       ??? NTUSER.DAT
??? ProgramData/
    ??? Microsoft/
        ??? Wlansvc/
            ??? Profiles/
```

## Test Execution Order

1. **Phase 1: Unit Tests (C++)**
   - Run all core module tests
   - Verify DLL exports work

2. **Phase 2: Interop Tests (C#)**
   - Test P/Invoke bindings
   - Test managed wrappers

3. **Phase 3: Integration Tests**
   - End-to-end workflows
   - UI integration

4. **Phase 4: Performance Tests**
   - Large file transfers
   - Parallel operations

## Success Criteria

- All Critical priority tests pass
- 95% of High priority tests pass
- 80% of Medium priority tests pass
- No memory leaks detected
- No crash bugs in normal operation

## Reporting

Test results should include:
- Test ID and name
- Pass/Fail status
- Execution time
- Error message (if failed)
- Stack trace (if crash)

## Automated Test Framework

Recommended frameworks:
- **C++ Tests**: Google Test (gtest)
- **C# Tests**: xUnit or NUnit
- **UI Tests**: UI Automation (optional)

Example test structure:
```cpp
// C++ Test Example
TEST(SmartFilterTest, ScanProfile) {
    SmartFilter filter;
    FolderInfo root = filter.ScanProfile(L"C:\\Users\\TestUser");
    EXPECT_FALSE(root.name.empty());
    EXPECT_GT(root.sizeBytes, 0);
}
```

```csharp
// C# Test Example
[Fact]
public async Task SmartFilter_ScanProfile_ReturnsValidData()
{
    using var filter = new ManagedSmartFilter();
    int folderCount = await filter.ScanProfileAsync(@"C:\Users\TestUser");
    Assert.True(folderCount >= 0);
}
```

---
**Document Version**: 1.0
**Last Updated**: Phase 3 Implementation
**Author**: OpenWizz Development Team
