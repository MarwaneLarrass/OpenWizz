# Format de Fichier .wizz.zst - Spécification Technique

## Vue d'ensemble

Le format **`.wizz.zst`** est le format propriétaire d'OpenWizz pour la sauvegarde et la migration de profils utilisateur Windows. Il combine :
- Compression haute performance (Zstandard)
- Chiffrement optionnel (AES-256-GCM)
- Vérification d'intégrité (hashes, Merkle tree)
- Métadonnées riches (manifeste JSON)

## Extension Double

`.wizz.zst` utilise une **extension double** :
- **`.wizz`** : Format propriétaire OpenWizz (conteneur)
- **`.zst`** : Compression Zstandard

**Exemple** : `JohnDoe_Profile_2026-01-15.wizz.zst`

---

## Structure Binaire

### Layout Global

```
┌─────────────────────────────────────────────────────────────┐
│  Header (256 bytes)                                         │
├─────────────────────────────────────────────────────────────┤
│  Encryption Metadata (variable, si chiffré)                 │
├─────────────────────────────────────────────────────────────┤
│  Manifest Block (compressed JSON)                           │
├─────────────────────────────────────────────────────────────┤
│  Data Block 1 (compressed)                                  │
├─────────────────────────────────────────────────────────────┤
│  Data Block 2 (compressed)                                  │
├─────────────────────────────────────────────────────────────┤
│  ...                                                        │
├─────────────────────────────────────────────────────────────┤
│  Data Block N (compressed)                                  │
├─────────────────────────────────────────────────────────────┤
│  Footer (64 bytes)                                          │
└─────────────────────────────────────────────────────────────┘
```

---

## Header (256 bytes)

Le header contient les métadonnées essentielles pour identifier et valider le fichier.

### Format Binaire

```cpp
struct WizzHeader {
    // Magic Number (8 bytes)
    char magic[8];              // "OPENWIZZ" (0x4F 0x50 0x45 0x4E 0x57 0x49 0x5A 0x5A)
    
    // Version (4 bytes)
    uint16_t majorVersion;      // Version majeure (ex: 1)
    uint16_t minorVersion;      // Version mineure (ex: 0)
    
    // Format Flags (4 bytes)
    uint32_t flags;             // Bitflags (voir ci-dessous)
    
    // Compression Info (8 bytes)
    uint32_t compressionLevel;  // Niveau Zstd (0-22)
    uint32_t dictId;            // ID du dictionnaire (0 = aucun)
    
    // Encryption Info (68 bytes)
    uint8_t encryptionAlgorithm; // 0=None, 1=AES-256-GCM
    uint8_t reserved1[3];       // Alignement
    uint8_t salt[32];           // Salt Argon2 (si chiffré)
    uint8_t nonce[32];          // Nonce AES-GCM (si chiffré)
    
    // Integrity Info (96 bytes)
    uint8_t manifestHash[64];   // SHA-512 du manifeste
    uint8_t dataHash[32];       // SHA-256 de toutes les données
    
    // Offsets (16 bytes)
    uint64_t manifestOffset;    // Offset du manifeste
    uint64_t dataOffset;        // Offset des données
    
    // Metadata (48 bytes)
    uint64_t creationTime;      // Timestamp UNIX (UTC)
    uint64_t totalSize;         // Taille décompressée totale
    uint32_t fileCount;         // Nombre de fichiers
    uint32_t blockCount;        // Nombre de blocs de données
    char username[32];          // Nom d'utilisateur (UTF-16)
    
    // Reserved (8 bytes)
    uint8_t reserved2[8];       // Pour extensions futures
};
```

### Flags (32 bits)

```
Bit 0:   Encrypted           (1 = chiffré)
Bit 1:   Solid Archive       (1 = archive solide)
Bit 2:   Merkle Tree         (1 = Merkle tree présent)
Bit 3:   Compressed Manifest (1 = manifeste compressé)
Bit 4-7: Compression Algorithm (0=Zstd, 1-15=reserved)
Bit 8:   ACL Preserved       (1 = ACL/SDDL inclus)
Bit 9:   VSS Snapshot        (1 = créé depuis VSS)
Bits 10-31: Reserved
```

**Exemples** :
- `0x00000001` : Chiffré uniquement
- `0x00000005` : Chiffré + Merkle tree
- `0x00000108` : ACL préservés

---

## Encryption Metadata (variable)

Si le flag `Encrypted` est activé, cette section contient les métadonnées de chiffrement.

### Format

```cpp
struct EncryptionMetadata {
    // Key Derivation (32 bytes)
    uint32_t kdfAlgorithm;      // 1=Argon2id
    uint32_t opsLimit;          // Argon2 ops limit
    uint32_t memLimit;          // Argon2 mem limit (bytes)
    uint8_t kdfParams[20];      // Paramètres additionnels
    
    // Recovery Key (optional, 64 bytes)
    uint8_t hasRecoveryKey;     // 1 = présent
    uint8_t reserved[3];
    uint8_t recoveryKeyId[32];  // ID de la clé de récupération
    uint8_t wrappedRecoveryKey[28]; // Clé de récupération chiffrée
};
```

**Taille totale** : 96 bytes si présent

---

## Manifest Block

Le manifeste est un fichier **JSON compressé** contenant toutes les métadonnées du profil.

### Structure JSON

```json
{
  "version": "1.0",
  "profile": {
    "username": "JohnDoe",
    "sid": "S-1-5-21-...",
    "profilePath": "C:\\Users\\JohnDoe",
    "domain": "",
    "creationTime": "2026-01-15T14:30:00Z",
    "lastModified": "2026-01-15T16:45:23Z"
  },
  "export": {
    "timestamp": "2026-01-15T17:00:00Z",
    "hostname": "DESKTOP-ABC123",
    "os": "Windows 11 Pro",
    "osVersion": "10.0.22631",
    "toolVersion": "1.0.0"
  },
  "options": {
    "includeDocuments": true,
    "includeDesktop": true,
    "includeAppData": true,
    "compressionLevel": 6,
    "encrypted": false,
    "vssSnapshot": true
  },
  "files": [
    {
      "path": "Desktop/document.pdf",
      "size": 1048576,
      "hash": "sha256:a1b2c3d4...",
      "attributes": "Archive",
      "creationTime": "2025-12-01T10:00:00Z",
      "modificationTime": "2026-01-10T14:30:00Z",
      "blockIndex": 0,
      "offset": 0,
      "compressedSize": 524288
    },
    {
      "path": "Documents/report.docx",
      "size": 2097152,
      "hash": "sha256:e5f6g7h8...",
      "attributes": "Archive",
      "creationTime": "2026-01-05T09:15:00Z",
      "modificationTime": "2026-01-14T11:20:00Z",
      "blockIndex": 0,
      "offset": 524288,
      "compressedSize": 1048576,
      "acl": "O:S-1-5-21-...G:S-1-5-21-...D:(A;;FA;;;SY)..." // SDDL si préservé
    }
  ],
  "registry": {
    "hives": [
      {
        "key": "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer",
        "file": "registry/Explorer.reg",
        "hash": "sha256:i9j0k1l2..."
      }
    ]
  },
  "merkleTree": {
    "root": "sha256:m3n4o5p6...",
    "levels": 3,
    "nodes": [
      {"hash": "sha256:q7r8s9t0...", "left": 1, "right": 2},
      {"hash": "sha256:u1v2w3x4...", "left": 3, "right": 4}
    ]
  },
  "statistics": {
    "totalFiles": 1523,
    "totalSize": 7340032000,
    "compressedSize": 2936012800,
    "compressionRatio": 2.5,
    "exportDuration": 127.4
  }
}
```

### Compression du Manifeste

Le manifeste est compressé avec **Zstd niveau 9** (meilleur ratio) :

```
┌────────────────────────────────────┐
│  Manifest Block Header (16 bytes)  │
├────────────────────────────────────┤
│  uint64_t uncompressedSize         │
│  uint64_t compressedSize           │
├────────────────────────────────────┤
│  Compressed JSON Data              │
└────────────────────────────────────┘
```

---

## Data Blocks

Les données sont stockées en **blocs compressés indépendants** pour permettre :
- ✅ Décompression parallèle
- ✅ Restauration partielle
- ✅ Meilleure résilience (un bloc corrompu n'affecte pas les autres)

### Structure d'un Data Block

```
┌────────────────────────────────────┐
│  Block Header (32 bytes)           │
├────────────────────────────────────┤
│  uint32_t blockId                  │  ID unique du bloc
│  uint32_t blockType                │  0=Files, 1=Registry, 2=Metadata
│  uint64_t uncompressedSize         │  Taille décompressée
│  uint64_t compressedSize           │  Taille compressée
│  uint8_t hash[32]                  │  SHA-256 du bloc décompressé
├────────────────────────────────────┤
│  Compressed Data                   │  Données compressées avec Zstd
└────────────────────────────────────┘
```

### Taille des Blocs

- **Standard** : 64 MB décompressé
- **Petit profil** (< 1 GB) : 32 MB
- **Très gros profil** (> 50 GB) : 128 MB

**Exemple** : Profil de 10 GB décompressé → ~160 blocs de 64 MB

---

## Footer (64 bytes)

Le footer permet la validation et l'accès rapide aux métadonnées.

### Format

```cpp
struct WizzFooter {
    // Validation
    uint8_t headerHash[32];     // SHA-256 du header
    uint8_t manifestHashCopy[32]; // Copie du hash du manifeste
    
    // Magic Footer
    char footerMagic[8];        // "WIZZEND\0"
};
```

---

## Chiffrement

Si l'option `Encrypted` est activée, **toutes les données** (manifeste + blocs) sont chiffrées.

### Algorithme : AES-256-GCM

**Avantages** :
- ✅ AEAD (Authenticated Encryption with Associated Data)
- ✅ Intégrité garantie (MAC intégré)
- ✅ Parallélisable (GCM mode)

### Processus de Chiffrement

```
1. Dérivation de clé :
   Password → Argon2id → Key (256 bits)

2. Pour chaque bloc :
   a. Générer un nonce unique (incrémental)
   b. Chiffrer : AES-256-GCM(key, nonce, plaintext) → ciphertext + tag
   c. Stocker : [nonce][ciphertext][tag]

3. Vérification :
   - MAC vérifié à la lecture
   - Si échec → corruption ou mauvais mot de passe
```

### Dérivation de Clé (Argon2id)

```cpp
// Paramètres par défaut
const uint32_t ARGON2_OPSLIMIT = crypto_pwhash_OPSLIMIT_INTERACTIVE;  // ~100ms
const uint32_t ARGON2_MEMLIMIT = crypto_pwhash_MEMLIMIT_INTERACTIVE;  // ~64 MB

// Dérivation
crypto_pwhash(
    key, sizeof(key),
    password, passwordLen,
    salt,
    ARGON2_OPSLIMIT,
    ARGON2_MEMLIMIT,
    crypto_pwhash_ALG_ARGON2ID13
);
```

**Sécurité** :
- ✅ Résistant aux attaques GPU (memory-hard)
- ✅ Salt unique par archive
- ✅ Paramètres ajustables selon le niveau de sécurité

---

## Merkle Tree (optionnel)

Pour les gros profils, un **Merkle tree** peut être généré pour :
- ✅ Vérification d'intégrité incrémentale
- ✅ Détection rapide de corruption
- ✅ Restauration partielle avec validation

### Structure

```
         [Root Hash]
         /         \
    [Hash 1-2]   [Hash 3-4]
      /   \        /   \
  [H1]  [H2]   [H3]  [H4]
   |     |      |     |
 Bloc1 Bloc2 Bloc3 Bloc4
```

### Stockage

Le Merkle tree est stocké dans le **manifeste JSON** :

```json
{
  "merkleTree": {
    "root": "sha256:abcd1234...",
    "algorithm": "sha256",
    "levels": 3,
    "nodes": [
      {
        "hash": "sha256:efgh5678...",
        "left": 1,
        "right": 2
      },
      ...
    ]
  }
}
```

---

## ACL et SDDL

Si l'option `preserveSddl` est activée, les ACL Windows sont préservées.

### Format

Pour chaque fichier/dossier avec ACL :

```json
{
  "path": "Desktop/SecretFolder",
  "acl": "O:S-1-5-21-...G:S-1-5-21-...D:(A;;FA;;;SY)(A;;0x1200a9;;;BA)...",
  "sddlVersion": "1"
}
```

**SDDL** (Security Descriptor Definition Language) :
- `O:` : Owner
- `G:` : Group
- `D:` : DACL (Discretionary Access Control List)
- `S:` : SACL (System Access Control List)

### Translation de SIDs

Lors de l'importation sur une machine différente, les SIDs sont **traduits** :

```
Machine Source : S-1-5-21-1234567890-...
Machine Cible  : S-1-5-21-9876543210-...

Mapping : JohnDoe@SourcePC → JohnDoe@TargetPC
```

---

## Exemples de Fichiers

### Petit Profil (1 GB)

```
JohnDoe_Profile_2026-01-15.wizz.zst
Size: 400 MB (compressed)
Blocks: 16 × 64 MB
Encryption: No
Merkle Tree: No
```

### Profil Moyen (10 GB)

```
JaneSmith_Profile_2026-01-15.wizz.zst
Size: 4 GB (compressed)
Blocks: 160 × 64 MB
Encryption: Yes (AES-256-GCM)
Merkle Tree: Yes
ACL Preserved: Yes
```

### Gros Profil (50 GB)

```
Admin_Profile_2026-01-15.wizz.zst
Size: 18 GB (compressed)
Blocks: 391 × 128 MB
Encryption: Yes
Merkle Tree: Yes
VSS Snapshot: Yes
```

---

## Outils de Validation

### Vérification d'Intégrité

```cpp
bool ValidateArchive(const std::filesystem::path& archivePath)
{
    // 1. Lire le header
    WizzHeader header = ReadHeader(archivePath);
    
    // 2. Vérifier le magic number
    if (memcmp(header.magic, "OPENWIZZ", 8) != 0) {
        return false; // Pas un fichier .wizz
    }
    
    // 3. Vérifier le hash du manifeste
    auto manifest = ReadManifest(archivePath);
    auto manifestHash = SHA512(manifest);
    if (memcmp(manifestHash, header.manifestHash, 64) != 0) {
        return false; // Manifeste corrompu
    }
    
    // 4. Vérifier chaque bloc (si Merkle tree présent)
    if (header.flags & FLAG_MERKLE_TREE) {
        return ValidateMerkleTree(archivePath, manifest);
    }
    
    // 5. Vérifier tous les blocs manuellement
    for (uint32_t i = 0; i < header.blockCount; ++i) {
        auto block = ReadBlock(archivePath, i);
        auto blockHash = SHA256(DecompressBlock(block));
        if (blockHash != manifest.files[i].hash) {
            return false; // Bloc corrompu
        }
    }
    
    return true;
}
```

### Détection de Corruption

```bash
# Avec OpenWizz CLI
OpenWizz.exe verify --file JohnDoe_Profile.wizz.zst

Output:
✓ Header: Valid
✓ Manifest: Valid (SHA-512 match)
✓ Merkle Tree: Valid (root hash match)
✓ Blocks: 160/160 valid
✓ Archive integrity: OK
```

---

## Évolutions Futures

### Version 1.1 (prévue)

- [ ] Support de compression LZMA (meilleur ratio)
- [ ] Compression différentielle (delta encoding)
- [ ] Signatures numériques (code signing)

### Version 2.0 (prévue)

- [ ] Format conteneur multi-profils
- [ ] Streaming network (export direct vers serveur)
- [ ] Chiffrement post-quantum (résistant aux ordinateurs quantiques)

---

## Références

- **Zstandard** : https://github.com/facebook/zstd
- **libsodium** : https://libsodium.gitbook.io/
- **SDDL** : https://learn.microsoft.com/windows/win32/secauthz/security-descriptor-definition-language
- **VSS** : https://learn.microsoft.com/windows/win32/vss/volume-shadow-copy-service-portal

---

**Auteur** : Équipe OpenWizz  
**Version** : 1.0  
**Date** : 2026-01-15
