# Test de Vérification: Correction "Stratégie de Groupe"

## Test Rapide après Build

### 1. Vérifier que la DLL compile
```cmd
cd main
msbuild /p:Configuration=Release /p:Platform=x64
```

**Attendu**: Build successful, `OpenWizz.dll` créée

### 2. Importer un profil de test

**Étapes**:
1. Lancer OpenWizz.UI
2. Onglet "Import"
3. Sélectionner une archive `.wizz`
4. Créer un nouveau compte "test-gp"
5. Cliquer sur "DÉMARRER L'IMPORT"

**Dans les logs** (`%APPDATA%\OpenWizz\logs\`), chercher:
```
[FinalizeProfileImport] Step 8: Forcing permissions on critical profile files (NTUSER.DAT)...
[ForcePermissionsOnCriticalFiles] Setting permissions on: NTUSER.DAT
[ForcePermissionsOnCriticalFiles] Permissions set on: NTUSER.DAT
[ForcePermissionsOnCriticalFiles] Success: Critical file permissions set
```

### 3. Vérifier les permissions

**PowerShell** (Administrateur):
```powershell
# Remplacer "test-gp" par le nom du compte
$user = "test-gp"
$ntuser = "C:\Users\$user\NTUSER.DAT"

# Vérifier les permissions
Get-Acl $ntuser | Select-Object -ExpandProperty Access | 
    Format-Table IdentityReference, FileSystemRights, AccessControlType
```

**Attendu**:
```
IdentityReference          FileSystemRights AccessControlType
-----------------          ---------------- -----------------
test-gp                    FullControl      Allow
NT AUTHORITY\SYSTEM        FullControl      Allow
BUILTIN\Administrateurs    FullControl      Allow
```

### 4. Test de connexion

**Méthode 1: Écran de connexion Windows**
1. Fermer la session Windows (Win+L)
2. Sélectionner le compte "test-gp"
3. Se connecter (mot de passe vide si non défini)

**Attendu**: ? Connexion réussie sans erreur "Stratégie de groupe"

**Méthode 2: Commande runas**
```cmd
runas /user:test-gp cmd
```

**Attendu**: Une nouvelle fenêtre CMD s'ouvre avec le compte test-gp

---

## Tests Détaillés

### Test 1: Compte Désactivé

**Objectif**: Vérifier que `EnableAccount()` fonctionne

**Préparation**:
```cmd
net user test-disabled TestPass123! /add
net user test-disabled /active:no
```

**Test**:
1. Importer un profil vers "test-disabled"
2. Vérifier dans les logs: "Account was disabled and has been automatically enabled"

**Vérification**:
```cmd
net user test-disabled | findstr "actif"
```

**Attendu**: "Le compte est actif    Oui"

---

### Test 2: Droits de Connexion

**Objectif**: Vérifier que `GrantLogonLocally()` fonctionne

**Après import**:
```cmd
secedit /export /cfg temp.cfg
notepad temp.cfg
```

**Dans temp.cfg**, chercher:
```ini
[Privilege Rights]
SeInteractiveLogonRight = *S-1-5-32-544,*S-1-5-32-545,*S-1-5-...[SID de test-gp]
```

**Attendu**: Le SID de "test-gp" est présent dans `SeInteractiveLogonRight`

---

### Test 3: Vérification SYSTEM

**Objectif**: S'assurer que SYSTEM peut lire NTUSER.DAT

**PowerShell** (Administrateur):
```powershell
# Simuler l'accès SYSTEM
$ntuser = "C:\Users\test-gp\NTUSER.DAT"

# Créer un processus avec identité SYSTEM
$action = New-ScheduledTaskAction -Execute "powershell.exe" -Argument "-Command `"Get-Acl '$ntuser'`""
$trigger = New-ScheduledTaskTrigger -Once -At (Get-Date).AddSeconds(5)
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries
Register-ScheduledTask -TaskName "TestSystemAccess" -Action $action -Trigger $trigger -User "SYSTEM" -Settings $settings -Force

Start-Sleep -Seconds 10
Unregister-ScheduledTask -TaskName "TestSystemAccess" -Confirm:$false
```

**Attendu**: Aucune erreur "Accès refusé"

---

### Test 4: Import Complet Workflow

**Scénario réel**:
1. Créer un profil "source" avec des données
2. Exporter vers `test-profile.wizz`
3. Supprimer le compte "source"
4. Importer `test-profile.wizz` vers nouveau compte "destination"
5. Se connecter avec "destination"

**Vérifications**:
- [ ] Documents présents
- [ ] Bureau restauré
- [ ] AppData restauré
- [ ] Paramètres du registre chargés (fond d'écran, thème, etc.)
- [ ] Connexion sans erreur "Stratégie de groupe"

---

## Tests d'Erreur (Edge Cases)

### Test 5: Profil avec SID Orphelin

**Préparation**:
1. Créer un profil sur Machine A
2. Copier manuellement `C:\Users\UserA` vers Machine B
3. Les ACLs contiennent le SID de Machine A (inconnu sur Machine B)

**Test**: Importer ce profil avec OpenWizz

**Attendu**: 
- `TakeOwnership()` réussit malgré le SID orphelin
- `ForcePermissionsOnCriticalFiles()` remplace les vieilles ACLs
- Connexion fonctionne

---

### Test 6: Fichiers Cachés/Système

**Objectif**: Vérifier que les fichiers cachés sont bien traités

**Vérification**:
```powershell
Get-ChildItem "C:\Users\test-gp" -Force -File | 
    Where-Object { $_.Attributes -match "Hidden" -or $_.Attributes -match "System" } |
    ForEach-Object {
        $acl = Get-Acl $_.FullName
        $systemAccess = $acl.Access | Where-Object { $_.IdentityReference -eq "NT AUTHORITY\SYSTEM" }
        [PSCustomObject]@{
            File = $_.Name
            SystemHasAccess = ($systemAccess -ne $null)
        }
    }
```

**Attendu**: Tous les fichiers ont `SystemHasAccess = True`

---

## Tests de Régression

### Test 7: Import Sans Nouvelle Fonctionnalité

**Objectif**: S'assurer que les anciennes fonctionnalités marchent toujours

**Test**:
1. Importer un profil "ancien style" (sans NTUSER.DAT)
2. Importer vers un compte existant (fusion)
3. Importer avec mot de passe chiffré

**Attendu**: Tous fonctionnent comme avant

---

### Test 8: Performance

**Objectif**: Mesurer l'impact de Step 8

**Méthode**:
1. Importer un profil, noter le temps total
2. Désactiver Step 8 (commenter dans le code)
3. Réimporter, noter le temps total

**Attendu**: 
- Différence < 500ms
- Step 8 prend < 100ms selon les logs

---

## Logs de Succès Attendus

```
[UserAccountManager] === FINALIZING PROFILE IMPORT ===
[UserAccountManager] Username: test-gp
[UserAccountManager] Step 1: Checking/creating user account...
[UserAccountManager] Step 2: Getting user SID...
[UserAccountManager] User SID: S-1-5-21-...
[UserAccountManager] Step 3: Taking ownership of profile folder...
[UserAccountManager] Step 4: Applying profile folder permissions...
[UserAccountManager] Step 5: Adding user to groups...
[UserAccountManager] Step 6: Verifying profile access...
[UserAccountManager] Step 7: Configuring user logon rights...
[GrantLogonLocally] Granted 'Log on locally' right to: test-gp
[UserAccountManager] Logon rights configured successfully
[UserAccountManager] Step 8: Forcing permissions on critical profile files (NTUSER.DAT)...
[ForcePermissionsOnCriticalFiles] Setting permissions on: NTUSER.DAT
[ForcePermissionsOnCriticalFiles] Permissions set on: NTUSER.DAT
[ForcePermissionsOnCriticalFiles] Setting permissions on: ntuser.dat.LOG1
[ForcePermissionsOnCriticalFiles] Permissions set on: ntuser.dat.LOG1
[ForcePermissionsOnCriticalFiles] Success: Critical file permissions set (fixes NTUSER.DAT access for SYSTEM)
[UserAccountManager] === PROFILE IMPORT FINALIZED ===
```

---

## En Cas d'Échec

### Si Step 8 échoue

**Logs à vérifier**:
```
[ForcePermissionsOnCriticalFiles] Failed to set ACL on NTUSER.DAT. Error: [code]
```

**Causes possibles**:
1. NTUSER.DAT est verrouillé (session ouverte)
2. Privilèges insuffisants (pas admin)
3. Disque protégé en écriture
4. Antivirus bloque l'accès

**Solution temporaire**: Redémarrer en mode sans échec

---

### Si connexion échoue toujours

**Vérifications**:
1. ? Step 8 a bien exécuté ?
2. ? SYSTEM a Full Control sur NTUSER.DAT ?
3. ? Droits de connexion accordés ?
4. ? Compte activé ?

**Diagnostic avancé**:
```cmd
# Voir les journaux d'événements Windows
eventvwr.msc
> Journaux Windows > Sécurité
> Filtrer par ID d'événement 4625 (échec de connexion)
```

---

## Checklist Finale

Avant de marquer le bug comme résolu:

- [ ] Build successful sans warnings
- [ ] Import d'un profil test réussi
- [ ] Logs montrent Step 8 exécuté
- [ ] NTUSER.DAT a les 3 permissions (User, SYSTEM, Admins)
- [ ] Connexion au compte test réussie
- [ ] Tests de régression passés
- [ ] Documentation à jour
- [ ] Changelog créé

---

## Rapport de Bug

Si le problème persiste après ces correctifs, créer un rapport avec:

1. **Logs OpenWizz** (`%APPDATA%\OpenWizz\logs\`)
2. **Logs Windows Event Viewer** (Sécurité, ID 4625)
3. **Sortie PowerShell** du check des permissions
4. **Informations système**:
   ```cmd
   systeminfo | findstr /C:"OS" /C:"Domain"
   ```
5. **Type de compte**: Local / Domaine / Microsoft

---

**Dernière mise à jour**: Version 0.3.1  
**Statut des tests**: ? En attente de validation utilisateur
