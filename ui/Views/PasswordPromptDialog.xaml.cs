// ============================================================================
// PasswordPromptDialog.xaml.cs
// Dialog for prompting encryption password during export operation
// Password exists only in memory during the wizard session
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Security;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using OpenWizz.UI.Services;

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
            if (Password == null || Password.Length == 0)
                return string.Empty;
            
            IntPtr ptr = IntPtr.Zero;
            try
            {
                ptr = System.Runtime.InteropServices.Marshal.SecureStringToBSTR(Password);
                return System.Runtime.InteropServices.Marshal.PtrToStringBSTR(ptr);
            }
            finally
            {
                if (ptr != IntPtr.Zero)
                    System.Runtime.InteropServices.Marshal.ZeroFreeBSTR(ptr);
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
            
            if (owner != null)
            {
                dialog.Owner = owner;
            }
            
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
                        L("Message.Validation"),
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
                        L("Message.Validation"),
                        MessageBoxButton.OK,
                        MessageBoxImage.Warning,
                        this);
                    PasswordBox?.Focus();
                    return;
                }
                
                if (password != confirmPassword)
                {
                    ThemedMessageBoxWindow.Show(
                        L("Settings.PasswordsNoMatch"),
                        L("Message.Validation"),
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
        
        private static string L(string key) => LocalizationService.Instance.GetString(key);
    }
}
