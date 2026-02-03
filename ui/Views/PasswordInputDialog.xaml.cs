// ============================================================================
// PasswordInputDialog.xaml.cs
// Dialog for entering password for encrypted archives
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

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Dialog for entering password for encrypted archives
    /// </summary>
    public partial class PasswordInputDialog : Window
    {
        /// <summary>
        /// Gets the entered password
        /// </summary>
        public string Password { get; private set; } = string.Empty;
        
        /// <summary>
        /// Gets whether the user cancelled the dialog
        /// </summary>
        public bool IsCancelled { get; private set; } = true;

        public PasswordInputDialog(string archiveName)
        {
            InitializeComponent();
            
            // Apply theme
            WindowThemeHelper.ApplyTheme(this);
            
            // Set archive name
            ArchiveNameText.Text = System.IO.Path.GetFileName(archiveName);
            
            // Focus password input
            Loaded += (s, e) => PasswordInput.Focus();
        }

        private void OKButton_Click(object sender, RoutedEventArgs e)
        {
            if (string.IsNullOrEmpty(PasswordInput.Password))
            {
                ErrorText.Text = "Please enter a password";
                ErrorText.Visibility = Visibility.Visible;
                return;
            }
            
            Password = PasswordInput.Password;
            IsCancelled = false;
            DialogResult = true;
            Close();
        }

        private void CancelButton_Click(object sender, RoutedEventArgs e)
        {
            IsCancelled = true;
            DialogResult = false;
            Close();
        }

        private void PasswordInput_KeyDown(object sender, KeyEventArgs e)
        {
            // Hide error when user starts typing
            ErrorText.Visibility = Visibility.Collapsed;
            
            if (e.Key == Key.Enter)
            {
                OKButton_Click(sender, e);
            }
            else if (e.Key == Key.Escape)
            {
                CancelButton_Click(sender, e);
            }
        }

        private void ShowPassword_MouseDown(object sender, MouseButtonEventArgs e)
        {
            // Show password icon change (eye open)
            ShowPasswordIcon.Text = "\uE7B6"; // Eye with slash (hidden state icon when password is shown)
        }

        private void ShowPassword_MouseUp(object sender, MouseButtonEventArgs e)
        {
            // Revert password icon (eye closed)
            ShowPasswordIcon.Text = "\uE7B3"; // Eye icon
        }

        /// <summary>
        /// Show the dialog and return password
        /// </summary>
        public static (string Password, bool Cancelled) Show(Window owner, string archiveName)
        {
            var dialog = new PasswordInputDialog(archiveName);
            
            // Always set Topmost to ensure dialog appears above the application
            dialog.Topmost = true;
            
            // Set owner and position
            if (owner != null)
            {
                dialog.Owner = owner;
                dialog.WindowStartupLocation = WindowStartupLocation.CenterOwner;
            }
            else if (Application.Current?.MainWindow != null)
            {
                dialog.Owner = Application.Current.MainWindow;
                dialog.WindowStartupLocation = WindowStartupLocation.CenterOwner;
            }
            else
            {
                dialog.WindowStartupLocation = WindowStartupLocation.CenterScreen;
            }
            
            // After Topmost shows the dialog, disable it so it doesn't stay on top forever
            dialog.Activated += (s, e) => { dialog.Topmost = false; };
            
            dialog.ShowDialog();
            
            return (dialog.Password, dialog.IsCancelled);
        }
    }
}
