/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System.Security;
using System.Runtime.InteropServices;
using OpenWizz.UI.Resources;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Result from PasswordPromptDialog
    /// </summary>
    public class EncryptionDialogResult
    {
        /// <summary>
        /// Whether user chose to encrypt the archive
        /// </summary>
        public bool EnableEncryption { get; set; }
        
        /// <summary>
        /// The password (only valid if EnableEncryption is true)
        /// Will be cleared after use for security
        /// </summary>
        public SecureString? Password { get; set; }
        
        /// <summary>
        /// Whether user cancelled the dialog
        /// </summary>
        public bool Cancelled { get; set; }
        
        /// <summary>
        /// Get password as plain string (for passing to native code)
        /// SECURITY: Clear this from memory after use!
        /// </summary>
        public string GetPasswordString()
        {
            if (Password is null || Password.Length == 0)
                return string.Empty;
            
            IntPtr ptr = IntPtr.Zero;
            try
            {
                ptr = Marshal.SecureStringToBSTR(Password);
                return Marshal.PtrToStringBSTR(ptr);
            }
            finally
            {
                if (ptr != IntPtr.Zero)
                    Marshal.ZeroFreeBSTR(ptr);
            }
        }
        
        /// <summary>
        /// Clear password from memory
        /// </summary>
        public void ClearPassword()
        {
            Password?.Dispose();
            Password = null;
        }
    }
    
    public partial class PasswordPromptDialog : Window
    {
        private SecureString _password = new();
        private SecureString _confirmPassword = new();
        
        public EncryptionDialogResult Result { get; private set; } = new() { Cancelled = true };
        
        public PasswordPromptDialog()
        {
            InitializeComponent();
            UpdatePasswordVisibility();
        }
        
        /// <summary>
        /// Show the dialog and get result
        /// </summary>
        public static EncryptionDialogResult ShowDialog(Window? owner)
        {
            var dialog = new PasswordPromptDialog();
            
            // Always set Topmost to ensure dialog appears above the application
            dialog.Topmost = true;
            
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
            return dialog.Result;
        }
        
        private void EnableEncryptionCheck_Changed(object sender, RoutedEventArgs e)
        {
            UpdatePasswordVisibility();
        }
        
        private void UpdatePasswordVisibility()
        {
            bool enableEncryption = EnableEncryptionCheck?.IsChecked ?? false;
            
            if (PasswordPanel != null)
            {
                PasswordPanel.Visibility = enableEncryption ? Visibility.Visible : Visibility.Collapsed;
            }
            
            if (NoEncryptionInfo != null)
            {
                NoEncryptionInfo.Visibility = enableEncryption ? Visibility.Collapsed : Visibility.Visible;
            }
            
            // Clear passwords when unchecking encryption
            if (!enableEncryption)
            {
                PasswordBox?.Clear();
                ConfirmPasswordBox?.Clear();
                _password.Clear();
                _confirmPassword.Clear();
                
                if (PasswordMatchText != null)
                {
                    PasswordMatchText.Visibility = Visibility.Collapsed;
                }
            }
        }
        
        private void PasswordBox_PasswordChanged(object sender, RoutedEventArgs e)
        {
            // Store password securely
            _password.Clear();
            foreach (char c in PasswordBox.Password)
            {
                _password.AppendChar(c);
            }
            
            ValidatePasswords();
        }
        
        private void ConfirmPasswordBox_PasswordChanged(object sender, RoutedEventArgs e)
        {
            // Store confirm password securely
            _confirmPassword.Clear();
            foreach (char c in ConfirmPasswordBox.Password)
            {
                _confirmPassword.AppendChar(c);
            }
            
            ValidatePasswords();
        }
        
        private void ValidatePasswords()
        {
            if (PasswordMatchText == null) return;
            
            var password = PasswordBox?.Password ?? "";
            var confirmPassword = ConfirmPasswordBox?.Password ?? "";
            
            if (string.IsNullOrEmpty(password) && string.IsNullOrEmpty(confirmPassword))
            {
                PasswordMatchText.Visibility = Visibility.Collapsed;
                return;
            }
            
            if (string.IsNullOrEmpty(confirmPassword))
            {
                PasswordMatchText.Visibility = Visibility.Collapsed;
                return;
            }
            
            if (password == confirmPassword)
            {
                PasswordMatchText.Text = "? " + L("Settings.PasswordsMatch");
                PasswordMatchText.Foreground = new SolidColorBrush(Color.FromRgb(34, 197, 94)); // Green
                PasswordMatchText.Visibility = Visibility.Visible;
            }
            else
            {
                PasswordMatchText.Text = "? " + L("Settings.PasswordsNoMatch");
                PasswordMatchText.Foreground = new SolidColorBrush(Color.FromRgb(239, 68, 68)); // Red
                PasswordMatchText.Visibility = Visibility.Visible;
            }
        }
        
        private void PasswordEye_PreviewMouseDown(object sender, MouseButtonEventArgs e)
        {
            if (PasswordEyeIcon != null)
                PasswordEyeIcon.Text = "\uE7B4"; // Hide icon
        }
        
        private void PasswordEye_PreviewMouseUp(object sender, MouseButtonEventArgs e)
        {
            if (PasswordEyeIcon != null)
                PasswordEyeIcon.Text = "\uE7B3"; // Show icon
        }
        
        private void ConfirmEye_PreviewMouseDown(object sender, MouseButtonEventArgs e)
        {
            if (ConfirmEyeIcon != null)
                ConfirmEyeIcon.Text = "\uE7B4";
        }
        
        private void ConfirmEye_PreviewMouseUp(object sender, MouseButtonEventArgs e)
        {
            if (ConfirmEyeIcon != null)
                ConfirmEyeIcon.Text = "\uE7B3";
        }
        
        private void CancelButton_Click(object sender, RoutedEventArgs e)
        {
            Result = new EncryptionDialogResult { Cancelled = true };
            ClearPasswordsFromMemory();
            DialogResult = false;
            Close();
        }
        
        private void ContinueButton_Click(object sender, RoutedEventArgs e)
        {
            bool enableEncryption = EnableEncryptionCheck?.IsChecked ?? false;
            
            if (enableEncryption)
            {
                // Validate passwords
                var password = PasswordBox?.Password ?? "";
                var confirmPassword = ConfirmPasswordBox?.Password ?? "";
                
                if (string.IsNullOrEmpty(password))
                {
                    ThemedMessageBoxWindow.Show(
                        L("Export.EnterPassword"),
                        L("Shared.Message_Validation"),
                        MessageBoxButton.OK,
                        MessageBoxImage.Warning,
                        this);
                    PasswordBox?.Focus();
                    return;
                }
                
                if (password.Length < 4)
                {
                    ThemedMessageBoxWindow.Show(
                        L("Export.PasswordTooShort"),
                        L("Shared.Message_Validation"),
                        MessageBoxButton.OK,
                        MessageBoxImage.Warning,
                        this);
                    PasswordBox?.Focus();
                    return;
                }
                
                if (password != confirmPassword)
                {
                    ThemedMessageBoxWindow.Show(
                        L("Settings.Settings_PasswordsNoMatch"),
                        L("Shared.Message_Validation"),
                        MessageBoxButton.OK,
                        MessageBoxImage.Warning,
                        this);
                    ConfirmPasswordBox?.Focus();
                    return;
                }
                
                // Create secure result with password
                Result = new EncryptionDialogResult
                {
                    EnableEncryption = true,
                    Password = _password.Copy(),
                    Cancelled = false
                };
            }
            else
            {
                // No encryption
                Result = new EncryptionDialogResult
                {
                    EnableEncryption = false,
                    Password = null,
                    Cancelled = false
                };
            }
            
            // Clear passwords from UI controls
            ClearPasswordsFromMemory();
            
            DialogResult = true;
            Close();
        }
        
        private void ClearPasswordsFromMemory()
        {
            // Clear from PasswordBox controls
            PasswordBox?.Clear();
            ConfirmPasswordBox?.Clear();
            
            // Clear SecureStrings
            _password.Clear();
            _confirmPassword.Clear();
        }
        
        protected override void OnClosed(EventArgs e)
        {
            // Ensure passwords are cleared when dialog closes
            ClearPasswordsFromMemory();
            _password.Dispose();
            _confirmPassword.Dispose();
            
            base.OnClosed(e);
        }
        
        private static string L(string key) => LocalizationManager.Instance[key];
    }
}
