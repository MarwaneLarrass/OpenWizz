# GenerateResxFromJson.ps1
# Generates RESX files from JSON language files
# Run from the ui\ directory: .\Scripts\GenerateResxFromJson.ps1

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent $ScriptDir

Push-Location $ProjectRoot

try {
    Write-Host "=== RESX Generator from JSON ===" -ForegroundColor Cyan
    Write-Host "Working directory: $ProjectRoot"

    # RESX header template
    $resxHeader = @'
<?xml version="1.0" encoding="utf-8"?>
<root>
  <xsd:schema id="root" xmlns="" xmlns:xsd="http://www.w3.org/2001/XMLSchema" xmlns:msdata="urn:schemas-microsoft-com:xml-msdata">
    <xsd:import namespace="http://www.w3.org/XML/1998/namespace" />
    <xsd:element name="root" msdata:IsDataSet="true">
      <xsd:complexType>
        <xsd:choice maxOccurs="unbounded">
          <xsd:element name="metadata">
            <xsd:complexType>
              <xsd:sequence>
                <xsd:element name="value" type="xsd:string" minOccurs="0" />
              </xsd:sequence>
              <xsd:attribute name="name" use="required" type="xsd:string" />
              <xsd:attribute name="type" type="xsd:string" />
              <xsd:attribute name="mimetype" type="xsd:string" />
              <xsd:attribute ref="xml:space" />
            </xsd:complexType>
          </xsd:element>
          <xsd:element name="assembly">
            <xsd:complexType>
              <xsd:attribute name="alias" type="xsd:string" />
              <xsd:attribute name="name" type="xsd:string" />
            </xsd:complexType>
          </xsd:element>
          <xsd:element name="data">
            <xsd:complexType>
              <xsd:sequence>
                <xsd:element name="value" type="xsd:string" minOccurs="0" msdata:Ordinal="1" />
                <xsd:element name="comment" type="xsd:string" minOccurs="0" msdata:Ordinal="2" />
              </xsd:sequence>
              <xsd:attribute name="name" type="xsd:string" use="required" msdata:Ordinal="1" />
              <xsd:attribute name="type" type="xsd:string" msdata:Ordinal="3" />
              <xsd:attribute name="mimetype" type="xsd:string" msdata:Ordinal="4" />
              <xsd:attribute ref="xml:space" />
            </xsd:complexType>
          </xsd:element>
          <xsd:element name="resheader">
            <xsd:complexType>
              <xsd:sequence>
                <xsd:element name="value" type="xsd:string" minOccurs="0" msdata:Ordinal="1" />
              </xsd:sequence>
              <xsd:attribute name="name" type="xsd:string" use="required" />
            </xsd:complexType>
          </xsd:element>
        </xsd:choice>
      </xsd:complexType>
    </xsd:element>
  </xsd:schema>
  <resheader name="resmimetype">
    <value>text/microsoft-resx</value>
  </resheader>
  <resheader name="version">
    <value>2.0</value>
  </resheader>
  <resheader name="reader">
    <value>System.Resources.ResXResourceReader, System.Windows.Forms, Version=4.0.0.0, Culture=neutral, PublicKeyToken=b77a5c561934e089</value>
  </resheader>
  <resheader name="writer">
    <value>System.Resources.ResXResourceWriter, System.Windows.Forms, Version=4.0.0.0, Culture=neutral, PublicKeyToken=b77a5c561934e089</value>
  </resheader>
'@

    function Convert-JsonToResx {
        param(
            [string]$JsonPath,
            [string]$ResxPath
        )
        
        Write-Host "`nConverting: $JsonPath -> $ResxPath" -ForegroundColor Yellow
        
        if (-not (Test-Path $JsonPath)) {
            Write-Host "  ERROR: JSON file not found: $JsonPath" -ForegroundColor Red
            return $false
        }
        
        $json = Get-Content $JsonPath -Raw -Encoding UTF8 | ConvertFrom-Json
        $entries = New-Object System.Text.StringBuilder
        $count = 0
        
        foreach ($prop in $json.PSObject.Properties) {
            # Skip metadata/comment keys
            if ($prop.Name.StartsWith("_")) { continue }
            
            # Convert key format: "App.Title" -> "App_Title"
            $resxKey = $prop.Name -replace '\.', '_'
            
            # XML escape the value
            $value = $prop.Value
            $value = $value -replace '&', '&amp;'
            $value = $value -replace '<', '&lt;'
            $value = $value -replace '>', '&gt;'
            $value = $value -replace '"', '&quot;'
            $value = $value -replace "'", '&apos;'
            
            [void]$entries.AppendLine("  <data name=`"$resxKey`" xml:space=`"preserve`">")
            [void]$entries.AppendLine("    <value>$value</value>")
            [void]$entries.AppendLine("  </data>")
            $count++
        }
        
        $resxContent = $resxHeader + "`n" + $entries.ToString() + "</root>"
        
        # Ensure directory exists
        $dir = Split-Path -Parent $ResxPath
        if (-not (Test-Path $dir)) {
            New-Item -ItemType Directory -Path $dir -Force | Out-Null
        }
        
        # Write with UTF-8 BOM for Visual Studio compatibility
        [System.IO.File]::WriteAllText($ResxPath, $resxContent, [System.Text.UTF8Encoding]::new($true))
        
        Write-Host "  Created with $count entries" -ForegroundColor Green
        return $true
    }

    # Define file mappings
    $mappings = @(
        @{ Json = "Languages\en.json"; Resx = "Properties\Resources.resx" },
        @{ Json = "Languages\fr.json"; Resx = "Properties\Resources.fr.resx" },
        @{ Json = "Languages\es.json"; Resx = "Properties\Resources.es.resx" },
        @{ Json = "Languages\de.json"; Resx = "Properties\Resources.de.resx" }
    )

    $success = 0
    $failed = 0

    foreach ($map in $mappings) {
        if (Convert-JsonToResx -JsonPath $map.Json -ResxPath $map.Resx) {
            $success++
        } else {
            $failed++
        }
    }

    Write-Host "`n=== Summary ===" -ForegroundColor Cyan
    Write-Host "Successfully converted: $success files" -ForegroundColor Green
    if ($failed -gt 0) {
        Write-Host "Failed: $failed files" -ForegroundColor Red
    }

    Write-Host "`nREsx files created in Properties\ folder:"
    Get-ChildItem "Properties\*.resx" | ForEach-Object { 
        Write-Host "  - $($_.Name) ($([math]::Round($_.Length/1024, 1)) KB)" -ForegroundColor Gray 
    }

    Write-Host "`nDone!" -ForegroundColor Green
}
finally {
    Pop-Location
}
