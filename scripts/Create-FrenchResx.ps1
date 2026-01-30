# Script PowerShell pour générer tous les fichiers .resx français
# Copie les fichiers anglais et applique les traductions

$files = @(
    @{English="ui\Resources\Shared\SharedStrings.resx"; French="ui\Resources\Shared\SharedStrings.fr.resx"},
    @{English="ui\Resources\Advanced\AdvancedStrings.resx"; French="ui\Resources\Advanced\AdvancedStrings.fr.resx"},
    @{English="ui\Resources\Export\ExportStrings.resx"; French="ui\Resources\Export\ExportStrings.fr.resx"},
    @{English="ui\Resources\Import\ImportStrings.resx"; French="ui\Resources\Import\ImportStrings.fr.resx"},
    @{English="ui\Resources\Profiles\ProfilesStrings.resx"; French="ui\Resources\Profiles\ProfilesStrings.fr.resx"},
    @{English="ui\Resources\Queue\QueueStrings.resx"; French="ui\Resources\Queue\QueueStrings.fr.resx"},
    @{English="ui\Resources\Settings\SettingsStrings.resx"; French="ui\Resources\Settings\SettingsStrings.fr.resx"},
    @{English="ui\Properties\Resources.resx"; French="ui\Properties\Resources.fr.resx"}
)

# Dictionnaire de traductions basiques
$translations = @{
    "Apply" = "Appliquer"
    "Cancel" = "Annuler"
    "Close" = "Fermer"
    "Delete" = "Supprimer"
    "Edit" = "Éditer"
    "No" = "Non"
    "OK" = "OK"
    "Refresh" = "Actualiser"
    "Save" = "Enregistrer"
    "Yes" = "Oui"
    "Add" = "Ajouter"
    "All" = "Tout"
    "Back" = "Retour"
    "Browse" = "Parcourir"
    "Clear" = "Effacer"
    "Confirm" = "Confirmer"
    "Error" = "Erreur"
    "Finish" = "Terminer"
    "Information" = "Information"
    "Loading" = "Chargement"
    "Next" = "Suivant"
    "None" = "Aucun"
    "Pause" = "Pause"
    "Ready" = "Prêt"
    "Remove" = "Retirer"
    "Resume" = "Reprendre"
    "Retry" = "Réessayer"
    "Skip" = "Ignorer"
    "Start" = "Démarrer"
    "Stop" = "Arrêter"
    "Success" = "Succès"
    "Unknown" = "Inconnu"
    "Validation" = "Validation"
    "Warning" = "Avertissement"
    "Profile Migration Tool" = "Outil de Migration de Profils"
    "Run as Administrator" = "Exécutez en tant qu'administrateur"
    "Access denied" = "Accès refusé"
    "Profile" = "Profil"
    "Profiles" = "Profils"
    "Export" = "Exporter"
    "Import" = "Importer"
    "Settings" = "Paramètres"
    "Advanced" = "Avancé"
    "Queue" = "File d'attente"
    "Password" = "Mot de passe"
    "Password required" = "Mot de passe requis"
    "Please enter" = "Veuillez entrer"
    "Show password" = "Afficher le mot de passe"
    "Select" = "Sélectionner"
    "Folder selection" = "Sélection de dossier"
    "Archive" = "Archive"
    "Destination" = "Destination"
    "User" = "Utilisateur"
    "Username" = "Nom d'utilisateur"
    "Invalid" = "Invalide"
    "Failed" = "Échoué"
    "Succeeded" = "Réussi"
    "Complete" = "Terminé"
    "In progress" = "En cours"
    "Pending" = "En attente"
    "Cancelled" = "Annulé"
    "Calculating" = "Calcul en cours"
    "Scanning" = "Analyse"
    "Working" = "En cours"
    "Today" = "Aujourd'hui"
    "Yesterday" = "Hier"
    "Never" = "Jamais"
    "days ago" = "jour(s)"
    "weeks ago" = "semaine(s)"
    "months ago" = "mois"
    "Checking" = "Vérification"
    "Disk space" = "Espace disque"
    "Target user" = "Utilisateur cible"
    "Profile data" = "Données de profil"
}

foreach($file in $files) {
    if(Test-Path $file.English) {
        Write-Host "Processing: $($file.English)" -ForegroundColor Cyan
        
        # Copy English file to French
        Copy-Item $file.English $file.French -Force
        
        # Load XML
        [xml]$xml = Get-Content $file.French
        
        # Translate each entry
        foreach($data in $xml.root.data) {
            $value = $data.value
            if($value -and $translations.ContainsKey($value)) {
                $data.value = $translations[$value]
            }
        }
        
        # Save
        $xml.Save((Resolve-Path $file.French).Path)
        Write-Host "Created: $($file.French)" -ForegroundColor Green
    }
}

Write-Host "`nDone! All French .resx files have been created." -ForegroundColor Yellow
Write-Host "Note: Some strings may need manual translation for better context." -ForegroundColor Gray
