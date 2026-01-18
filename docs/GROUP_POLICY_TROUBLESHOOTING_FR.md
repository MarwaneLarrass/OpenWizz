# Résolution des Problèmes de Stratégie de Groupe

## Problème: "Échec, refusé par la stratégie de groupe" lors de la connexion

Si vous ne pouvez pas vous connecter à un compte utilisateur importé et que vous recevez un message d'erreur indiquant que la connexion est "refusée par la stratégie de groupe", cela signifie que Windows empêche la connexion en raison de restrictions de sécurité.

## Solution Automatique (Déjà Tentée par OpenWizz)

OpenWizz tente automatiquement de:
1. ? Activer le compte s'il était désactivé
2. ? Déverrouiller le compte s'il était verrouillé
3. ? Accorder le droit "Ouvrir une session localement"
4. ? Configurer les permissions du profil
5. ? **NOUVEAU**: Forcer les permissions sur les fichiers critiques (NTUSER.DAT, etc.)
   - **Applique la "Trinité" des permissions**: Utilisateur + SYSTEM + Administrateurs
   - **Spécifiquement sur NTUSER.DAT** pour que SYSTEM puisse charger la stratégie de groupe
   - Désactive l'héritage et force les ACLs directement sur les fichiers cachés/système

## Solutions Manuelles

### Méthode 1: Utiliser l'Éditeur de Stratégie de Groupe Locale

1. **Ouvrir l'éditeur de stratégie de groupe**
   - Appuyez sur `Win + R`
   - Tapez `gpedit.msc` et appuyez sur Entrée
   - Si vous obtenez une erreur "Introuvable", vous utilisez Windows Home (passez à la Méthode 2)

2. **Accorder le droit de connexion**
   - Naviguez vers : `Configuration ordinateur > Paramètres Windows > Paramètres de sécurité > Stratégies locales > Attribution des droits utilisateur`
   - Double-cliquez sur **"Ouvrir une session localement"** (Allow log on locally)
   - Cliquez sur "Ajouter un utilisateur ou un groupe"
   - Tapez le nom d'utilisateur et cliquez sur "OK"
   - Cliquez sur "Appliquer" puis "OK"

3. **Vérifier les restrictions de connexion**
   - Dans le même dossier, vérifiez **"Refuser l'ouverture d'une session locale"** (Deny log on locally)
   - Si votre utilisateur y figure, RETIREZ-LE

4. **Redémarrer l'ordinateur**

### Méthode 2: Utiliser la Console de Stratégie de Sécurité Locale

1. **Ouvrir la console de sécurité**
   - Appuyez sur `Win + R`
   - Tapez `secpol.msc` et appuyez sur Entrée

2. **Configurer les droits**
   - Allez dans : `Stratégies locales > Attribution des droits utilisateur`
   - Double-cliquez sur **"Ouvrir une session localement"**
   - Ajoutez votre utilisateur
   - Vérifiez que l'utilisateur n'est PAS dans "Refuser l'ouverture d'une session locale"

3. **Redémarrer l'ordinateur**

### Méthode 3: Utiliser la Gestion des Comptes Utilisateurs

1. **Ouvrir Gestion de l'ordinateur**
   - Clic droit sur "Ce PC" ou "Poste de travail"
   - Sélectionnez "Gérer"
   - Ou tapez `compmgmt.msc` dans l'exécution (Win + R)

2. **Vérifier l'état du compte**
   - Naviguez vers : `Outils système > Utilisateurs et groupes locaux > Utilisateurs`
   - Double-cliquez sur votre compte importé
   - Dans l'onglet "Général":
     - ? Assurez-vous que "Le compte est désactivé" est **DÉCOCHÉ**
     - ? Assurez-vous que "L'utilisateur ne peut pas changer de mot de passe" est configuré selon vos besoins

3. **Vérifier l'appartenance aux groupes**
   - Onglet "Membre de"
   - Assurez-vous que l'utilisateur est membre du groupe **"Utilisateurs"**
   - Si nécessaire, ajoutez-le au groupe "Administrateurs" (attention: donne tous les droits)

### Méthode 4: Via PowerShell (Avancé)

Exécutez PowerShell **en tant qu'Administrateur**:

```powershell
# Activer le compte
net user NomUtilisateur /active:yes

# Accorder le droit de connexion locale
$userName = "NomUtilisateur"
$tempFile = [System.IO.Path]::GetTempFileName()
secedit /export /cfg $tempFile /quiet
$content = Get-Content $tempFile
$sidString = (New-Object System.Security.Principal.NTAccount($userName)).Translate([System.Security.Principal.SecurityIdentifier]).Value
$content = $content -replace '(SeInteractiveLogonRight\s*=\s*)(.*)','$1$2,*' + $sidString
$content | Set-Content $tempFile
secedit /configure /db secedit.sdb /cfg $tempFile /quiet
Remove-Item $tempFile
Remove-Item secedit.sdb -Force -ErrorAction SilentlyContinue

# Redémarrer pour appliquer les changements
Write-Host "Veuillez redémarrer votre ordinateur pour appliquer les modifications."
```

## Cas Spéciaux

### Pour les ordinateurs joints à un domaine

Si votre ordinateur est joint à un domaine Active Directory, les stratégies de groupe peuvent être appliquées depuis le contrôleur de domaine. Dans ce cas:

1. Contactez votre administrateur système
2. Demandez que les stratégies de groupe du domaine autorisent la connexion locale pour cet utilisateur
3. Vous ne pourrez peut-être pas modifier ces paramètres localement

### Pour Windows Home Edition

Windows Home n'inclut pas `gpedit.msc`. Utilisez:
- **Méthode 2** (secpol.msc) si disponible
- **Méthode 3** (Gestion de l'ordinateur)
- **Méthode 4** (PowerShell)

## Vérification Finale

Après avoir appliqué les corrections:

1. ? **Redémarrez votre ordinateur** (important!)
2. Sur l'écran de connexion, sélectionnez l'utilisateur importé
3. Entrez le mot de passe (ou laissez vide si aucun mot de passe n'a été défini)

## Si le Problème Persiste

### Vérifications Supplémentaires

1. **Vérifier les journaux d'événements Windows**
   - Ouvrez "Observateur d'événements" (eventvwr.msc)
   - Allez dans : `Journaux Windows > Sécurité`
   - Cherchez des événements avec l'ID 4625 (échec de connexion)
   - Lisez les détails pour identifier la cause exacte

2. **Réinitialiser le mot de passe**
   ```cmd
   net user NomUtilisateur NouveauMotDePasse
   ```

3. **Recréer le profil utilisateur**
   - Supprimez l'utilisateur importé
   - Relancez l'import OpenWizz
   - Les corrections automatiques seront réappliquées

## Prévention

Pour les imports futurs, OpenWizz configure automatiquement:
- ? Activation du compte
- ? Déverrouillage du compte
- ? Droits de connexion locale
- ? Permissions du profil

Si vous rencontrez toujours des problèmes, il s'agit probablement de restrictions de stratégie de groupe d'entreprise qui nécessitent une intervention administrative.

## Support

Pour plus d'aide:
1. Consultez les journaux OpenWizz dans `%APPDATA%\OpenWizz\logs\`
2. Ouvrez une issue sur GitHub: https://github.com/Sartome/OpenWizz/issues
3. Incluez les détails des journaux d'événements Windows
