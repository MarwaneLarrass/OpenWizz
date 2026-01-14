// ============================================================================
// ThemedMessageBox.xaml.cs
// Custom themed message box with dark/light theme support and dark title bar
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using System;
using System.Windows;
using System.Windows.Input;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    public partial class ThemedMessageBoxWindow : Window
    {
        public MessageBoxResult Result { get; private set; } = MessageBoxResult.None;
        private ILocalizationService? _loc;

        private ThemedMessageBoxWindow(string message, string title, MessageBoxButton buttons, MessageBoxImage icon)
        {
            try { _loc = LocalizationService.Instance; } catch { }
            
            InitializeComponent();
            
            // Apply current theme
            Background = System.Windows.Media.Brushes.Transparent;
            
            TitleText.Text = title;
            MessageText.Text = message;
            
            // Set icon with proper theming
            switch (icon)
            {
                case MessageBoxImage.Information:
                    IconText.Text = "\uE946"; // Info icon
                    IconText.Foreground = (System.Windows.Media.Brush)FindResource("PrimaryBrush");
                    // Create a new brush with transparency instead of modifying the resource brush
                    var primaryColor = ((System.Windows.Media.SolidColorBrush)FindResource("PrimaryBrush")).Color;
                    IconPanel.Background = new System.Windows.Media.SolidColorBrush(
                        System.Windows.Media.Color.FromArgb(25, primaryColor.R, primaryColor.G, primaryColor.B));
                    break;
                case MessageBoxImage.Question:
                    IconText.Text = "\uE9CE"; // Question icon
                    IconText.Foreground = (System.Windows.Media.Brush)FindResource("PrimaryBrush");
                    break;
                case MessageBoxImage.Warning:
                    IconText.Text = "\uE7BA"; // Warning icon
                    IconText.Foreground = (System.Windows.Media.Brush)FindResource("WarningBrush");
                    break;
                case MessageBoxImage.Error:
                    IconText.Text = "\uEA39"; // Error icon
                    IconText.Foreground = (System.Windows.Media.Brush)FindResource("DangerBrush");
                    break;
                default:
                    IconPanel.Visibility = Visibility.Collapsed;
                    break;
            }
            
            
            // Configure buttons with localized text
            ConfigureButtons(buttons);
        }
        
        // Helper to get localized string with fallback
        private string GetLocString(string key) => _loc?[key] ?? key;
        
        private void ConfigureButtons(MessageBoxButton buttons)
        {
            switch (buttons)
            {
                case MessageBoxButton.OK:
                    OKButton.Visibility = Visibility.Visible;
                    OKButton.Content = GetLocString("Button.OK");
                    YesButton.Visibility = Visibility.Collapsed;
                    NoButton.Visibility = Visibility.Collapsed;
                    CancelButton.Visibility = Visibility.Collapsed;
                    // Hide close button for OK-only dialogs (user must click OK)
                    if (CloseButton != null)
                        CloseButton.Visibility = Visibility.Collapsed;
                    break;
                case MessageBoxButton.OKCancel:
                    OKButton.Visibility = Visibility.Visible;
                    OKButton.Content = GetLocString("Button.OK");
                    YesButton.Visibility = Visibility.Collapsed;
                    NoButton.Visibility = Visibility.Collapsed;
                    CancelButton.Visibility = Visibility.Visible;
                    CancelButton.Content = GetLocString("Button.Cancel");
                    break;
                case MessageBoxButton.YesNo:
                    OKButton.Visibility = Visibility.Collapsed;
                    YesButton.Visibility = Visibility.Visible;
                    YesButton.Content = GetLocString("Button.Yes");
                    NoButton.Visibility = Visibility.Visible;
                    NoButton.Content = GetLocString("Button.No");
                    CancelButton.Visibility = Visibility.Collapsed;
                    // Hide close button for Yes/No dialogs (user must choose)
                    if (CloseButton != null)
                        CloseButton.Visibility = Visibility.Collapsed;
                    break;
                case MessageBoxButton.YesNoCancel:
                    OKButton.Visibility = Visibility.Collapsed;
                    YesButton.Visibility = Visibility.Visible;
                    YesButton.Content = GetLocString("Button.Yes");
                    NoButton.Visibility = Visibility.Visible;
                    NoButton.Content = GetLocString("Button.No");
                    CancelButton.Visibility = Visibility.Visible;
                    CancelButton.Content = GetLocString("Button.Cancel");
                    break;
            }
        }

        private void Window_Loaded(object sender, RoutedEventArgs e)
        {
            // Apply dark mode to title bar if using dark theme
            var themeService = ThemeService.Instance;
            bool isDarkMode = themeService.CurrentTheme == AppTheme.Dark ||
                             (themeService.CurrentTheme == AppTheme.System && WindowThemeHelper.IsSystemDarkMode());
            
            // Note: Since we use custom title bar (WindowStyle=None), 
            // we don't need DwmSetWindowAttribute, but we ensure colors match
        }

        public static MessageBoxResult Show(string message, string title = "OpenWizz", 
            MessageBoxButton buttons = MessageBoxButton.OK, MessageBoxImage icon = MessageBoxImage.None,
            Window? owner = null)
        {
            var dialog = new ThemedMessageBoxWindow(message, title, buttons, icon);
            
            if (owner != null)
            {
                dialog.Owner = owner;
                dialog.WindowStartupLocation = WindowStartupLocation.CenterOwner;
            }
            else if (Application.Current?.Windows != null)
            {
                // Try to find active window
                foreach (Window window in Application.Current.Windows)
                {
                    if (window.IsActive)
                    {
                        dialog.Owner = window;
                        dialog.WindowStartupLocation = WindowStartupLocation.CenterOwner;
                        break;
                    }
                }
                
                if (dialog.Owner == null)
                {
                    dialog.WindowStartupLocation = WindowStartupLocation.CenterScreen;
                }
            }
            else
            {
                dialog.WindowStartupLocation = WindowStartupLocation.CenterScreen;
            }
            
            dialog.ShowDialog();
            return dialog.Result;
        }

        private void TitleBar_MouseLeftButtonDown(object sender, MouseButtonEventArgs e)
        {
            if (e.ClickCount == 1)
            {
                DragMove();
            }
        }

        private void CloseButton_Click(object sender, RoutedEventArgs e)
        {
            Result = MessageBoxResult.Cancel;
            Close();
        }

        private void OKButton_Click(object sender, RoutedEventArgs e)
        {
            Result = MessageBoxResult.OK;
            Close();
        }

        private void YesButton_Click(object sender, RoutedEventArgs e)
        {
            Result = MessageBoxResult.Yes;
            Close();
        }

        private void NoButton_Click(object sender, RoutedEventArgs e)
        {
            Result = MessageBoxResult.No;
            Close();
        }

        private void CancelButton_Click(object sender, RoutedEventArgs e)
        {
            Result = MessageBoxResult.Cancel;
            Close();
        }

        private void Window_KeyDown(object sender, KeyEventArgs e)
        {
            if (e.Key == Key.Escape)
            {
                if (CancelButton.Visibility == Visibility.Visible)
                {
                    Result = MessageBoxResult.Cancel;
                }
                else if (NoButton.Visibility == Visibility.Visible)
                {
                    Result = MessageBoxResult.No;
                }
                else
                {
                    Result = MessageBoxResult.None;
                }
                Close();
            }
            else if (e.Key == Key.Enter)
            {
                if (OKButton.Visibility == Visibility.Visible)
                {
                    Result = MessageBoxResult.OK;
                    Close();
                }
                else if (YesButton.Visibility == Visibility.Visible)
                {
                    Result = MessageBoxResult.Yes;
                    Close();
                }
            }
        }
    }
}
