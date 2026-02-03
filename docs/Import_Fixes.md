# Corrections Import - OpenWizz

## Problèmes Identifiés et Corrigés

### 1. ✅ Mot de passe non défini après création de compte

**Problème** : Quand un nouvel utilisateur est créé, un mot de passe temporaire est généré mais l'utilisateur ne le connaît pas. Après le test, la session locale n'a pas de mot de passe défini par l'utilisateur.

**Cause** : Le code générait un mot de passe temporaire aléatoire sans en informer l'utilisateur, et ne le supprimait pas après l'import.

**Solution Implémentée** :

1. **Nouvelles propriétés ajoutées** (`ImportViewModel.cs`) :
   - `SetCustomPassword` : Permet à l'utilisateur de définir son propre mot de passe
   - `NewAccountPassword` : Stocke le mot de passe personnalisé
   - `RemovePasswordAfterImport` : Option pour informer l'utilisateur comment supprimer le mot de passe

2. **Logique améliorée** :
   - Si l'utilisateur choisit un mot de passe personnalisé → utilisation de ce mot de passe
   - Sinon → génération d'un mot de passe aléatoire temporaire
   - Affichage d'une boîte de dialogue avec le mot de passe temporaire si l'utilisateur ne veut pas le supprimer
   - Instructions claires pour supprimer le mot de passe manuellement après l'import

3. **Fichiers modifiés** :
   - `ui/ViewModels/ImportViewModel.cs` (lignes 103-110, 481-560, 264-317)

**Résultat** :
- ✅ L'utilisateur est maintenant informé du mot de passe temporaire
- ✅ Instructions claires pour supprimer le mot de passe si souhaité
- ✅ Option pour définir un mot de passe personnalisé dès la création

---

### 2. ✅ Importation sans vérification de doublons (WiFi)

**Problème** : L'importation réimportait les profils WiFi même s'ils existaient déjà sur la machine cible, créant potentiellement des doublons ou des erreurs.

**Cause** : Le code `WifiExporter::ImportProfilesFromFolder` n'effectuait aucune vérification d'existence avant d'importer un profil WiFi.

**Solution Implémentée** :

1. **Nouvelle fonction de vérification** (`main/system/WifiExporter.cpp`) :
   ```cpp
   static bool WifiProfileExists(const std::wstring& ssid)
   ```
   - Utilise `netsh wlan show profile name="<SSID>"` pour vérifier si le profil existe
   - Retourne `true` si le profil existe déjà, `false` sinon

2. **Logique d'import améliorée** :
   - Avant d'importer chaque profil WiFi, vérification de son existence
   - Si le profil existe → Skip avec log informatif
   - Sinon → Import normal
   - Compteurs séparés : `successCount`, `failCount`, `skippedCount`

3. **Messages améliorés** :
   - `"WiFi profile already exists, skipping: <SSID>"`
   - Résumé final : `"Imported: X, Skipped (already exists): Y, Failed: Z"`

4. **Fichiers modifiés** :
   - `main/system/WifiExporter.cpp` (lignes 106-166, 166-261)

**Résultat** :
- ✅ Pas de doublons de profils WiFi
- ✅ Import plus rapide (skip des profils existants)
- ✅ Logs clairs pour l'utilisateur

---

### 3. 🔄 Périphériques (TODO - Non implémenté)

**Note** : La vérification des périphériques existants n'a pas été implémentée car :
1. Le code d'import de périphériques n'a pas été identifié dans la codebase actuelle
2. Les périphériques sont généralement gérés par Windows automatiquement (Plug & Play)
3. L'import de pilotes de périphériques est rarement nécessaire

**Recommandation** :
- Si un import de pilotes est nécessaire, utiliser une approche similaire à celle du WiFi
- Vérifier avec `pnputil /enum-drivers` si un pilote est déjà installé
- Utiliser `pnputil /add-driver` uniquement si le pilote n'existe pas

---

## Tests Recommandés

### Test 1 : Création de compte avec mot de passe personnalisé

1. Ouvrir l'onglet "Import"
2. Sélectionner "Create New User Account"
3. Entrer un nom d'utilisateur : `TestUser1`
4. **Cocher** "Set Custom Password"
5. Entrer un mot de passe : `TestPassword123!`
6. Lancer l'import
7. **Vérification** :
   - Après l'import, essayer de se connecter avec `TestUser1` / `TestPassword123!`
   - ✅ La connexion doit réussir avec le mot de passe défini

### Test 2 : Création de compte avec mot de passe aléatoire (à supprimer)

1. Ouvrir l'onglet "Import"
2. Sélectionner "Create New User Account"
3. Entrer un nom d'utilisateur : `TestUser2`
4. **Décocher** "Set Custom Password"
5. **Cocher** "Remove Password After Import"
6. Lancer l'import
7. **Vérification** :
   - Une boîte de dialogue avec instructions apparaît
   - Suivre les instructions pour supprimer le mot de passe
   - ✅ La connexion sans mot de passe doit fonctionner

### Test 3 : Import de profils WiFi existants

1. **Prérequis** :
   - Avoir un export de profil contenant des profils WiFi
   - S'assurer que le PC cible a déjà un ou plusieurs profils WiFi identiques
2. Lancer l'import du profil
3. **Vérification** :
   - Vérifier les logs : `"WiFi profile already exists, skipping: <SSID>"`
   - Vérifier que le résumé affiche `"Skipped (already exists): X"`
   - ✅ Pas de doublons dans la liste des profils WiFi
   - Ouvrir les paramètres WiFi → Vérifier qu'il n'y a pas de doublons

---

## Améliorations Futures

### Court terme
- [ ] Ajouter un bouton "Show Password" pour voir le mot de passe temporaire généré
- [ ] Implémenter une fonction native C++ pour supprimer le mot de passe automatiquement

### Moyen terme
- [ ] Détecter automatiquement si le PC cible a les mêmes profils WiFi que l'export
- [ ] Proposer une option "Merge WiFi Profiles" (fusionner au lieu de skip)

### Long terme
- [ ] Vérification des pilotes de périphériques
- [ ] Import sélectif de profils WiFi (checkbox pour chaque réseau)

---

## Fichiers Modifiés

### C++ (main/)
- `main/system/WifiExporter.cpp`
  - Ajout de la fonction `WifiProfileExists()` (lignes 106-166)
  - Modification de `ImportProfilesFromFolder()` (lignes 166-261)
  - Ajout du compteur `skippedCount`

### C# (ui/)
- `ui/ViewModels/ImportViewModel.cs`
  - Ajout des propriétés password (lignes 103-110)
  - Modification de `CreateAndInitializeUser()` (lignes 481-560)
  - Modification de `ProcessSingleImport()` (lignes 264-317)
  - Ajout du tracking de compte créé (`_createdAccountPassword`, `_createdAccountUsername`)

---

## Compilation et Déploiement

✅ **Build Status** : Génération réussie

Aucune erreur de compilation, toutes les modifications sont compatibles avec le code existant.

---

**Auteur** : GitHub Copilot  
**Date** : 2026-01-XX  
**Version** : 1.1-import-fixes

