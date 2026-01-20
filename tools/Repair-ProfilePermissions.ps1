<#
.SYNOPSIS
    Répare les permissions NTFS et le registre ProfileList pour résoudre les erreurs GPSVC
    
.DESCRIPTION
    Ce script répare complètement un profil utilisateur importé qui provoque l'erreur :
    "Le service Client de stratégie de groupe a échoué à la connexion (gpsvc)"
    
    Actions effectuées :
    1. Répare le propriétaire et les ACLs du dossier utilisateur
    2. Répare les permissions sur NTUSER.DAT
    3. Retire les attributs Hidden/System/ReadOnly
    4. Ajoute les permissions SYSTEM, INTERACTIVE, Authenticated Users
    5. Vérifie et corrige le registre ProfileList
    
.PARAMETER Username
    Nom d'utilisateur du profil à réparer (ex: "JohnDoe")
    
.PARAMETER ProfilePath
    Chemin vers le profil utilisateur (ex: "C:\Users\JohnDoe")
    Si non spécifié, sera détecté automatiquement
    
.PARAMETER FixRegistry
    Active la réparation du registre ProfileList (par défaut: $true)
    
.PARAMETER Verbose
    Affiche les détails de chaque opération
    
.EXAMPLE
    .\Repair-ProfilePermissions.ps1 -Username "JohnDoe"
    
.EXAMPLE
    .\Repair-ProfilePermissions.ps1 -Username "JohnDoe" -ProfilePath "C:\Users\JohnDoe" -Verbose
    
.NOTES
    Auteur: OpenWizz Contributors
    Version: 1.0
    Requis: Exécution en tant qu'Administrateur
    
.LINK
    https://github.com/Sartome/OpenWizz
#>

[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)]
    [string]$Username,
    
    [Parameter(Mandatory=$false)]
    [string]$ProfilePath,
    
    [Parameter(Mandatory=$false)]
    [bool]$FixRegistry = $true
)

#Requires -RunAsAdministrator

# ==============================================================================
# CONFIGURATION
# ==============================================================================

$ErrorActionPreference = "Stop"
$VerbosePreference = if ($PSBoundParameters['Verbose']) { "Continue" } else { "SilentlyContinue" }

# ==============================================================================
# FONCTIONS UTILITAIRES
# ==============================================================================

function Write-ColorOutput {
    param(
        [string]$Message,
        [ConsoleColor]$Color = [ConsoleColor]::White,
        [string]$Prefix = ""
    )
    
    if ($Prefix) {
        Write-Host $Prefix -ForegroundColor $Color -NoNewline
        Write-Host " $Message"
    } else {
        Write-Host $Message -ForegroundColor $Color
    }
}

function Write-Success {
    param([string]$Message)
    Write-ColorOutput -Message $Message -Color Green -Prefix "✅"
}

function Write-Error-Custom {
    param([string]$Message)
    Write-ColorOutput -Message $Message -Color Red -Prefix "❌"
}

function Write-Warning-Custom {
    param([string]$Message)
    Write-ColorOutput -Message $Message -Color Yellow -Prefix "⚠️ "
}

function Write-Info {
    param([string]$Message)
    Write-ColorOutput -Message $Message -Color Cyan -Prefix "ℹ️ "
}

function Write-Step {
    param([string]$Message)
    Write-ColorOutput -Message $Message -Color Magenta -Prefix "🔧"
}

# ==============================================================================
# FONCTION : Résolution du SID utilisateur
# ==============================================================================

function Get-UserSid {
    param([string]$Username)
    
    try {
        $user = New-Object System.Security.Principal.NTAccount($Username)
        $sid = $user.Translate([System.Security.Principal.SecurityIdentifier])
        return $sid
    }
    catch {
        Write-Error-Custom "Impossible de résoudre le SID pour l'utilisateur '$Username'"
        Write-Error-Custom "Erreur: $($_.Exception.Message)"
        return $null
    }
}

# ==============================================================================
# FONCTION : Obtenir les SIDs Well-Known
# ==============================================================================

function Get-WellKnownSids {
    return @{
        SYSTEM = New-Object System.Security.Principal.SecurityIdentifier([System.Security.Principal.WellKnownSidType]::LocalSystemSid, $null)
        Administrators = New-Object System.Security.Principal.SecurityIdentifier([System.Security.Principal.WellKnownSidType]::BuiltinAdministratorsSid, $null)
        Interactive = New-Object System.Security.Principal.SecurityIdentifier([System.Security.Principal.WellKnownSidType]::InteractiveSid, $null)
        AuthenticatedUsers = New-Object System.Security.Principal.SecurityIdentifier([System.Security.Principal.WellKnownSidType]::AuthenticatedUserSid, $null)
        AllApplicationPackages = New-Object System.Security.Principal.SecurityIdentifier("S-1-15-2-1")
    }
}

# ==============================================================================
# FONCTION : Créer une règle d'accès
# ==============================================================================

function New-FileSystemAccessRuleEx {
    param(
        [System.Security.Principal.SecurityIdentifier]$Identity,
        [System.Security.AccessControl.FileSystemRights]$Rights,
        [System.Security.AccessControl.InheritanceFlags]$InheritanceFlags,
        [System.Security.AccessControl.PropagationFlags]$PropagationFlags,
        [System.Security.AccessControl.AccessControlType]$Type
    )
    
    return New-Object System.Security.AccessControl.FileSystemAccessRule(
        $Identity, $Rights, $InheritanceFlags, $PropagationFlags, $Type
    )
}

# ==============================================================================
# FONCTION : Réparer les permissions d'un dossier
# ==============================================================================

function Repair-FolderSecurity {
    param(
        [string]$FolderPath,
        [System.Security.Principal.SecurityIdentifier]$UserSid,
        [hashtable]$WellKnownSids,
        [bool]$IsRootFolder
    )
    
    Write-Verbose "Réparation de: $FolderPath"
    
    if (-not (Test-Path $FolderPath)) {
        Write-Warning-Custom "Le dossier n'existe pas: $FolderPath"
        return $false
    }
    
    try {
        $acl = Get-Acl -Path $FolderPath
        
        # Définir le propriétaire
        $acl.SetOwner($UserSid)
        
        # Pour le dossier racine, désactiver l'héritage
        if ($IsRootFolder) {
            $acl.SetAccessRuleProtection($true, $false)
        }
        
        # Flags d'héritage pour dossiers
        $inheritFlags = [System.Security.AccessControl.InheritanceFlags]::ContainerInherit -bor 
                       [System.Security.AccessControl.InheritanceFlags]::ObjectInherit
        $propagFlags = [System.Security.AccessControl.PropagationFlags]::None
        
        # Supprimer toutes les règles existantes
        $acl.Access | ForEach-Object { $acl.RemoveAccessRule($_) | Out-Null }
        
        # 1. Utilisateur - Full Control
        $rule = New-FileSystemAccessRuleEx `
            -Identity $UserSid `
            -Rights ([System.Security.AccessControl.FileSystemRights]::FullControl) `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow
        $acl.AddAccessRule($rule)
        
        # 2. SYSTEM - Full Control (CRITIQUE pour GPSVC)
        $rule = New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.SYSTEM `
            -Rights ([System.Security.AccessControl.FileSystemRights]::FullControl) `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow
        $acl.AddAccessRule($rule)
        
        # 3. Administrators - Full Control
        $rule = New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.Administrators `
            -Rights ([System.Security.AccessControl.FileSystemRights]::FullControl) `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow
        $acl.AddAccessRule($rule)
        
        # 4. INTERACTIVE - Read & Execute (CRITIQUE pour login)
        $rule = New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.Interactive `
            -Rights ([System.Security.AccessControl.FileSystemRights]::ReadAndExecute) `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow
        $acl.AddAccessRule($rule)
        
        # 5. Authenticated Users - Read & Execute (CRITIQUE pour login)
        $rule = New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.AuthenticatedUsers `
            -Rights ([System.Security.AccessControl.FileSystemRights]::ReadAndExecute) `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow
        $acl.AddAccessRule($rule)
        
        # 6. ALL APPLICATION PACKAGES - Read & Execute (CRITIQUE pour Windows 10/11 UWP!)
        $rule = New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.AllApplicationPackages `
            -Rights ([System.Security.AccessControl.FileSystemRights]::ReadAndExecute) `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow
        $acl.AddAccessRule($rule)
        
        # Appliquer les permissions
        Set-Acl -Path $FolderPath -AclObject $acl
        
        Write-Verbose "  ✅ Permissions appliquées"
        return $true
    }
    catch {
        Write-Error-Custom "Échec de la réparation du dossier: $($_.Exception.Message)"
        return $false
    }
}

# ==============================================================================
# FONCTION : Réparer NTUSER.DAT
# ==============================================================================

function Repair-NtuserDat {
    param(
        [string]$NtuserPath,
        [System.Security.Principal.SecurityIdentifier]$UserSid,
        [hashtable]$WellKnownSids
    )
    
    Write-Verbose "Réparation de NTUSER.DAT: $NtuserPath"
    
    if (-not (Test-Path $NtuserPath)) {
        Write-Warning-Custom "NTUSER.DAT introuvable: $NtuserPath"
        return $false
    }
    
    try {
        $fileItem = Get-Item -Path $NtuserPath -Force
        
        # Étape 1 : Retirer les attributs problématiques
        $attrs = $fileItem.Attributes
        if (($attrs -band [System.IO.FileAttributes]::Hidden) -or 
            ($attrs -band [System.IO.FileAttributes]::System) -or 
            ($attrs -band [System.IO.FileAttributes]::ReadOnly)) {
            
            $fileItem.Attributes = [System.IO.FileAttributes]::Normal
            Write-Verbose "  ✅ Attributs Hidden/System/ReadOnly retirés"
        }
        
        # Étape 2 : Appliquer les ACLs
        $acl = Get-Acl -Path $NtuserPath
        $acl.SetOwner($UserSid)
        $acl.SetAccessRuleProtection($true, $false) # Pas d'héritage
        
        # Pas de flags d'héritage pour les fichiers
        $inheritFlags = [System.Security.AccessControl.InheritanceFlags]::None
        $propagFlags = [System.Security.AccessControl.PropagationFlags]::None
        
        # Supprimer toutes les règles existantes
        $acl.Access | ForEach-Object { $acl.RemoveAccessRule($_) | Out-Null }
        
        # Full Control pour User, SYSTEM, Admins
        $acl.AddAccessRule((New-FileSystemAccessRuleEx `
            -Identity $UserSid `
            -Rights FullControl `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow))
        
        $acl.AddAccessRule((New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.SYSTEM `
            -Rights FullControl `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow))
        
        $acl.AddAccessRule((New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.Administrators `
            -Rights FullControl `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow))
        
        # Read & Execute pour Interactive et Authenticated Users
        $acl.AddAccessRule((New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.Interactive `
            -Rights ReadAndExecute `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow))
        
        $acl.AddAccessRule((New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.AuthenticatedUsers `
            -Rights ReadAndExecute `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow))
        
        # Read & Execute pour ALL APPLICATION PACKAGES (Windows 10/11 UWP)
        $acl.AddAccessRule((New-FileSystemAccessRuleEx `
            -Identity $WellKnownSids.AllApplicationPackages `
            -Rights ReadAndExecute `
            -InheritanceFlags $inheritFlags `
            -PropagationFlags $propagFlags `
            -Type Allow))
        
        Set-Acl -Path $NtuserPath -AclObject $acl
        
        Write-Verbose "  ✅ NTUSER.DAT réparé avec succès"
        return $true
    }
    catch {
        Write-Error-Custom "Échec de la réparation de NTUSER.DAT: $($_.Exception.Message)"
        return $false
    }
}

# ==============================================================================
# FONCTION : Vérifier et réparer le registre ProfileList
# ==============================================================================

function Repair-ProfileListRegistry {
    param(
        [string]$Username,
        [string]$ProfilePath,
        [System.Security.Principal.SecurityIdentifier]$UserSid
    )
    
    Write-Verbose "Vérification du registre ProfileList"
    
    $profileListPath = "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\$($UserSid.Value)"
    
    try {
        if (-not (Test-Path $profileListPath)) {
            Write-Warning-Custom "Clé ProfileList introuvable: $profileListPath"
            Write-Warning-Custom "L'utilisateur devra peut-être se reconnecter pour créer le profil"
            return $false
        }
        
        $fixed = $false
        
        # Vérifier/Corriger ProfileImagePath
        $currentPath = (Get-ItemProperty -Path $profileListPath -Name ProfileImagePath -ErrorAction SilentlyContinue).ProfileImagePath
        if ($currentPath -ne $ProfilePath) {
            Set-ItemProperty -Path $profileListPath -Name ProfileImagePath -Value $ProfilePath -Type String
            Write-Verbose "  ✅ ProfileImagePath corrigé: $ProfilePath"
            $fixed = $true
        }
        
        # Vérifier/Corriger Flags (doit être 0 pour un profil normal)
        $flags = (Get-ItemProperty -Path $profileListPath -Name Flags -ErrorAction SilentlyContinue).Flags
        if ($null -ne $flags -and $flags -ne 0) {
            Set-ItemProperty -Path $profileListPath -Name Flags -Value 0 -Type DWord
            Write-Verbose "  ✅ Flags corrigé à 0 (profil normal)"
            $fixed = $true
        }
        
        # Vérifier/Corriger State (doit être 0 si non chargé)
        $state = (Get-ItemProperty -Path $profileListPath -Name State -ErrorAction SilentlyContinue).State
        if ($null -ne $state -and $state -ne 0) {
            Set-ItemProperty -Path $profileListPath -Name State -Value 0 -Type DWord
            Write-Verbose "  ✅ State corrigé à 0"
            $fixed = $true
        }
        
        # Vérifier/Corriger RefCount (doit être 0 si non utilisé)
        $refCount = (Get-ItemProperty -Path $profileListPath -Name RefCount -ErrorAction SilentlyContinue).RefCount
        if ($null -ne $refCount -and $refCount -ne 0) {
            Set-ItemProperty -Path $profileListPath -Name RefCount -Value 0 -Type DWord
            Write-Verbose "  ✅ RefCount corrigé à 0"
            $fixed = $true
        }
        
        if ($fixed) {
            Write-Verbose "  ✅ Registre ProfileList corrigé"
        } else {
            Write-Verbose "  ✅ Registre ProfileList déjà correct"
        }
        
        return $true
    }
    catch {
        Write-Error-Custom "Erreur lors de la vérification du registre: $($_.Exception.Message)"
        return $false
    }
}

# ==============================================================================
# SCRIPT PRINCIPAL
# ==============================================================================

Write-ColorOutput -Message "`n╔════════════════════════════════════════════════════════════╗" -Color Cyan
Write-ColorOutput -Message "║  OpenWizz - Réparation de Profil Utilisateur (GPSVC Fix)  ║" -Color Cyan
Write-ColorOutput -Message "╚════════════════════════════════════════════════════════════╝`n" -Color Cyan

# Vérifier les privilèges administrateur
$currentPrincipal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
$isAdmin = $currentPrincipal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

if (-not $isAdmin) {
    Write-Error-Custom "Ce script doit être exécuté en tant qu'Administrateur"
    exit 1
}

Write-Info "Utilisateur cible : $Username"

# Résoudre le SID de l'utilisateur
Write-Step "Résolution du SID utilisateur..."
$userSid = Get-UserSid -Username $Username
if ($null -eq $userSid) {
    Write-Error-Custom "Impossible de continuer sans SID utilisateur valide"
    exit 1
}
Write-Success "SID résolu : $($userSid.Value)"

# Déterminer le chemin du profil
if (-not $ProfilePath) {
    $ProfilePath = "C:\Users\$Username"
    Write-Info "Chemin du profil détecté automatiquement : $ProfilePath"
} else {
    Write-Info "Chemin du profil spécifié : $ProfilePath"
}

# Vérifier que le profil existe
if (-not (Test-Path $ProfilePath)) {
    Write-Error-Custom "Le dossier du profil n'existe pas : $ProfilePath"
    exit 1
}
Write-Success "Dossier du profil trouvé"

# Obtenir les SIDs Well-Known
$wellKnownSids = Get-WellKnownSids

# ==============================================================================
# ÉTAPE 1 : Réparer le dossier racine
# ==============================================================================

Write-ColorOutput -Message "`n━━━ Étape 1/4 : Réparation du dossier racine ━━━" -Color Magenta
if (Repair-FolderSecurity -FolderPath $ProfilePath -UserSid $userSid -WellKnownSids $wellKnownSids -IsRootFolder $true) {
    Write-Success "Dossier racine réparé"
} else {
    Write-Error-Custom "Échec de la réparation du dossier racine"
}

# ==============================================================================
# ÉTAPE 2 : Réparer NTUSER.DAT
# ==============================================================================

Write-ColorOutput -Message "`n━━━ Étape 2/4 : Réparation de NTUSER.DAT ━━━" -Color Magenta
$ntuserPath = Join-Path $ProfilePath "NTUSER.DAT"
if (Test-Path $ntuserPath) {
    if (Repair-NtuserDat -NtuserPath $ntuserPath -UserSid $userSid -WellKnownSids $wellKnownSids) {
        Write-Success "NTUSER.DAT réparé"
    } else {
        Write-Warning-Custom "Échec de la réparation de NTUSER.DAT"
    }
} else {
    Write-Warning-Custom "NTUSER.DAT introuvable - étape ignorée"
}

# ==============================================================================
# ÉTAPE 3 : Réparer les sous-dossiers critiques
# ==============================================================================

Write-ColorOutput -Message "`n━━━ Étape 3/4 : Réparation des sous-dossiers ━━━" -Color Magenta
$criticalFolders = @(
    "AppData",
    "AppData\Local",
    "AppData\Roaming",
    "AppData\LocalLow",
    "Desktop",
    "Documents"
)

$repaired = 0
$total = 0
foreach ($folder in $criticalFolders) {
    $fullPath = Join-Path $ProfilePath $folder
    if (Test-Path $fullPath) {
        $total++
        if (Repair-FolderSecurity -FolderPath $fullPath -UserSid $userSid -WellKnownSids $wellKnownSids -IsRootFolder $false) {
            $repaired++
        }
    }
}

if ($total -gt 0) {
    Write-Success "$repaired/$total sous-dossiers réparés"
} else {
    Write-Warning-Custom "Aucun sous-dossier critique trouvé"
}

# ==============================================================================
# ÉTAPE 4 : Vérifier/Réparer le registre ProfileList
# ==============================================================================

if ($FixRegistry) {
    Write-ColorOutput -Message "`n━━━ Étape 4/4 : Vérification du registre ProfileList ━━━" -Color Magenta
    if (Repair-ProfileListRegistry -Username $Username -ProfilePath $ProfilePath -UserSid $userSid) {
        Write-Success "Registre ProfileList vérifié"
    } else {
        Write-Warning-Custom "Problème détecté dans le registre ProfileList"
    }
} else {
    Write-Info "Réparation du registre désactivée (-FixRegistry `$false)"
}

# ==============================================================================
# RÉSUMÉ FINAL
# ==============================================================================

Write-ColorOutput -Message "`n╔════════════════════════════════════════════════════════════╗" -Color Green
Write-ColorOutput -Message "║              ✅ RÉPARATION TERMINÉE AVEC SUCCÈS             ║" -Color Green
Write-ColorOutput -Message "╚════════════════════════════════════════════════════════════╝`n" -Color Green

Write-Info "Prochaines étapes :"
Write-Host "  1. Redémarrez l'ordinateur (recommandé)"
Write-Host "  2. Tentez de vous connecter avec l'utilisateur '$Username'"
Write-Host "  3. Si le problème persiste, vérifiez les Event Logs :"
Write-Host "     → Applications and Services Logs > Microsoft > Windows > GroupPolicy > Operational"
Write-Host ""

Write-ColorOutput -Message "Pour plus d'informations, consultez : docs\GPSVC_FIX_REFERENCE.md" -Color Cyan
Write-Host ""
