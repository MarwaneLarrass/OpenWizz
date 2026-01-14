$filtersXml = @"
<?xml version="1.0" encoding="utf-8"?>
<Project ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup>
    <Filter Include="Source Files">
      <UniqueIdentifier>{4FC737F1-C7A5-4376-A066-2A32D752A2FF}</UniqueIdentifier>
      <Extensions>cpp;c;cc;cxx;c++;cppm;ixx;def;odl;idl;hpj;bat;asm;asmx</Extensions>
    </Filter>
    <Filter Include="Source Files\Core">
      <UniqueIdentifier>{93995380-89BD-4b04-88EB-625FBE52EBFB}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\System">
      <UniqueIdentifier>{67DA6AB6-F800-4c08-8B7A-83BB121AAD01}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\IO">
      <UniqueIdentifier>{A7B3C4D5-E6F7-4890-ABCD-123456789ABC}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\Utilities">
      <UniqueIdentifier>{B8C4D5E6-F708-4901-BCDE-234567890BCD}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\UI">
      <UniqueIdentifier>{C9D5E6F7-0819-4012-CDEF-345678901CDE}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\Interop">
      <UniqueIdentifier>{DAE6F708-192A-4123-DEF0-456789012DEF}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\Crypto">
      <UniqueIdentifier>{E1F70819-2A3B-4234-EF01-567890123EF0}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\Integrity">
      <UniqueIdentifier>{F2081920-3B4C-4345-F012-678901234F01}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\Privacy">
      <UniqueIdentifier>{03192031-4C5D-4456-0123-789012345012}</UniqueIdentifier>
    </Filter>
    <Filter Include="Source Files\Tests">
      <UniqueIdentifier>{14203142-5D6E-4567-1234-890123456123}</UniqueIdentifier>
    </Filter>
    <Filter Include="Header Files">
      <UniqueIdentifier>{25314253-6E7F-4678-2345-901234567234}</UniqueIdentifier>
      <Extensions>h;hh;hpp;hxx;h++;hm;inl;inc;ipp;xsd</Extensions>
    </Filter>
  </ItemGroup>
  <!-- Source Files - Root -->
  <ItemGroup>
    <ClCompile Include="..\main\main.cpp">
      <Filter>Source Files</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - Core -->
  <ItemGroup>
    <ClCompile Include="..\main\core\CoreApi.cpp">
      <Filter>Source Files\Core</Filter>
    </ClCompile>
    <ClCompile Include="..\main\core\ProfileManager.cpp">
      <Filter>Source Files\Core</Filter>
    </ClCompile>
    <ClCompile Include="..\main\core\SessionEnumerator.cpp">
      <Filter>Source Files\Core</Filter>
    </ClCompile>
    <ClCompile Include="..\main\core\OperationCallback.cpp">
      <Filter>Source Files\Core</Filter>
    </ClCompile>
    <ClCompile Include="..\main\core\UserAccountManager.cpp">
      <Filter>Source Files\Core</Filter>
    </ClCompile>
    <ClCompile Include="..\main\core\UserManifest.cpp">
      <Filter>Source Files\Core</Filter>
    </ClCompile>
    <ClCompile Include="..\main\core\Types.cpp">
      <Filter>Source Files\Core</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - System -->
  <ItemGroup>
    <ClCompile Include="..\main\system\FileSystemCopier.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\Privileges.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\RegistryEngine.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\RegistryRemapping.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\SecurityValidator.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\ShellFolderRedirection.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\SidTranslation.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\VssManager.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\VssEnforcer.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\WifiExporter.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\P2PTransfer.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
    <ClCompile Include="..\main\system\MigrationAuditor.cpp">
      <Filter>Source Files\System</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - IO -->
  <ItemGroup>
    <ClCompile Include="..\main\io\Compression.cpp">
      <Filter>Source Files\IO</Filter>
    </ClCompile>
    <ClCompile Include="..\main\io\Config.cpp">
      <Filter>Source Files\IO</Filter>
    </ClCompile>
    <ClCompile Include="..\main\io\DependencyManager.cpp">
      <Filter>Source Files\IO</Filter>
    </ClCompile>
    <ClCompile Include="..\main\io\Paths.cpp">
      <Filter>Source Files\IO</Filter>
    </ClCompile>
    <ClCompile Include="..\main\io\AsyncFileOperations.cpp">
      <Filter>Source Files\IO</Filter>
    </ClCompile>
    <ClCompile Include="..\main\io\ProcessRunner.cpp">
      <Filter>Source Files\IO</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - Utilities -->
  <ItemGroup>
    <ClCompile Include="..\main\util\ErrorHandling.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\ForensicMode.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\Logging.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\MigrationReportGenerator.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\PerformanceMonitor.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\RegistryExporter.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\SettingsManager.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\SmartFilter.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\StringUtils.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\SystemEssentials.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\ValidationUtils.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\OperationLogger.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
    <ClCompile Include="..\main\util\DomainResolutionCache.cpp">
      <Filter>Source Files\Utilities</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - UI -->
  <ItemGroup>
    <ClCompile Include="..\main\ui\UIHelper.cpp">
      <Filter>Source Files\UI</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - Interop -->
  <ItemGroup>
    <ClCompile Include="..\main\interop\CoreApiInterop.cpp">
      <Filter>Source Files\Interop</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - Crypto -->
  <ItemGroup>
    <ClCompile Include="..\main\crypto\CryptoEngine.cpp">
      <Filter>Source Files\Crypto</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - Integrity -->
  <ItemGroup>
    <ClCompile Include="..\main\integrity\IntegrityVerifier.cpp">
      <Filter>Source Files\Integrity</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - Privacy -->
  <ItemGroup>
    <ClCompile Include="..\main\privacy\SanitizationFilter.cpp">
      <Filter>Source Files\Privacy</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Source Files - Tests -->
  <ItemGroup>
    <ClCompile Include="..\main\tests\MigrationTestSuite.cpp">
      <Filter>Source Files\Tests</Filter>
    </ClCompile>
    <ClCompile Include="..\main\tests\TestRunner.cpp">
      <Filter>Source Files\Tests</Filter>
    </ClCompile>
    <ClCompile Include="..\main\tests\Test_EdgeCases.cpp">
      <Filter>Source Files\Tests</Filter>
    </ClCompile>
    <ClCompile Include="..\main\tests\Test_FileSystem.cpp">
      <Filter>Source Files\Tests</Filter>
    </ClCompile>
    <ClCompile Include="..\main\tests\Test_ManifestLogic.cpp">
      <Filter>Source Files\Tests</Filter>
    </ClCompile>
    <ClCompile Include="..\main\tests\Test_UserManagement.cpp">
      <Filter>Source Files\Tests</Filter>
    </ClCompile>
  </ItemGroup>
  <!-- Header Files -->
  <ItemGroup>
    <ClInclude Include="..\main\header\Common.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\Compression.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\Config.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\CoreApi.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\CoreApiInterop.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\CryptoEngine.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\DependencyManager.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\DomainResolutionCache.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ErrorHandling.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\FileSystemCopier.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ForensicMode.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\IntegrityVerifier.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\Logging.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\MigrationAuditor.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\MigrationReportGenerator.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\MigrationTestSuite.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\OperationCallback.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\OperationLogger.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\P2PTransfer.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\AsyncFileOperations.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\Paths.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\PerformanceMonitor.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\Privileges.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ProcessRunner.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ProfileManager.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ProgressCallback.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ProgressTracking.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\RegistryEngine.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\RegistryExporter.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\RegistryRemapping.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\SanitizationFilter.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ScopedHandle.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\SecurityValidator.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\SessionEnumerator.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\SettingsManager.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ShellFolderRedirection.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\SidTranslation.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\SmartFilter.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\StringUtils.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\SystemEssentials.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\UIHelper.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\UserAccountManager.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\UserManifest.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\ValidationUtils.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\VssEnforcer.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\VssHelper.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\WifiExporter.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
    <ClInclude Include="..\main\header\WifiExportResult.hpp">
      <Filter>Header Files</Filter>
    </ClInclude>
  </ItemGroup>
</Project>
"@
[System.IO.File]::WriteAllText("$PSScriptRoot\..\lib\OpenWizz.Core.vcxproj.filters", $filtersXml, [System.Text.UTF8Encoding]::new($false))
