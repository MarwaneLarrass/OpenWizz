# OpenWizz Installer Architecture Configuration

## Summary of Changes

### 1. Fixed Solution Configuration Issue ✅
**Problem:** The solution file `ui.slnx` referenced "Any CPU" platform configuration that didn't exist in the project.

**Solution:** Updated `ui.slnx` to only reference the `x64` platform, which matches the project's supported configurations:
- Debug|x64
- Release|x64

### 2. MSI Installer Architecture Handling ✅

**Current Design (Correct):**
The application **requires** 64-bit Windows because:
- Profile migration needs direct access to 64-bit registry keys
- Running on 32-bit would cause Wow6432Node registry redirection, breaking functionality
- The native DLL components are 64-bit only

**Installer Behavior:**
The WiX installer (`Product.wxs`) already includes proper architecture detection:
```xml
<Launch Condition="VersionNT64"
        Message="OpenWizz requires a 64-bit operating system." />
```

All components are marked with `Bitness="always64"` ensuring 64-bit installation.

### 3. Enhanced Installer Bundle (Optional) 🆕

Created a new WiX Bundle bootstrapper that provides better user experience:

**Files Added:**
- `Installer\Bundle.wxs` - Bundle definition with architecture detection
- `Installer\OpenWizz.Bundle.wixproj` - Bundle project file
- `Installer\BootstrapperStrings.wxl` - Localized strings for bootstrapper UI

**Features:**
- Automatically detects if the system is 32-bit or 64-bit
- Shows friendly error message on 32-bit systems before attempting installation
- Provides modern installation UI
- Supports repair and uninstall operations
- Option to launch the application after installation

**To build the bundle:**
```powershell
# Build the MSI first
msbuild Installer\OpenWizz.Installer.wixproj /p:Configuration=Release /p:Platform=x64

# Then build the bundle
msbuild Installer\OpenWizz.Bundle.wixproj /p:Configuration=Release /p:Platform=x64
```

## Architecture Support Decision

### Why Only 64-bit?

1. **Registry Access:** The application needs to access the native 64-bit registry. On 32-bit systems or 32-bit processes, Windows redirects registry access to Wow6432Node, which would break profile migration.

2. **Native Dependencies:** The C++ DLL (`dll.vcxproj`) is built for x64 architecture and contains native code for performance-critical operations.

3. **Modern Systems:** Windows 10 64-bit is the minimum supported OS, and virtually all modern systems are 64-bit.

### If You Need 32-bit Support

To support 32-bit systems, you would need to:

1. **Modify Project Configuration:**
   - Add x86 platform to `OpenWizz.UI.csproj`
   - Change `<Platforms>x64</Platforms>` to `<Platforms>x86;x64</Platforms>`
   - Update `<RuntimeIdentifier>` conditionally: `win-x86` or `win-x64`
   - Remove the hardcoded `<PlatformTarget>x64</PlatformTarget>`

2. **Update Native Code:**
   - Build the C++ DLL for both x86 and x64
   - Update registry access code to work correctly with Wow6432Node redirection
   - Test thoroughly on 32-bit systems

3. **Create Dual Installers:**
   - Build separate MSI packages for x86 and x64
   - Update Bundle.wxs to install the appropriate package based on OS architecture

4. **Update Solution File:**
   - Add x86 platform configuration to `ui.slnx`

## Current Status

✅ **Solution configuration issue:** FIXED  
✅ **MSI architecture detection:** Already implemented correctly  
🆕 **Enhanced bundle installer:** Created (optional, provides better UX)  
⚠️ **32-bit support:** Not implemented (by design, requires architecture changes)

## Recommendations

1. **Use the current 64-bit only approach** - It's correct for your application's requirements
2. **Optional:** Build and use the new Bundle installer for better user experience
3. **Do not add 32-bit support** unless you also modify the registry access code to handle Wow6432Node properly

## Testing

After building, you'll have:
- `OpenWizz.msi` - The MSI installer (64-bit only)
- `OpenWizzSetup.exe` - The bundle bootstrapper (recommended for distribution)

Both will correctly detect and block installation on 32-bit systems with appropriate error messages.
