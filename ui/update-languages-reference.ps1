#!/usr/bin/env powershell
<#
.SYNOPSIS
    OpenWizz Language File Generator & Validator
    
.DESCRIPTION
    Generates and validates localization JSON files for OpenWizz UI application.
    Supports: English (en), French (fr), Spanish (es)
    
.PARAMETER LanguagesPath
    Path to Languages folder (default: "Languages")
    
.PARAMETER Verbose
    Enable verbose output
    
.EXAMPLE
    # Standard run from repository root
    .\update-languages.ps1
    
    # Verbose mode
    .\update-languages.ps1 -Verbose
    
    # Custom path
    .\update-languages.ps1 -LanguagesPath "D:\OpenWizz\Languages"

.NOTES
    Author: OpenWizz Contributors
    Version: 1.0
    Requirements: PowerShell 5.0+
    
.LINK
    https://github.com/Sartome/OpenWizz
#>

param(
    [string]$LanguagesPath = "Languages",
    [switch]$Verbose = $false
)

# ============================================================================
# SPANISH (ESPAÑOL) - COMPLETE TRANSLATIONS
# ============================================================================

$spanishTranslations = @{
    "_comment" = "Español (Spanish) - Archivo de idioma completo para OpenWizz"
    "_note" = "Traducciones completas en español"
    
    # App metadata
    "App.Title" = "OpenWizz - Herramienta de Migración de Perfiles"
    "App.Version" = "Versión {0}"
    "App.Subtitle" = "Herramienta de Migración de Perfiles v2.3.0"
    
    # Main menu
    "Menu.Profiles" = "Perfiles"
    "Menu.Export" = "Exportar"
    "Menu.Import" = "Importar"
    "Menu.Queue" = "Cola"
    "Menu.Advanced" = "Avanzado"
    "Menu.Settings" = "Configuración"
    
    # Header buttons
    "Header.Refresh" = "Actualizar"
    "Header.Settings" = "Configuración"
    "Header.RefreshTooltip" = "Actualizar lista de perfiles (F5)"
    "Header.SettingsTooltip" = "Abrir configuración (Ctrl+S)"
    
    # Profiles section
    "Profiles.Title" = "Perfiles de Usuario"
    "Profiles.TotalProfiles" = "Total de perfiles"
    "Profiles.Active" = "Activos"
    "Profiles.Domain" = "Dominio"
    "Profiles.TotalSize" = "Tamaño total"
    "Profiles.Search" = "Buscar perfiles..."
    "Profiles.Refresh" = "Actualizar"
    
    # Profile filters
    "Profiles.Filter.All" = "Todos los perfiles"
    "Profiles.Filter.Active" = "Solo activos"
    "Profiles.Filter.Inactive" = "Solo inactivos"
    "Profiles.Filter.Domain" = "Solo dominio"
    "Profiles.Filter.Local" = "Solo locales"
    "Profiles.Filter.Disabled" = "Solo deshabilitados"
    
    # Profile columns
    "Profiles.Column.Username" = "Usuario"
    "Profiles.Column.Status" = "Estado"
    "Profiles.Column.Type" = "Tipo"
    "Profiles.Column.Size" = "Tamaño"
    "Profiles.Column.Path" = "Ruta"
    "Profiles.Column.LastLogin" = "Último acceso"
    
    # Profile actions
    "Profiles.NoSelection" = "Seleccione un perfil para acciones rápidas"
    "Profiles.Selected" = "Seleccionado: {0} ({1})"
    "Profiles.AddToExportQueue" = "Agregar a cola de exportación"
    "Profiles.AddToExportQueueTooltip" = "Agregar perfil seleccionado a la cola de exportación"
    "Profiles.ConfigureExport" = "Configurar exportación"
    "Profiles.ConfigureExportTooltip" = "Ir a configuración de exportación"
    "Profiles.MultiSelectHint" = "Mantenga Ctrl para seleccionar varios perfiles"
    "Profiles.SelectedCount" = "{0} perfiles seleccionados"
    
    # Profile status values
    "ProfileStatus.Active" = "Activo"
    "ProfileStatus.Inactive" = "Inactivo"
    "ProfileStatus.Domain" = "Dominio"
    "ProfileStatus.DomainCached" = "Dominio (en caché)"
    "ProfileStatus.NeverOpened" = "No construido"
    "ProfileStatus.NotBuilt" = "No construido"
    "ProfileStatus.Open" = "Abierto"
    "ProfileStatus.Orphaned" = "Huérfano"
    "ProfileStatus.System" = "Sistema"
    "ProfileStatus.Disabled" = "Deshabilitado"
    "ProfileStatus.Unknown" = "Desconocido"
    
    # Profile types
    "ProfileType.Domain" = "Dominio"
    "ProfileType.Local" = "Local"
    
    # Time strings
    "Time.Never" = "Nunca"
    "Time.Unknown" = "Desconocido"
    "Time.Today" = "Hoy"
    "Time.Yesterday" = "Ayer"
    "Time.DaysAgo" = "Hace {0} días"
    "Time.WeeksAgo" = "Hace {0} semanas"
    "Time.MonthsAgo" = "Hace {0} meses"
    
    # Operation status
    "Status.Calculating" = "Calculando..."
    "Status.Unknown" = "Desconocido"
    "Status.Ready" = "Listo"
    "Status.Working" = "Trabajando..."
    "Status.Scanning" = "Analizando perfiles..."
    "Status.CalculatingSizes" = "Calculando tamaños..."
    "Status.Exporting" = "Exportando {0}..."
    "Status.Importing" = "Importando a {0}..."
    "Status.Complete" = "Operación completada"
    "Status.Error" = "Error ocurrido"
    "Status.Found" = "{0} perfil(es) encontrado(s)"
    
    # Export section
    "Export.Title" = "Configuración de Exportación"
    "Export.Description" = "Configure las opciones de exportación antes de agregar perfiles a la cola"
    "Export.Destination" = "Destino de exportación"
    "Export.DestinationHint" = "Seleccione dónde guardar los perfiles exportados"
    "Export.Browse" = "Examinar..."
    "Export.Compression" = "Compresión"
    "Export.CompressionLevel" = "Nivel de compresión"
    "Export.CompressionFast" = "Rápida (archivos más grandes)"
    "Export.CompressionNormal" = "Normal (equilibrado)"
    "Export.CompressionMax" = "Máxima (archivos más pequeños)"
    "Export.Password" = "Protección con contraseña"
    "Export.PasswordHint" = "Opcional: Establecer una contraseña para cifrar el archivo"
    "Export.PasswordPlaceholder" = "Ingrese contraseña (vacío = sin cifrado)"
    
    # Export folders
    "Export.IncludeFolders" = "Carpetas a incluir"
    "Export.Documents" = "Documentos"
    "Export.Desktop" = "Escritorio"
    "Export.Downloads" = "Descargas"
    "Export.Pictures" = "Imágenes"
    "Export.Videos" = "Videos"
    "Export.Music" = "Música"
    "Export.Favorites" = "Favoritos"
    "Export.AppDataRoaming" = "AppData (Roaming)"
    "Export.AppDataLocal" = "AppData (Local)"
    "Export.AppDataLocalLow" = "AppData (LocalLow)"
    "Export.SystemSettings" = "Configuración del sistema"
    "Export.Registry" = "Configuración del registro"
    "Export.RegistryHint" = "Exportar registro de usuario (NTUSER.DAT) - incluye configuración de personalización"
    "Export.WiFi" = "Redes WiFi"
    "Export.WiFiHint" = "Exportar perfiles de redes WiFi guardados y sus contraseñas"
    
    # Export presets
    "Export.Presets" = "Preajustes rápidos"
    "Export.PresetEssential" = "Esencial"
    "Export.PresetEssentialHint" = "Solo Documentos, Escritorio, AppData"
    "Export.PresetQuick" = "Rápido"
    "Export.PresetQuickHint" = "Carpetas esenciales sin multimedia"
    "Export.PresetComplete" = "Completo"
    "Export.PresetCompleteHint" = "Todo incluyendo registro"
    "Export.SaveSettings" = "Guardar como predeterminado"
    "Export.SaveSettingsHint" = "Guardar esta configuración como predeterminada para futuras exportaciones"
    
    # Import section
    "Import.Title" = "Importar Perfil"
    "Import.Description" = "Importar un perfil desde un archivo de archivo"
    "Import.ArchiveFile" = "Archivo de archivo"
    "Import.ArchiveFileHint" = "Formatos soportados: .wizz.zip, .wizz, .zip, .7z"
    "Import.Browse" = "Examinar..."
    "Import.Preview" = "Vista previa"
    "Import.PreviewTooltip" = "Vista previa del contenido del archivo"
    "Import.BatchMode" = "Modo por lotes"
    "Import.BatchModeTooltip" = "Agregar múltiples archivos para importación por lotes"
    "Import.BatchQueue" = "Cola de importación por lotes"
    "Import.ClearAll" = "Limpiar todo"
    "Import.TargetUser" = "Usuario destino"
    "Import.NewAccount" = "Nueva cuenta"
    "Import.Cancel" = "Cancelar"
    "Import.RefreshUsers" = "Actualizar lista de usuarios"
    "Import.CreateNewAccount" = "Crear nueva cuenta de usuario"
    "Import.Username" = "Nombre de usuario"
    "Import.Domain" = "Dominio"
    "Import.MakeAdmin" = "Hacer esta cuenta Administrador"
    "Import.MergeProfile" = "Fusionar con perfil existente (si el nombre existe)"
    "Import.SetDefault" = "Establecer como perfil predeterminado para este equipo"
    "Import.Options" = "Opciones de importación"
    "Import.UserFolders" = "Carpetas de usuario"
    "Import.AppData" = "Datos de aplicación"
    "Import.AdditionalOptions" = "Opciones adicionales"
    "Import.OverwriteExisting" = "Sobrescribir archivos existentes"
    "Import.OverwriteExistingHint" = "Reemplazar archivos existentes sin preguntar - ¡Usar con precaución!"
    "Import.CreateBackup" = "Crear copia de seguridad antes de importar"
    "Import.AutoRepairApps" = "Reparar automáticamente aplicaciones de Windows"
    "Import.AutoRepairAppsHint" = "Reparar automáticamente aplicaciones de Windows Store después de importar"
    "Import.AddToQueue" = "Agregar a la cola"
    "Import.Validate" = "Validar"
    "Import.ValidateTooltip" = "Ejecutar verificaciones de pre-importación"
    
    # Import presets
    "Import.Presets.Essential" = "Esencial"
    "Import.Presets.Quick" = "Rápido"
    "Import.Presets.Complete" = "Completo"
    
    # Import preview & validation
    "Import.ArchivePreview" = "Vista previa del archivo"
    "Import.ArchiveSize" = "Tamaño del archivo"
    "Import.Files" = "Archivos"
    "Import.Type" = "Tipo"
    "Import.PreImportValidation" = "Validación de pre-importación"
    "Import.ArchiveIntegrity" = "Integridad del archivo"
    "Import.DiskSpace" = "Espacio en disco disponible"
    "Import.TargetUserReady" = "Usuario destino listo"
    "Import.ConflictDetection" = "Detección de conflictos"
    "Import.Valid" = "Válido"
    "Import.Sufficient" = "Suficiente"
    "Import.Ready" = "Listo"
    "Import.NoConflicts" = "Sin conflictos"
    "Import.AllChecksPassed" = "Todas las verificaciones pasaron. Listo para importar."
    
    # Queue section
    "Queue.Title" = "Cola de operaciones"
    "Queue.Empty" = "No hay operaciones en la cola"
    "Queue.EmptyHint" = "Agregue perfiles desde la pestaña Perfiles para comenzar a exportar"
    "Queue.Start" = "Iniciar cola"
    "Queue.Pause" = "Pausar"
    "Queue.Resume" = "Reanudar"
    "Queue.Cancel" = "Cancelar"
    "Queue.ClearPending" = "Limpiar pendientes"
    "Queue.ClearCompleted" = "Limpiar completados"
    "Queue.Summary" = "{0} operación(es) • {1} pendiente(s)"
    "Queue.Processing" = "Procesando cola..."
    "Queue.Completed" = "Cola completada en {0}"
    "Queue.Cancelled" = "Cola cancelada"
    "Queue.MissingDestination" = "Inicio de cola cancelado - faltan destinos"
    
    # Queue columns
    "Queue.Column.Operation" = "Operación"
    "Queue.Column.Status" = "Estado"
    "Queue.Column.Progress" = "Progreso"
    "Queue.Column.Actions" = "Acciones"
    "Queue.SetDestination" = "Establecer destino"
    "Queue.Remove" = "Eliminar"
    
    # Operation status
    "Operation.Pending" = "Pendiente"
    "Operation.InProgress" = "En progreso"
    "Operation.Completed" = "Completado"
    "Operation.Failed" = "Fallido"
    "Operation.Cancelled" = "Cancelado"
    "Operation.Export" = "Exportar"
    "Operation.Import" = "Importar"
    
    # Advanced tools
    "Advanced.Title" = "Herramientas Avanzadas"
    "Advanced.Description" = "Herramientas profesionales para administradores de sistemas"
    "Advanced.CommandLine" = "Línea de comandos"
    "Advanced.CommandLineDesc" = "Ejecutar comandos de migración personalizados"
    "Advanced.Command" = "Comando"
    "Advanced.Execute" = "Ejecutar"
    "Advanced.Clear" = "Limpiar"
    "Advanced.OutputReady" = "Listo. Ingrese un comando arriba y haga clic en Ejecutar."
    "Advanced.Warning" = "Advertencia:"
    "Advanced.WarningText" = "El modo avanzado ejecuta comandos directamente sin validación."
    
    # Advanced tools list
    "Advanced.Tools.SmartFilter" = "Filtro Inteligente"
    "Advanced.Tools.SmartFilterDesc" = "Analizar contenido del perfil y optimizar tamaño de exportación"
    "Advanced.Tools.SystemEssentials" = "Esenciales del Sistema"
    "Advanced.Tools.SystemEssentialsDesc" = "Exportar claves de producto, controladores e información del sistema"
    "Advanced.Tools.DeadDiskRecovery" = "Recuperación de Disco"
    "Advanced.Tools.DeadDiskRecoveryDesc" = "Recuperar perfiles de discos no arrancables"
    "Advanced.Tools.NetworkTransfer" = "Transferencia de Red"
    "Advanced.Tools.NetworkTransferDesc" = "Transferir perfiles directamente entre computadoras"
    "Advanced.Tools.ScheduledBackup" = "Copia de Seguridad Programada"
    "Advanced.Tools.ScheduledBackupDesc" = "Configurar copias de seguridad automáticas de perfiles"
    "Advanced.Tools.ProfileCleanup" = "Limpieza de Perfil"
    "Advanced.Tools.ProfileCleanupDesc" = "Limpiar archivos temporales y optimizar perfiles"
    "Advanced.Tools.Launch" = "Iniciar"
    "Advanced.Tools.ComingSoon" = "Próximamente"
    
    # Messages
    "Message.Success" = "Éxito"
    "Message.Error" = "Error"
    "Message.Warning" = "Advertencia"
    "Message.Confirm" = "Confirmar"
    "Message.Information" = "Información"
    "Message.ExportSuccess" = "Perfil exportado exitosamente a:`n{0}"
    "Message.ImportSuccess" = "Perfil importado exitosamente a '{0}'"
    "Message.ExportFailed" = "Exportación fallida: {0}"
    "Message.ImportFailed" = "Importación fallida: {0}"
    "Message.NoProfiles" = "No se encontraron perfiles"
    "Message.SelectProfile" = "Por favor seleccione un perfil"
    "Message.SelectDestination" = "Por favor seleccione una carpeta de destino"
    "Message.SelectArchive" = "Por favor seleccione un archivo de archivo"
    "Message.AlreadyInQueue" = "'{0}' ya está en la cola"
    "Message.AddedToQueue" = "'{0}' agregado a la cola de exportación"
    "Message.QueueComplete" = "¡Procesamiento de cola completado!`n`nCompletados: {0}`nFallidos: {1}`nDuración: {2}"
    "Message.StopQueue" = "¿Está seguro de que desea detener el procesamiento?`n`nLa operación actual será cancelada."
    "Message.ClearPending" = "¿Eliminar {0} operación(es) pendiente(s) de la cola?"
    "Message.ProfileNotInStartMenu" = "Perfil importado, pero puede que no aparezca en el menú Inicio hasta el próximo inicio de sesión."
    
    # Buttons
    "Button.OK" = "Aceptar"
    "Button.Cancel" = "Cancelar"
    "Button.Yes" = "Sí"
    "Button.No" = "No"
    "Button.Close" = "Cerrar"
    "Button.Save" = "Guardar"
    "Button.Apply" = "Aplicar"
    "Button.Browse" = "Examinar..."
    "Button.Refresh" = "Actualizar"
    
    # Settings
    "Settings.Title" = "Configuración"
    "Settings.Description" = "Configurar preferencias de la aplicación"
    "Settings.General" = "General"
    "Settings.Language" = "Idioma"
    "Settings.LanguageDesc" = "Seleccione el idioma de la aplicación. Los cambios se aplican inmediatamente."
    "Settings.Theme" = "Tema"
    "Settings.ThemeDesc" = "Elija el tema visual. 'Sistema' sigue la configuración de Windows."
    "Settings.Theme.System" = "Sistema predeterminado"
    "Settings.Theme.Light" = "Claro"
    "Settings.Theme.Dark" = "Oscuro"
    
    # Settings - Export
    "Settings.ExportDefaults" = "Valores predeterminados de exportación"
    "Settings.DefaultExportPath" = "Ruta de exportación predeterminada"
    "Settings.DefaultExportPathDesc" = "Carpeta predeterminada para guardar perfiles exportados. Dejar vacío para preguntar cada vez."
    "Settings.DefaultCompression" = "Compresión predeterminada"
    "Settings.DefaultCompressionDesc" = "Nivel de compresión para nuevas exportaciones. Mayor = archivos más pequeños pero más lento."
    "Settings.Compression.Fast" = "Rápida"
    "Settings.Compression.Normal" = "Normal"
    "Settings.Compression.Maximum" = "Máxima"
    
    # Settings - Queue
    "Settings.QueueBehavior" = "Comportamiento de la Cola"
    "Settings.AutoStartQueue" = "Inicio automático de cola"
    "Settings.AutoStartQueueDesc" = "Iniciar automáticamente el procesamiento cuando se agregan elementos a la cola."
    "Settings.ParallelOperations" = "Operaciones paralelas"
    "Settings.ParallelOperationsDesc" = "Número de operaciones simultáneas. Mayor usa más recursos."
    "Settings.NotifyOnComplete" = "Notificar al completar"
    "Settings.NotifyOnCompleteDesc" = "Mostrar una notificación cuando el procesamiento de la cola termine."
    
    # Settings - Advanced
    "Settings.AdvancedOptions" = "Opciones avanzadas"
    "Settings.UseVSS" = "Usar Volume Shadow Copy"
    "Settings.UseVSSDesc" = "Habilitar VSS para copiar archivos bloqueados. Recomendado para perfiles activos."
    "Settings.VerifyAfterExport" = "Verificar después de exportar"
    "Settings.VerifyAfterExportDesc" = "Verificar automáticamente la integridad del archivo después de exportar."
    "Settings.KeepLogs" = "Mantener registros de operaciones"
    "Settings.KeepLogsDesc" = "Guardar registros detallados para solución de problemas. Se mantienen por 30 días."
    "Settings.OpenLogFolder" = "Abrir carpeta de registros"
    
    # Settings - About
    "Settings.About" = "Acerca de"
    "Settings.Version" = "Versión"
    "Settings.Copyright" = "Copyright © 2024-2026 OpenWizz Contributors"
    "Settings.License" = "Licencia Pública General GNU v3.0"
    "Settings.Website" = "Visitar sitio web"
    "Settings.CheckUpdates" = "Buscar actualizaciones"
    
    "Settings.Save" = "Guardar configuración"
    "Settings.Reset" = "Restablecer valores predeterminados"
    
    # Dialogs
    "Dialog.SelectDestination" = "Seleccionar destino de exportación"
    "Dialog.SelectArchive" = "Seleccionar archivo de perfil"
    "Dialog.FolderSelection" = "Selección de carpeta"
    
    # Validation
    "Validation.Checking" = "Verificando..."
    "Validation.ArchiveReadable" = "Archivo legible"
    "Validation.ProfileData" = "Datos del perfil"
    "Validation.TargetUser" = "Usuario destino"
    "Validation.DiskSpace" = "Espacio en disco"
}

# ============================================================================
# UTILITY FUNCTIONS
# ============================================================================

function Write-Success {
    param([string]$Message)
    Write-Host "? $Message" -ForegroundColor Green
}

function Write-Info {
    param([string]$Message)
    Write-Host "? $Message" -ForegroundColor Cyan
}

function Write-Error-Custom {
    param([string]$Message)
    Write-Host "? $Message" -ForegroundColor Red
}

# ============================================================================
# MAIN SCRIPT
# ============================================================================

# Validate directory
if (-not (Test-Path $LanguagesPath)) {
    Write-Error-Custom "Languages directory not found at: $LanguagesPath"
    exit 1
}

Write-Info "Starting OpenWizz Language Files Update"
Write-Info "Languages directory: $(Resolve-Path $LanguagesPath)"

# Save Spanish translations
$esPath = Join-Path $LanguagesPath "es.json"
try {
    $jsonContent = $spanishTranslations | ConvertTo-Json -Depth 10
    Set-Content -Path $esPath -Value $jsonContent -Encoding UTF8 -NoNewline
    Write-Success "Spanish language file created/updated: $esPath"
    if ($Verbose) {
        Write-Info "Total keys in Spanish: $($spanishTranslations.Count)"
    }
} catch {
    Write-Error-Custom "Failed to save Spanish language file: $_"
    exit 1
}

# Validate JSON
function Test-JsonFile {
    param([string]$Path)
    try {
        $content = Get-Content $Path -Raw -Encoding UTF8
        $null = $content | ConvertFrom-Json -ErrorAction Stop
        return $true
    } catch {
        return $false
    }
}

Write-Info "Validating JSON files..."
$languages = @("en", "fr", "es")
$allValid = $true

foreach ($lang in $languages) {
    $path = Join-Path $LanguagesPath "$lang.json"
    if (Test-Path $path) {
        if (Test-JsonFile $path) {
            Write-Success "Valid: $lang.json"
        } else {
            Write-Error-Custom "Invalid JSON: $lang.json"
            $allValid = $false
        }
    } else {
        Write-Error-Custom "Missing: $lang.json"
        $allValid = $false
    }
}

if ($allValid) {
    Write-Success "All language files are valid and up to date"
    exit 0
} else {
    Write-Error-Custom "Some language files have issues"
    exit 1
}
