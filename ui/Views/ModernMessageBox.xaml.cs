// ============================================================================
// ModernMessageBox.xaml.cs
// A modern, theme-aware modal dialog to replace the standard MessageBox
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using OpenWizz.UI.Resources;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Modern message box dialog types
    /// </summary>
    public enum ModernMessageBoxType
    {
        Information,
        Question,
        Warning,
        Error,
        Success
    }

    /// <summary>
    /// Modern message box button configurations
    /// </summary>
    public enum ModernMessageBoxButtons
    {
        OK,
        OKCancel,
        YesNo,
        YesNoCancel
    }

    /// <summary>
    /// Result from the modern message box
    /// </summary>
    public enum ModernMessageBoxResult
    {
        None,
        OK,
        Cancel,
        Yes,
        No
    }

    /// <summary>
    /// A modern, theme-aware modal dialog to replace the standard MessageBox.
    /// Supports dark mode, rounded corners, and localization.
    /// </summary>
    public partial class ModernMessageBox : Window
    {
        private ModernMessageBoxResult _result = ModernMessageBoxResult.None;

        // Icon paths (Material Design style)
        private const string InfoIcon = "M12,2A10,10 0 0,1 22,12A10,10 0 0,1 12,22A10,10 0 0,1 2,12A10,10 0 0,1 12,2M13,17V11H11V17H13M13,9V7H11V9H13Z";
        private const string QuestionIcon = "M12,2A10,10 0 0,1 22,12A10,10 0 0,1 12,22A10,10 0 0,1 2,12A10,10 0 0,1 12,2M12,17A1,1 0 0,0 13,16A1,1 0 0,0 12,15A1,1 0 0,0 11,16A1,1 0 0,0 12,17M12,6A4,4 0 0,0 8,10H10A2,2 0 0,1 12,8A2,2 0 0,1 14,10C14,10.88 13.64,11.55 12.92,12.05C12.18,12.56 11.5,13.26 11.5,14.5V15H13.5V14.5C13.5,13.94 13.86,13.55 14.58,13.05C15.32,12.54 16,11.77 16,10A4,4 0 0,0 12,6Z";
        private const string WarningIcon = "M13,14H11V10H13M13,18H11V16H13M1,21H23L12,2L1,21Z";
        private const string ErrorIcon = "M12,2A10,10 0 0,1 22,12A10,10 0 0,1 12,22A10,10 0 0,1 2,12A10,10 0 0,1 12,2M12,4A8,8 0 0,0 4,12A8,8 0 0,0 12,20A8,8 0 0,0 20,12A8,8 0 0,0 12,4M12,10.5A1.5,1.5 0 0,1 13.5,12A1.5,1.5 0 0,1 12,13.5A1.5,1.5 0 0,1 10.5,12A1.5,1.5 0 0,1 12,10.5M7.5,7.5L10.5,10.5M16.5,7.5L13.5,10.5M16.5,16.5L13.5,13.5M7.5,16.5L10.5,13.5";
        private const string SuccessIcon = "M12,2A10,10 0 0,1 22,12A10,10 0 0,1 12,22A10,10 0 0,1 2,12A10,10 0 0,1 12,2M12,4A8,8 0 0,0 4,12A8,8 0 0,0 12,20A8,8 0 0,0 20,12A8,8 0 0,0 12,4M11,16.5L6.5,12L7.91,10.59L11,13.67L16.59,8.09L18,9.5L11,16.5Z";

        public ModernMessageBox()
        {
            InitializeComponent();
            
            // Apply theme to window
            WindowThemeHelper.ApplyTheme(this);
            
            // Subscribe to theme changes
            ThemeService.Instance.ThemeChanged += OnThemeChanged;
            
            Unloaded += (s, e) => ThemeService.Instance.ThemeChanged -= OnThemeChanged;
        }

        private void OnThemeChanged(object? sender, AppTheme theme)
        {
            WindowThemeHelper.ApplyTheme(this);
        }

        /// <summary>
        /// Gets the result of the message box
        /// </summary>
        public ModernMessageBoxResult Result => _result;

        #region Static Show Methods

        /// <summary>
        /// Shows a simple message box with OK button
        /// </summary>
        public static ModernMessageBoxResult Show(string message, string title = "OpenWizz")
        {
            return Show(message, title, ModernMessageBoxType.Information, ModernMessageBoxButtons.OK);
        }

        /// <summary>
        /// Shows a message box with specified type and buttons
        /// </summary>
        public static ModernMessageBoxResult Show(
            string message,
            string title,
            ModernMessageBoxType type,
            ModernMessageBoxButtons buttons)
        {
            return Show(message, title, type, buttons, null);
        }

        /// <summary>
        /// Shows a message box with specified type, buttons, and owner
        /// </summary>
        public static ModernMessageBoxResult Show(
            string message,
            string title,
            ModernMessageBoxType type,
            ModernMessageBoxButtons buttons,
            Window? owner)
        {
            var loc = LocalizationManager.Instance;
            
            string? btn1Text = null, btn2Text = null, btn3Text = null;
            
            switch (buttons)
            {
                case ModernMessageBoxButtons.OK:
                    btn1Text = loc["Shared.Common_OK"];
                    break;
                case ModernMessageBoxButtons.OKCancel:
                    btn1Text = loc["Shared.Common_OK"];
                    btn2Text = loc["Shared.Common_Cancel"];
                    break;
                case ModernMessageBoxButtons.YesNo:
                    btn1Text = loc["Shared.Common_Yes"];
                    btn2Text = loc["Shared.Common_No"];
                    break;
                case ModernMessageBoxButtons.YesNoCancel:
                    btn1Text = loc["Shared.Common_Yes"];
                    btn2Text = loc["Shared.Common_No"];
                    btn3Text = loc["Shared.Common_Cancel"];
                    break;
            }


            return ShowCustom(message, title, type, buttons, btn1Text!, btn2Text, btn3Text, owner);
        }

        /// <summary>
        /// Shows a message box with custom button texts (for localization)
        /// </summary>
        public static ModernMessageBoxResult ShowCustom(
            string message,
            string title,
            ModernMessageBoxType type,
            ModernMessageBoxButtons buttons,
            string button1Text,
            string? button2Text = null,
            string? button3Text = null,
            Window? owner = null)
        {
            var dialog = new ModernMessageBox();
            dialog.Configure(message, title, type, buttons, button1Text, button2Text, button3Text);

            // Always set Topmost to ensure dialog appears above the application
            dialog.Topmost = true;
            
            // Always reset position - don't remember last position
            dialog.WindowStartupLocation = WindowStartupLocation.Manual;

            // Set owner
            if (owner != null)
            {
                dialog.Owner = owner;
                dialog.WindowStartupLocation = WindowStartupLocation.CenterOwner;
            }
            else if (Application.Current?.MainWindow != null)
            {
                // Use MainWindow as owner for proper dialog behavior
                dialog.Owner = Application.Current.MainWindow;
                dialog.WindowStartupLocation = WindowStartupLocation.CenterOwner;
            }
            else if (Application.Current?.Windows != null)
            {
                // Try to find the active window as fallback
                foreach (Window window in Application.Current.Windows)
                {
                    if (window.IsActive && window != dialog)
                    {
                        dialog.Owner = window;
                        dialog.WindowStartupLocation = WindowStartupLocation.CenterOwner;
                        break;
                    }
                }
                
                // If no owner found, center on screen
                if (dialog.Owner == null)
                {
                    dialog.WindowStartupLocation = WindowStartupLocation.CenterScreen;
                }
            }
            else
            {
                dialog.WindowStartupLocation = WindowStartupLocation.CenterScreen;
            }
            
            // After Topmost shows the dialog, disable it so it doesn't stay on top forever
            dialog.Activated += (s, e) => { dialog.Topmost = false; };

            dialog.ShowDialog();
            return dialog.Result;
        }

        /// <summary>
        /// Simple yes/no question helper
        /// </summary>
        public static bool Ask(string message, string title = "Question")
        {
            var result = Show(message, title, ModernMessageBoxType.Question, ModernMessageBoxButtons.YesNo);
            return result == ModernMessageBoxResult.Yes;
        }

        /// <summary>
        /// Simple yes/no question with custom button texts
        /// </summary>
        public static bool Ask(string message, string title, string yesText, string noText)
        {
            var result = ShowCustom(message, title, ModernMessageBoxType.Question, 
                ModernMessageBoxButtons.YesNo, yesText, noText);
            return result == ModernMessageBoxResult.Yes;
        }

        /// <summary>
        /// Shows an information message
        /// </summary>
        public static void ShowInfo(string message, string title = "Information")
        {
            Show(message, title, ModernMessageBoxType.Information, ModernMessageBoxButtons.OK);
        }

        /// <summary>
        /// Shows an error message
        /// </summary>
        public static void ShowError(string message, string title = "Error")
        {
            Show(message, title, ModernMessageBoxType.Error, ModernMessageBoxButtons.OK);
        }

        /// <summary>
        /// Shows a warning message
        /// </summary>
        public static void ShowWarning(string message, string title = "Warning")
        {
            Show(message, title, ModernMessageBoxType.Warning, ModernMessageBoxButtons.OK);
        }

        /// <summary>
        /// Shows a success message
        /// </summary>
        public static void ShowSuccess(string message, string title = "Success")
        {
            Show(message, title, ModernMessageBoxType.Success, ModernMessageBoxButtons.OK);
        }

        #endregion

        #region Configuration

        private void Configure(
            string message,
            string title,
            ModernMessageBoxType type,
            ModernMessageBoxButtons buttons,
            string button1Text,
            string? button2Text,
            string? button3Text)
        {
            TitleText.Text = title;
            MessageText.Text = message;

            // Configure icon based on type
            ConfigureIcon(type);

            // Configure buttons
            ConfigureButtons(buttons, button1Text, button2Text, button3Text);
        }

        private void ConfigureIcon(ModernMessageBoxType type)
        {
            string iconData;
            Brush iconColor;
            Brush backgroundBrush;

            switch (type)
            {
                case ModernMessageBoxType.Question:
                    iconData = QuestionIcon;
                    iconColor = (Brush)FindResource("PrimaryBrush");
                    backgroundBrush = (Brush)FindResource("PrimaryLightBrush");
                    break;
                case ModernMessageBoxType.Warning:
                    iconData = WarningIcon;
                    iconColor = (Brush)FindResource("WarningBrush");
                    backgroundBrush = (Brush)FindResource("WarningLightBrush");
                    break;
                case ModernMessageBoxType.Error:
                    iconData = ErrorIcon;
                    iconColor = (Brush)FindResource("DangerBrush");
                    backgroundBrush = (Brush)FindResource("DangerLightBrush");
                    break;
                case ModernMessageBoxType.Success:
                    iconData = SuccessIcon;
                    iconColor = (Brush)FindResource("SuccessBrush");
                    backgroundBrush = (Brush)FindResource("SuccessLightBrush");
                    break;
                case ModernMessageBoxType.Information:
                default:
                    iconData = InfoIcon;
                    iconColor = (Brush)FindResource("PrimaryBrush");
                    backgroundBrush = (Brush)FindResource("PrimaryLightBrush");
                    break;
            }

            IconPath.Data = Geometry.Parse(iconData);
            IconPath.Fill = iconColor;
            IconBorder.Background = backgroundBrush;
        }

        private void ConfigureButtons(
            ModernMessageBoxButtons buttons,
            string button1Text,
            string? button2Text,
            string? button3Text)
        {
            Button1.Content = button1Text;
            Button1.Visibility = Visibility.Visible;

            if (!string.IsNullOrEmpty(button2Text))
            {
                Button2.Content = button2Text;
                Button2.Visibility = Visibility.Visible;
            }
            else
            {
                Button2.Visibility = Visibility.Collapsed;
            }

            if (!string.IsNullOrEmpty(button3Text))
            {
                Button3.Content = button3Text;
                Button3.Visibility = Visibility.Visible;
            }
            else
            {
                Button3.Visibility = Visibility.Collapsed;
            }

            // Show close button for non-critical dialogs
            CloseButton.Visibility = buttons == ModernMessageBoxButtons.OK 
                ? Visibility.Visible 
                : Visibility.Collapsed;

            // Store button configuration for result mapping
            Button1.Tag = buttons;
            Button2.Tag = buttons;
            Button3.Tag = buttons;
        }

        #endregion

        #region Event Handlers

        private void Header_MouseLeftButtonDown(object sender, MouseButtonEventArgs e)
        {
            if (e.LeftButton == MouseButtonState.Pressed)
            {
                DragMove();
            }
        }

        private void CloseButton_Click(object sender, RoutedEventArgs e)
        {
            _result = ModernMessageBoxResult.Cancel;
            Close();
        }

        private void Button1_Click(object sender, RoutedEventArgs e)
        {
            var buttons = (ModernMessageBoxButtons)Button1.Tag;
            _result = buttons switch
            {
                ModernMessageBoxButtons.YesNo or ModernMessageBoxButtons.YesNoCancel => ModernMessageBoxResult.Yes,
                _ => ModernMessageBoxResult.OK
            };
            Close();
        }

        private void Button2_Click(object sender, RoutedEventArgs e)
        {
            var buttons = (ModernMessageBoxButtons)Button2.Tag;
            _result = buttons switch
            {
                ModernMessageBoxButtons.YesNo or ModernMessageBoxButtons.YesNoCancel => ModernMessageBoxResult.No,
                _ => ModernMessageBoxResult.Cancel
            };
            Close();
        }

        private void Button3_Click(object sender, RoutedEventArgs e)
        {
            // Uses same logic as CloseButton_Click - returns Cancel result
            CloseButton_Click(sender, e);
        }

        #endregion
    }
}
