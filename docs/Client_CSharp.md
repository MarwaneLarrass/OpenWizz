# Interface et Logique C# - OpenWizz.UI

## Vue d'ensemble

L'interface utilisateur d'OpenWizz est une application **WPF (Windows Presentation Foundation)** construite sur **.NET 10**, offrant une expérience moderne et réactive pour la migration de profils utilisateur Windows.

---

## Table des Matières

1. [Architecture de l'Application](#architecture-de-lapplication)
2. [Pattern MVVM et Structure](#pattern-mvvm-et-structure)
3. [Couche Interop (P/Invoke)](#couche-interop-pinvoke)
4. [Services et Injection de Dépendances](#services-et-injection-de-dépendances)
5. [Fonctionnalités Utilisateur](#fonctionnalités-utilisateur)
6. [Gestion des Événements](#gestion-des-événements)
7. [Localisation et Thèmes](#localisation-et-thèmes)
8. [Sécurité et Privilèges](#sécurité-et-privilèges)

---

## Architecture de l'Application

### Structure des Répertoires

```
ui/
├── App.xaml.cs             # Point d'entrée de l'application
├── MainWindow.xaml         # Fenêtre principale
├── MainWindow.xaml.cs      # Code-behind
├── MainWindow.*.cs         # Fichiers partiels (Events, Helpers, Profiles, etc.)
│
├── Views/                  # Vues XAML
│   ├── ProfilesView.xaml
│   ├── SettingsView.xaml
│   ├── ProgressDialog.xaml
│   └── ...
│
├── ViewModels/             # ViewModels (pattern MVVM)
│   ├── MainViewModel.cs
│   ├── ExportViewModel.cs
│   ├── ImportViewModel.cs
│   └── ...
│
├── Services/               # Services métier
│   ├── CoreApiService.cs   # Wrapper autour de l'interop
│   ├── LocalizationService.cs
│   ├── ThemeService.cs
│   └── ...
│
├── Interop/                # Couche P/Invoke
│   ├── CoreApiInterop.cs   # API principale
│   ├── SecurityInterop.cs  # Sécurité et ACL
│   ├── MigrationInterop.cs # Migration avancée
│   └── ...
│
├── Helpers/                # Classes utilitaires
│   ├── ArchiveSettings.cs
│   ├── Wow64Helper.cs
│   └── ...
│
├── Models/                 # Modèles de données
│   ├── UserProfile.cs
│   ├── OperationResult.cs
│   └── ...
│
├── Resources/              # Ressources (locales, images, etc.)
│   ├── Strings/            # Fichiers de traduction
│   │   ├── en.json
│   │   ├── fr.json
│   │   └── ...
│   └── Images/
│
└── Styles/                 # Styles XAML
    ├── ButtonStyles.xaml
    ├── Colors.xaml
    └── ...
```

### Technologies Utilisées

| Technologie | Version | Usage |
|-------------|---------|-------|
| **.NET** | 10.0 | Framework principal |
| **WPF** | Latest | Interface graphique |
| **System.Text.Json** | Built-in | Sérialisation JSON |
| **Microsoft.Extensions.DependencyInjection** | 8.0+ | IoC Container |
| **LibraryImport** | .NET 7+ | Interop moderne |

### Configuration du Projet

```xml
<!-- OpenWizz.UI.csproj -->
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>WinExe</OutputType>
    <TargetFramework>net10.0-windows</TargetFramework>
    <UseWPF>true</UseWPF>
    <Nullable>enable</Nullable>
    <LangVersion>latest</LangVersion>
    <PlatformTarget>x64</PlatformTarget>
    <ApplicationManifest>app.manifest</ApplicationManifest>
  </PropertyGroup>

  <ItemGroup>
    <PackageReference Include="Microsoft.Extensions.DependencyInjection" Version="8.0.0" />
  </ItemGroup>
</Project>
```

---

## Pattern MVVM et Structure

### Approche Hybride

OpenWizz utilise une **approche hybride** :
- **MVVM complet** pour les vues complexes (Export, Import, Settings)
- **Code-behind simple** pour les vues simples (dialogs, popups)

**Pourquoi ?**
- ✅ MVVM apporte testabilité et séparation pour la logique complexe
- ✅ Code-behind est plus direct pour les interactions UI simples
- ✅ Pas de dogmatisme : choisir le bon outil pour le bon contexte

### Exemple : ExportViewModel

```csharp
using System.ComponentModel;
using System.Runtime.CompilerServices;
using System.Windows.Input;

namespace OpenWizz.UI.ViewModels;

/// <summary>
/// ViewModel pour la vue d'export de profil
/// </summary>
public class ExportViewModel : INotifyPropertyChanged
{
    private readonly CoreApiService _coreApi;
    private readonly DialogService _dialogService;

    private string _selectedUsername = string.Empty;
    private string _outputPath = string.Empty;
    private bool _isExporting;
    private int _progress;

    public ExportViewModel(
        CoreApiService coreApi,
        DialogService dialogService)
    {
        _coreApi = coreApi;
        _dialogService = dialogService;

        // Commandes
        ExportCommand = new RelayCommand(ExecuteExport, CanExecuteExport);
        BrowseCommand = new RelayCommand(ExecuteBrowse);
    }

    #region Properties

    public string SelectedUsername
    {
        get => _selectedUsername;
        set
        {
            if (_selectedUsername != value)
            {
                _selectedUsername = value;
                OnPropertyChanged();
                // Notifier la commande d'export que l'état a changé
                (ExportCommand as RelayCommand)?.RaiseCanExecuteChanged();
            }
        }
    }

    public string OutputPath
    {
        get => _outputPath;
        set
        {
            if (_outputPath != value)
            {
                _outputPath = value;
                OnPropertyChanged();
                (ExportCommand as RelayCommand)?.RaiseCanExecuteChanged();
            }
        }
    }

    public bool IsExporting
    {
        get => _isExporting;
        set
        {
            if (_isExporting != value)
            {
                _isExporting = value;
                OnPropertyChanged();
                (ExportCommand as RelayCommand)?.RaiseCanExecuteChanged();
            }
        }
    }

    public int Progress
    {
        get => _progress;
        set
        {
            if (_progress != value)
            {
                _progress = value;
                OnPropertyChanged();
            }
        }
    }

    #endregion

    #region Commands

    public ICommand ExportCommand { get; }
    public ICommand BrowseCommand { get; }

    private bool CanExecuteExport(object? parameter)
    {
        return !IsExporting 
            && !string.IsNullOrWhiteSpace(SelectedUsername)
            && !string.IsNullOrWhiteSpace(OutputPath);
    }

    private async void ExecuteExport(object? parameter)
    {
        try
        {
            IsExporting = true;
            Progress = 0;

            var options = new ExportOptions
            {
                IncludeDocuments = true,
                IncludeDesktop = true,
                CompressionLevel = 6
            };

            var result = await _coreApi.ExportProfileAsync(
                SelectedUsername,
                OutputPath,
                options,
                OnProgress
            );

            if (result.Success)
            {
                _dialogService.ShowSuccess("Export completed successfully!");
            }
            else
            {
                _dialogService.ShowError($"Export failed: {result.ErrorMessage}");
            }
        }
        catch (Exception ex)
        {
            _dialogService.ShowError($"Unexpected error: {ex.Message}");
        }
        finally
        {
            IsExporting = false;
            Progress = 0;
        }
    }

    private void ExecuteBrowse(object? parameter)
    {
        var dialog = new SaveFileDialog
        {
            Filter = "OpenWizz Archives (*.wizz.zst)|*.wizz.zst|All Files (*.*)|*.*",
            DefaultExt = ".wizz.zst",
            FileName = $"{SelectedUsername}_Profile"
        };

        if (dialog.ShowDialog() == true)
        {
            OutputPath = dialog.FileName;
        }
    }

    private void OnProgress(string message, int percent)
    {
        Progress = percent;
        // Mise à jour status (via binding ou event)
    }

    #endregion

    #region INotifyPropertyChanged

    public event PropertyChangedEventHandler? PropertyChanged;

    protected void OnPropertyChanged([CallerMemberName] string? propertyName = null)
    {
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }

    #endregion
}
```

### Binding XAML

```xml
<!-- Views/ExportView.xaml -->
<UserControl x:Class="OpenWizz.UI.Views.ExportView"
             xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
             xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
    
    <Grid>
        <Grid.RowDefinitions>
            <RowDefinition Height="Auto"/>
            <RowDefinition Height="Auto"/>
            <RowDefinition Height="Auto"/>
            <RowDefinition Height="*"/>
        </Grid.RowDefinitions>

        <!-- Username Selection -->
        <StackPanel Grid.Row="0" Margin="10">
            <TextBlock Text="Username:" FontWeight="Bold"/>
            <ComboBox ItemsSource="{Binding AvailableUsers}"
                      SelectedItem="{Binding SelectedUsername, Mode=TwoWay}"/>
        </StackPanel>

        <!-- Output Path -->
        <StackPanel Grid.Row="1" Margin="10">
            <TextBlock Text="Output Path:" FontWeight="Bold"/>
            <Grid>
                <Grid.ColumnDefinitions>
                    <ColumnDefinition Width="*"/>
                    <ColumnDefinition Width="Auto"/>
                </Grid.ColumnDefinitions>
                <TextBox Grid.Column="0" Text="{Binding OutputPath, Mode=TwoWay}"/>
                <Button Grid.Column="1" Content="Browse..." 
                        Command="{Binding BrowseCommand}"/>
            </Grid>
        </StackPanel>

        <!-- Progress -->
        <StackPanel Grid.Row="2" Margin="10" 
                    Visibility="{Binding IsExporting, Converter={StaticResource BoolToVisibilityConverter}}">
            <TextBlock Text="Exporting..."/>
            <ProgressBar Value="{Binding Progress}" Maximum="100" Height="20"/>
        </StackPanel>

        <!-- Export Button -->
        <Button Grid.Row="3" Content="Export Profile"
                Command="{Binding ExportCommand}"
                IsEnabled="{Binding IsExporting, Converter={StaticResource InverseBoolConverter}}"
                Margin="10"/>
    </Grid>
</UserControl>
```

---

## Couche Interop (P/Invoke)

### Nouvelle API : LibraryImport (.NET 7+)

OpenWizz utilise le nouveau **`LibraryImport`** au lieu de `DllImport` pour :
- ✅ **Performance** : Marshalling généré au moment de la compilation
- ✅ **Sécurité** : Vérification à la compilation
- ✅ **Maintenabilité** : Détection d'erreurs précoce

### Exemple : CoreApiInterop.cs

```csharp
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.Marshalling;

namespace OpenWizz.UI.Interop;

/// <summary>
/// Interop principal avec OpenWizz.dll
/// </summary>
public static partial class CoreApiInterop
{
    private const string DllName = "OpenWizz.dll";

    // ========================================================================
    // Initialization
    // ========================================================================

    /// <summary>
    /// Initialise l'API Core et retourne un handle
    /// </summary>
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvStdcall) })]
    private static partial int InitializeCoreApi(out IntPtr handle);

    /// <summary>
    /// Wrapper managé pour l'initialisation
    /// </summary>
    public static IntPtr Initialize()
    {
        int hr = InitializeCoreApi(out IntPtr handle);
        if (hr != 0) // S_OK = 0
        {
            throw new InvalidOperationException(
                $"Failed to initialize CoreApi. HRESULT: 0x{hr:X8}");
        }
        return handle;
    }

    // ========================================================================
    // Profile Export
    // ========================================================================

    /// <summary>
    /// Callback natif pour la progression
    /// </summary>
    [UnmanagedFunctionPointer(CallingConvention.Stdcall)]
    public delegate void ProgressCallback(
        [MarshalAs(UnmanagedType.LPWStr)] string message,
        int percent
    );

    /// <summary>
    /// Exporte un profil utilisateur (version native)
    /// </summary>
    [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf16)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvStdcall) })]
    private static partial int ExportProfileNative(
        IntPtr handle,
        string username,
        string outputPath,
        in ExportOptionsNative options,
        ProgressCallback? callback
    );

    /// <summary>
    /// Wrapper managé pour l'export
    /// </summary>
    public static void ExportProfile(
        IntPtr handle,
        string username,
        string outputPath,
        ExportOptions options,
        Action<string, int>? progressCallback)
    {
        // Conversion ExportOptions → ExportOptionsNative
        var nativeOptions = new ExportOptionsNative
        {
            IncludeDocuments = options.IncludeDocuments,
            IncludeDesktop = options.IncludeDesktop,
            CompressionLevel = options.CompressionLevel,
            EnableEncryption = options.EnableEncryption
        };

        if (!string.IsNullOrEmpty(options.Password))
        {
            // Copie sécurisée du mot de passe
            unsafe
            {
                fixed (char* pPassword = options.Password)
                {
                    int len = Math.Min(options.Password.Length, 255);
                    for (int i = 0; i < len; i++)
                    {
                        nativeOptions.Password[i] = pPassword[i];
                    }
                    nativeOptions.Password[len] = '\0';
                }
            }
        }

        // Wrapper du callback
        ProgressCallback? nativeCallback = null;
        if (progressCallback != null)
        {
            nativeCallback = (msg, percent) => progressCallback(msg, percent);
        }

        // Appel natif
        int hr = ExportProfileNative(
            handle, 
            username, 
            outputPath, 
            in nativeOptions, 
            nativeCallback
        );

        if (hr != 0)
        {
            throw new InvalidOperationException(
                $"ExportProfile failed. HRESULT: 0x{hr:X8}");
        }
    }

    /// <summary>
    /// Libère le handle
    /// </summary>
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvStdcall) })]
    private static partial void ReleaseCoreApi(IntPtr handle);
}
```

### Structures Marshallées

```csharp
/// <summary>
/// Structure native pour les options d'export
/// DOIT correspondre exactement à la structure C++
/// </summary>
[StructLayout(LayoutKind.Sequential, Pack = 4, CharSet = CharSet.Unicode)]
internal unsafe struct ExportOptionsNative
{
    [MarshalAs(UnmanagedType.Bool)]
    public bool IncludeDocuments;

    [MarshalAs(UnmanagedType.Bool)]
    public bool IncludeDesktop;

    public int CompressionLevel;

    [MarshalAs(UnmanagedType.Bool)]
    public bool EnableEncryption;

    // Fixed-size array pour le mot de passe
    public fixed char Password[256];
}

/// <summary>
/// Version managée (utilisée par le code C#)
/// </summary>
public class ExportOptions
{
    public bool IncludeDocuments { get; set; } = true;
    public bool IncludeDesktop { get; set; } = true;
    public bool IncludeDownloads { get; set; } = true;
    public int CompressionLevel { get; set; } = 6;
    public bool EnableEncryption { get; set; }
    public string? Password { get; set; }
}
```

### Custom Marshallers

Pour les types complexes, OpenWizz utilise des **Custom Marshallers** :

```csharp
/// <summary>
/// Marshaller personnalisé pour UserProfile
/// </summary>
[CustomMarshaller(typeof(UserProfile), MarshalMode.Default, typeof(UserProfileMarshaller))]
internal static class UserProfileMarshaller
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    internal unsafe struct UserProfileUnmanaged
    {
        public fixed char Username[256];
        public fixed char Path[512];
        public fixed char Sid[256];
        public long ProfileSize;
        public int Status; // ProfileStatus enum
    }

    /// <summary>
    /// Conversion managé → non-managé
    /// </summary>
    public static UserProfileUnmanaged ConvertToUnmanaged(UserProfile managed)
    {
        var unmanaged = new UserProfileUnmanaged
        {
            ProfileSize = managed.ProfileSize,
            Status = (int)managed.Status
        };

        unsafe
        {
            CopyString(managed.Username, unmanaged.Username, 256);
            CopyString(managed.Path, unmanaged.Path, 512);
            CopyString(managed.Sid, unmanaged.Sid, 256);
        }

        return unmanaged;
    }

    /// <summary>
    /// Conversion non-managé → managé
    /// </summary>
    public static UserProfile ConvertToManaged(UserProfileUnmanaged unmanaged)
    {
        unsafe
        {
            return new UserProfile
            {
                Username = new string(unmanaged.Username),
                Path = new string(unmanaged.Path),
                Sid = new string(unmanaged.Sid),
                ProfileSize = unmanaged.ProfileSize,
                Status = (ProfileStatus)unmanaged.Status
            };
        }
    }

    private static unsafe void CopyString(string? source, char* dest, int maxLength)
    {
        if (string.IsNullOrEmpty(source))
        {
            dest[0] = '\0';
            return;
        }

        int len = Math.Min(source.Length, maxLength - 1);
        fixed (char* src = source)
        {
            Buffer.MemoryCopy(src, dest, maxLength * sizeof(char), len * sizeof(char));
        }
        dest[len] = '\0';
    }
}
```

---

## Services et Injection de Dépendances

### Configuration du Container IoC

```csharp
// App.xaml.cs
public partial class App : Application
{
    private IServiceProvider? _serviceProvider;

    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);

        // Configuration des services
        var services = new ServiceCollection();
        ConfigureServices(services);
        _serviceProvider = services.BuildServiceProvider();

        // Démarrage de la fenêtre principale
        var mainWindow = _serviceProvider.GetRequiredService<MainWindow>();
        mainWindow.Show();
    }

    private void ConfigureServices(IServiceCollection services)
    {
        // Services singleton
        services.AddSingleton<LocalizationService>();
        services.AddSingleton<ThemeService>();
        services.AddSingleton<CoreApiService>();

        // Services scoped
        services.AddScoped<DialogService>();
        services.AddScoped<NotificationService>();

        // ViewModels
        services.AddTransient<MainViewModel>();
        services.AddTransient<ExportViewModel>();
        services.AddTransient<ImportViewModel>();
        services.AddTransient<SettingsViewModel>();

        // Windows
        services.AddTransient<MainWindow>();
    }
}
```

### Services Principaux

#### 1. CoreApiService

**Rôle** : Wrapper autour de l'interop pour simplifier l'utilisation.

```csharp
namespace OpenWizz.UI.Services;

/// <summary>
/// Service de haut niveau pour interagir avec la DLL native
/// </summary>
public class CoreApiService : IDisposable
{
    private IntPtr _handle;
    private readonly SemaphoreSlim _semaphore = new(1, 1);

    public CoreApiService()
    {
        _handle = CoreApiInterop.Initialize();
    }

    /// <summary>
    /// Exporte un profil de manière asynchrone
    /// </summary>
    public async Task<OperationResult> ExportProfileAsync(
        string username,
        string outputPath,
        ExportOptions options,
        IProgress<ProgressInfo>? progress = null,
        CancellationToken cancellationToken = default)
    {
        await _semaphore.WaitAsync(cancellationToken);
        try
        {
            var tcs = new TaskCompletionSource<OperationResult>();

            // Wrapper pour le callback natif
            CoreApiInterop.ProgressCallback callback = (msg, percent) =>
            {
                progress?.Report(new ProgressInfo
                {
                    Message = msg,
                    Percent = percent
                });

                if (cancellationToken.IsCancellationRequested)
                {
                    // TODO: Implémenter l'annulation côté natif
                }
            };

            // Exécution sur un thread de fond
            await Task.Run(() =>
            {
                try
                {
                    CoreApiInterop.ExportProfile(
                        _handle,
                        username,
                        outputPath,
                        options,
                        (msg, percent) => callback(msg, percent)
                    );

                    tcs.SetResult(OperationResult.Success());
                }
                catch (Exception ex)
                {
                    tcs.SetResult(OperationResult.Failure(ex.Message));
                }
            }, cancellationToken);

            return await tcs.Task;
        }
        finally
        {
            _semaphore.Release();
        }
    }

    /// <summary>
    /// Liste tous les profils utilisateur
    /// </summary>
    public async Task<List<UserProfile>> GetProfilesAsync()
    {
        return await Task.Run(() =>
        {
            return CoreApiInterop.EnumerateProfiles(_handle);
        });
    }

    public void Dispose()
    {
        if (_handle != IntPtr.Zero)
        {
            CoreApiInterop.ReleaseCoreApi(_handle);
            _handle = IntPtr.Zero;
        }
        _semaphore.Dispose();
    }
}
```

#### 2. LocalizationService

**Rôle** : Gestion des traductions multilingues.

```csharp
namespace OpenWizz.UI.Services;

/// <summary>
/// Service de localisation avec support multilingue
/// </summary>
public class LocalizationService
{
    private static readonly Lazy<LocalizationService> _instance = 
        new(() => new LocalizationService());

    public static LocalizationService Instance => _instance.Value;

    private Dictionary<string, string> _translations = new();
    private string _currentLanguage = "en";

    public string CurrentLanguage => _currentLanguage;

    private LocalizationService()
    {
        LoadLanguage("en"); // Langue par défaut
    }

    /// <summary>
    /// Charge un fichier de langue
    /// </summary>
    public void LoadLanguage(string languageCode)
    {
        var path = Path.Combine(
            AppContext.BaseDirectory,
            "Resources",
            "Strings",
            $"{languageCode}.json"
        );

        if (!File.Exists(path))
        {
            Debug.WriteLine($"Language file not found: {path}");
            return;
        }

        try
        {
            var json = File.ReadAllText(path);
            _translations = JsonSerializer.Deserialize<Dictionary<string, string>>(json)
                ?? new Dictionary<string, string>();
            _currentLanguage = languageCode;

            LanguageChanged?.Invoke(this, languageCode);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Failed to load language: {ex.Message}");
        }
    }

    /// <summary>
    /// Récupère une traduction par clé
    /// </summary>
    public string GetString(string key, string? defaultValue = null)
    {
        if (_translations.TryGetValue(key, out var value))
        {
            return value;
        }

        return defaultValue ?? $"[{key}]";
    }

    /// <summary>
    /// Récupère une traduction avec des paramètres
    /// </summary>
    public string GetString(string key, params object[] args)
    {
        var template = GetString(key);
        try
        {
            return string.Format(template, args);
        }
        catch
        {
            return template;
        }
    }

    public event EventHandler<string>? LanguageChanged;
}
```

#### 3. ThemeService

**Rôle** : Gestion des thèmes clair/sombre.

```csharp
namespace OpenWizz.UI.Services;

public enum AppTheme
{
    Light,
    Dark,
    System
}

/// <summary>
/// Service de gestion des thèmes
/// </summary>
public class ThemeService
{
    private AppTheme _currentTheme = AppTheme.System;

    public AppTheme CurrentTheme => _currentTheme;

    public void SetTheme(AppTheme theme)
    {
        _currentTheme = theme;

        var actualTheme = theme == AppTheme.System
            ? DetectSystemTheme()
            : theme;

        ApplyTheme(actualTheme);
        ThemeChanged?.Invoke(this, actualTheme);
    }

    private AppTheme DetectSystemTheme()
    {
        // Détection via le registre Windows
        using var key = Registry.CurrentUser.OpenSubKey(
            @"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");

        if (key?.GetValue("AppsUseLightTheme") is int value)
        {
            return value == 0 ? AppTheme.Dark : AppTheme.Light;
        }

        return AppTheme.Light; // Par défaut
    }

    private void ApplyTheme(AppTheme theme)
    {
        var app = Application.Current;
        var dictionaries = app.Resources.MergedDictionaries;

        // Supprimer l'ancien thème
        var oldTheme = dictionaries.FirstOrDefault(d => 
            d.Source?.OriginalString.Contains("Colors") == true);
        if (oldTheme != null)
        {
            dictionaries.Remove(oldTheme);
        }

        // Ajouter le nouveau thème
        var newTheme = new ResourceDictionary
        {
            Source = new Uri(
                $"Styles/Colors.{theme}.xaml",
                UriKind.Relative
            )
        };
        dictionaries.Add(newTheme);
    }

    public event EventHandler<AppTheme>? ThemeChanged;
}
```

---

## Fonctionnalités Utilisateur

### Vue d'ensemble des Fonctionnalités

| Fonctionnalité | Description | Vue |
|----------------|-------------|-----|
| **Liste des Profils** | Affichage de tous les profils utilisateur | `ProfilesView` |
| **Export de Profil** | Exportation vers fichier .wizz.zst | `ExportView` |
| **Import de Profil** | Importation depuis fichier | `ImportView` |
| **Paramètres** | Configuration de l'application | `SettingsView` |
| **Gestion des Privilèges** | Élévation UAC si nécessaire | `PrivilegeManager` |
| **File d'Attente** | Opérations asynchrones en arrière-plan | `QueuePanel` |
| **Forensic Mode** | Mode avancé pour l'analyse | `ForensicModeView` |

### Détail : Export de Profil

**Étapes** :
1. Sélection de l'utilisateur
2. Configuration des options (dossiers, compression, chiffrement)
3. Choix du fichier de sortie
4. Lancement de l'export
5. Affichage de la progression
6. Confirmation de réussite

**Code** :

```csharp
// MainWindow.xaml.cs (Export Button Click)
private async void ExportButton_Click(object sender, RoutedEventArgs e)
{
    // 1. Validation
    if (ProfilesDataGrid.SelectedItem is not UserProfile selectedProfile)
    {
        ShowError("Please select a profile to export.");
        return;
    }

    // 2. Dialog de sauvegarde
    var dialog = new SaveFileDialog
    {
        Filter = ArchiveSettings.FileFilter,
        DefaultExt = ArchiveSettings.Extension,
        FileName = ArchiveSettings.GetExportFileName(selectedProfile.Username)
    };

    if (dialog.ShowDialog() != true)
        return;

    // 3. Options d'export (depuis UI ou settings)
    var options = new ExportOptions
    {
        IncludeDocuments = IncludeDocumentsCheckBox.IsChecked ?? true,
        IncludeDesktop = IncludeDesktopCheckBox.IsChecked ?? true,
        CompressionLevel = CompressionLevelSlider.Value,
        EnableEncryption = EnableEncryptionCheckBox.IsChecked ?? false
    };

    if (options.EnableEncryption)
    {
        // Demander le mot de passe
        var passwordDialog = new PasswordPromptDialog();
        if (passwordDialog.ShowDialog() == true)
        {
            options.Password = passwordDialog.Password;
        }
        else
        {
            return; // Annulé
        }
    }

    // 4. Affichage du dialog de progression
    var progressDialog = new ProgressDialog
    {
        Owner = this,
        Title = "Exporting Profile..."
    };

    var progress = new Progress<ProgressInfo>(info =>
    {
        progressDialog.UpdateProgress(info.Message, info.Percent);
    });

    // 5. Export asynchrone
    progressDialog.Show();
    try
    {
        var result = await _coreApiService.ExportProfileAsync(
            selectedProfile.Username,
            dialog.FileName,
            options,
            progress,
            progressDialog.CancellationToken
        );

        if (result.Success)
        {
            ShowSuccess($"Profile exported successfully to:\n{dialog.FileName}");
        }
        else
        {
            ShowError($"Export failed:\n{result.ErrorMessage}");
        }
    }
    catch (OperationCanceledException)
    {
        ShowInfo("Export cancelled by user.");
    }
    catch (Exception ex)
    {
        ShowError($"Unexpected error:\n{ex.Message}");
        LogException(ex);
    }
    finally
    {
        progressDialog.Close();
    }
}
```

---

## Gestion des Événements

### Callbacks Asynchrones

**Problème** : Les callbacks natifs arrivent sur des threads de fond. Il faut marshaller sur le thread UI.

**Solution** : `Dispatcher.Invoke` ou `Dispatcher.InvokeAsync`

```csharp
// Callback natif (thread de fond)
private void OnNativeProgress(string message, int percent)
{
    // Marshalling sur le thread UI
    Dispatcher.InvokeAsync(() =>
    {
        ProgressBar.Value = percent;
        StatusText.Text = message;
    }, DispatcherPriority.DataBind);
}
```

### Throttling des Mises à Jour

Pour éviter de surcharger l'UI avec des centaines de mises à jour par seconde :

```csharp
private DateTime _lastUpdate = DateTime.MinValue;
private readonly TimeSpan _updateInterval = TimeSpan.FromMilliseconds(100);

private void OnProgress(string message, int percent)
{
    var now = DateTime.UtcNow;
    if (now - _lastUpdate < _updateInterval && percent < 100)
    {
        return; // Throttle
    }

    _lastUpdate = now;
    Dispatcher.InvokeAsync(() =>
    {
        UpdateUI(message, percent);
    });
}
```

---

## Localisation et Thèmes

### Fichiers de Traduction

**Format JSON** :

```json
// Resources/Strings/fr.json
{
  "App.Name": "OpenWizz",
  "Import.Header": "Importer un Profil",
  "Export.Header": "Exporter un Profil",
  "Profiles.Loading": "Chargement des profils...",
  "Error.NoProfileSelected": "Veuillez sélectionner un profil.",
  "Success.ExportCompleted": "Export terminé avec succès !"
}
```

### Utilisation en XAML

```xml
<!-- Ancien style (déprécié) -->
<TextBlock Text="{loc:LocalizedString Import.Header}"/>

<!-- Nouveau style (recommandé) -->
<TextBlock Text="{x:Static res:UIStrings.Import_Header}"/>
```

### Utilisation en C#

```csharp
// Via service
var text = LocalizationService.Instance.GetString("Import.Header");

// Avec paramètres
var text = LocalizationService.Instance.GetString(
    "Export.FilesProcessed", 
    filesCount, 
    totalFiles
);
// Résultat : "Processed 42 of 100 files"
```

---

## Sécurité et Privilèges

### Élévation UAC

Certaines opérations nécessitent des privilèges administrateur :
- Création de snapshots VSS
- Modification de profils système
- Accès à certains fichiers verrouillés

```csharp
namespace OpenWizz.UI.Services;

public class PrivilegeManager
{
    /// <summary>
    /// Vérifie si l'application s'exécute en tant qu'administrateur
    /// </summary>
    public static bool IsRunningAsAdmin()
    {
        var identity = WindowsIdentity.GetCurrent();
        var principal = new WindowsPrincipal(identity);
        return principal.IsInRole(WindowsBuiltInRole.Administrator);
    }

    /// <summary>
    /// Redémarre l'application avec élévation
    /// </summary>
    public static void RestartAsAdmin()
    {
        var startInfo = new ProcessStartInfo
        {
            FileName = Environment.ProcessPath!,
            UseShellExecute = true,
            Verb = "runas" // Demande UAC
        };

        try
        {
            Process.Start(startInfo);
            Application.Current.Shutdown();
        }
        catch (Win32Exception)
        {
            // Utilisateur a refusé l'élévation
            MessageBox.Show(
                "Administrator privileges are required for this operation.",
                "Insufficient Privileges",
                MessageBoxButton.OK,
                MessageBoxImage.Warning
            );
        }
    }
}
```

### Manifeste de l'Application

```xml
<!-- app.manifest -->
<?xml version="1.0" encoding="utf-8"?>
<assembly manifestVersion="1.0" xmlns="urn:schemas-microsoft-com:asm.v1">
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v3">
    <security>
      <requestedPrivileges xmlns="urn:schemas-microsoft-com:asm.v3">
        <!-- Demande élévation au démarrage -->
        <requestedExecutionLevel level="requireAdministrator" uiAccess="false" />
        
        <!-- OU élévation à la demande -->
        <!-- <requestedExecutionLevel level="asInvoker" uiAccess="false" /> -->
      </requestedPrivileges>
    </security>
  </trustInfo>
</assembly>
```

---

## Conclusion

L'interface C# d'OpenWizz combine :
- ✅ **Modernité** : .NET 10, LibraryImport, async/await
- ✅ **Performance** : Interop optimisé, callbacks asynchrones, throttling
- ✅ **UX** : WPF moderne, progression en temps réel, thèmes
- ✅ **Maintenabilité** : DI, services, séparation des préoccupations

L'application offre une expérience utilisateur fluide tout en exploitant la puissance du cœur C++ natif.

---

**Documents liés** :
- [Architecture Globale](Architecture.md)
- [Détails Techniques C++ Core](Core_Cpp.md)
