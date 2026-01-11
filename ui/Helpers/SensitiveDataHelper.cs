// ============================================================================
// SensitiveDataHelper.cs
// Helper class for handling sensitive data during export operations
// Implements encryption for password-protected exports and redaction for unprotected exports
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

using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Xml.Linq;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Handles sensitive data during export operations.
    /// Scenario A: If export password is set, encrypts sensitive fields with AES.
    /// Scenario B: If no password, redacts sensitive fields to prevent plain-text leaks.
    /// </summary>
    public static class SensitiveDataHelper
    {
        // Redaction placeholder text
        public const string REDACTED_TEXT = "--REDACTED--";
        public const string ENCRYPTED_ATTRIBUTE = "Encrypted";
        
        /// <summary>
        /// List of XML element/field names that contain sensitive data and should be protected.
        /// </summary>
        public static readonly HashSet<string> SensitiveFieldNames = new(StringComparer.OrdinalIgnoreCase)
        {
            // WiFi credentials
            "WifiPassword",
            "WifiKey",
            "KeyMaterial",
            "keyMaterial",
            "PreSharedKey",
            "NetworkKey",
            "PassPhrase",
            
            // Browser credentials
            "Password",
            "BrowserPassword",
            "SavedPassword",
            "CredentialPassword",
            
            // Authentication tokens
            "AuthToken",
            "AccessToken",
            "RefreshToken",
            "ApiKey",
            "SecretKey",
            "PrivateKey",
            "SessionToken",
            "BearerToken",
            
            // User credentials
            "UserPassword",
            "AccountPassword",
            "LoginPassword",
            "EncryptedPassword",
            
            // Other sensitive data
            "Secret",
            "Credential",
            "PIN",
            "SecurityCode",
            "LicenseKey",
            "ProductKey",
            "ActivationKey"
        };
        
        /// <summary>
        /// Checks if a field name is considered sensitive.
        /// </summary>
        public static bool IsSensitiveField(string fieldName)
        {
            if (string.IsNullOrEmpty(fieldName))
                return false;
                
            // Check exact match
            if (SensitiveFieldNames.Contains(fieldName))
                return true;
                
            // Check if field name contains sensitive keywords (case-insensitive)
            var lowerName = fieldName.ToLowerInvariant();
            return lowerName.Contains("password") ||
                   lowerName.Contains("secret") ||
                   lowerName.Contains("token") ||
                   lowerName.Contains("credential") ||
                   lowerName.Contains("apikey") ||
                   lowerName.Contains("authkey");
        }
        
        /// <summary>
        /// Processes sensitive data based on whether a password is provided.
        /// </summary>
        /// <param name="value">The sensitive value to process</param>
        /// <param name="password">Export password (null/empty = redact, otherwise encrypt)</param>
        /// <param name="wasEncrypted">Output: true if the value was encrypted</param>
        /// <returns>Processed value (encrypted or redacted)</returns>
        public static string ProcessSensitiveValue(string value, string? password, out bool wasEncrypted)
        {
            if (string.IsNullOrEmpty(value))
            {
                wasEncrypted = false;
                return value;
            }
            
            // Scenario A: Password provided - encrypt the value
            if (!string.IsNullOrEmpty(password))
            {
                wasEncrypted = true;
                return EncryptWithAes(value, password);
            }
            
            // Scenario B: No password - redact the value
            wasEncrypted = false;
            return REDACTED_TEXT;
        }
        
        /// <summary>
        /// Decrypts a value that was encrypted during export.
        /// </summary>
        /// <param name="encryptedValue">Base64-encoded encrypted value</param>
        /// <param name="password">The password used during export</param>
        /// <returns>Decrypted value, or null if decryption fails</returns>
        public static string? DecryptSensitiveValue(string encryptedValue, string password)
        {
            if (string.IsNullOrEmpty(encryptedValue) || string.IsNullOrEmpty(password))
                return null;
                
            try
            {
                return DecryptWithAes(encryptedValue, password);
            }
            catch
            {
                return null;
            }
        }
        
        /// <summary>
        /// Processes an XML document, encrypting or redacting all sensitive fields.
        /// </summary>
        /// <param name="xmlContent">Original XML content</param>
        /// <param name="password">Export password (null/empty = redact, otherwise encrypt)</param>
        /// <returns>Processed XML content with sensitive data protected</returns>
        public static string ProcessXmlDocument(string xmlContent, string? password)
        {
            try
            {
                var doc = XDocument.Parse(xmlContent);
                ProcessXmlElement(doc.Root, password);
                return doc.ToString();
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SensitiveDataHelper] Error processing XML: {ex.Message}");
                return xmlContent;
            }
        }
        
        /// <summary>
        /// Recursively processes XML elements for sensitive data.
        /// </summary>
        private static void ProcessXmlElement(XElement? element, string? password)
        {
            if (element == null)
                return;
                
            // Check if this element contains sensitive data
            if (IsSensitiveField(element.Name.LocalName))
            {
                var originalValue = element.Value;
                if (!string.IsNullOrEmpty(originalValue) && originalValue != REDACTED_TEXT)
                {
                    var processed = ProcessSensitiveValue(originalValue, password, out bool wasEncrypted);
                    element.Value = processed;
                    
                    if (wasEncrypted)
                    {
                        element.SetAttributeValue(ENCRYPTED_ATTRIBUTE, "true");
                    }
                    else
                    {
                        element.SetAttributeValue(ENCRYPTED_ATTRIBUTE, null);
                    }
                }
            }
            
            // Process child elements
            foreach (var child in element.Elements())
            {
                ProcessXmlElement(child, password);
            }
        }
        
        /// <summary>
        /// Restores sensitive data in an XML document (decrypts if password provided).
        /// </summary>
        /// <param name="xmlContent">XML content with encrypted/redacted data</param>
        /// <param name="password">The password used during export</param>
        /// <returns>XML content with decrypted data (redacted fields remain redacted)</returns>
        public static string RestoreXmlDocument(string xmlContent, string password)
        {
            if (string.IsNullOrEmpty(password))
                return xmlContent;

            try
            {
                var doc = XDocument.Parse(xmlContent);
                RestoreXmlElement(doc.Root, password);
                return doc.ToString();
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"[SensitiveDataHelper] Error restoring XML: {ex.Message}");
                return xmlContent;
            }
        }
        
        /// <summary>
        /// Recursively restores encrypted XML elements.
        /// </summary>
        private static void RestoreXmlElement(XElement? element, string password)
        {
            if (element == null)
                return;

            // Check if this element is encrypted
            var encryptedAttr = element.Attribute(ENCRYPTED_ATTRIBUTE);
            if (encryptedAttr != null && encryptedAttr.Value == "true")
            {
                var decrypted = DecryptSensitiveValue(element.Value, password);
                if (decrypted != null)
                {
                    element.Value = decrypted;
                    encryptedAttr.Remove();
                }
            }

            // Process child elements recursively
            foreach (var child in element.Elements())
            {
                RestoreXmlElement(child, password);
            }
        }
        
        #region AES Encryption Implementation
        
        private const int SALT_SIZE = 16;  // 128 bits
        private const int KEY_SIZE = 32;   // 256 bits
        private const int IV_SIZE = 16;    // 128 bits
        private const int ITERATIONS = 100000; // PBKDF2 iterations
        
        /// <summary>
        /// Encrypts a string using AES-256-CBC with PBKDF2 key derivation.
        /// </summary>
        private static string EncryptWithAes(string plainText, string password)
        {
            // Generate random salt
            var salt = new byte[SALT_SIZE];
            RandomNumberGenerator.Fill(salt);
            
            // Derive key from password using PBKDF2 (modern static method)
            var key = Rfc2898DeriveBytes.Pbkdf2(
                password,
                salt,
                ITERATIONS,
                HashAlgorithmName.SHA256,
                KEY_SIZE);
            
            using var aes = Aes.Create();
            aes.Key = key;
            aes.GenerateIV();
            aes.Mode = CipherMode.CBC;
            aes.Padding = PaddingMode.PKCS7;
            
            using var encryptor = aes.CreateEncryptor();
            var plainBytes = Encoding.UTF8.GetBytes(plainText);
            var encryptedBytes = encryptor.TransformFinalBlock(plainBytes, 0, plainBytes.Length);
            
            // Combine: Salt (16) + IV (16) + EncryptedData
            var result = new byte[SALT_SIZE + IV_SIZE + encryptedBytes.Length];
            Buffer.BlockCopy(salt, 0, result, 0, SALT_SIZE);
            Buffer.BlockCopy(aes.IV, 0, result, SALT_SIZE, IV_SIZE);
            Buffer.BlockCopy(encryptedBytes, 0, result, SALT_SIZE + IV_SIZE, encryptedBytes.Length);
            
            return Convert.ToBase64String(result);
        }
        
        /// <summary>
        /// Decrypts a string that was encrypted with EncryptWithAes.
        /// </summary>
        private static string DecryptWithAes(string encryptedBase64, string password)
        {
            var encryptedBytes = Convert.FromBase64String(encryptedBase64);
            
            if (encryptedBytes.Length < SALT_SIZE + IV_SIZE + 1)
                throw new ArgumentException("Invalid encrypted data");
            
            // Extract salt, IV, and encrypted data
            var salt = new byte[SALT_SIZE];
            var iv = new byte[IV_SIZE];
            var cipherText = new byte[encryptedBytes.Length - SALT_SIZE - IV_SIZE];
            
            Buffer.BlockCopy(encryptedBytes, 0, salt, 0, SALT_SIZE);
            Buffer.BlockCopy(encryptedBytes, SALT_SIZE, iv, 0, IV_SIZE);
            Buffer.BlockCopy(encryptedBytes, SALT_SIZE + IV_SIZE, cipherText, 0, cipherText.Length);
            
            // Derive key from password using PBKDF2 (modern static method)
            var key = Rfc2898DeriveBytes.Pbkdf2(
                password,
                salt,
                ITERATIONS,
                HashAlgorithmName.SHA256,
                KEY_SIZE);
            
            using var aes = Aes.Create();
            aes.Key = key;
            aes.IV = iv;
            aes.Mode = CipherMode.CBC;
            aes.Padding = PaddingMode.PKCS7;
            
            using var decryptor = aes.CreateDecryptor();
            var plainBytes = decryptor.TransformFinalBlock(cipherText, 0, cipherText.Length);
            
            return Encoding.UTF8.GetString(plainBytes);
        }
        
        #endregion
        
        #region WiFi-Specific Helpers
        
        /// <summary>
        /// Processes a WiFi XML profile file for export.
        /// </summary>
        /// <param name="wifiXmlPath">Path to WiFi XML profile</param>
        /// <param name="password">Export password (null/empty = redact)</param>
        /// <returns>Processed XML content</returns>
        public static string ProcessWifiProfile(string wifiXmlPath, string? password)
        {
            if (!File.Exists(wifiXmlPath))
                return string.Empty;
                
            var content = File.ReadAllText(wifiXmlPath, Encoding.UTF8);
            return ProcessXmlDocument(content, password);
        }
        
        /// <summary>
        /// Saves a processed WiFi profile to the export destination.
        /// </summary>
        /// <param name="wifiXmlPath">Original WiFi XML path</param>
        /// <param name="destinationPath">Where to save the processed file</param>
        /// <param name="password">Export password</param>
        public static void ExportWifiProfileSecurely(string wifiXmlPath, string destinationPath, string? password)
        {
            var processedContent = ProcessWifiProfile(wifiXmlPath, password);
            if (!string.IsNullOrEmpty(processedContent))
            {
                File.WriteAllText(destinationPath, processedContent, Encoding.UTF8);
            }
        }
        
        #endregion
        
        #region Validation Helpers
        
        /// <summary>
        /// Validates export password strength.
        /// </summary>
        /// <param name="password">Password to validate</param>
        /// <returns>True if password meets minimum requirements</returns>
        public static bool IsPasswordStrong(string password)
        {
            if (string.IsNullOrEmpty(password))
                return false;
                
            // Minimum requirements:
            // - At least 8 characters
            // - Contains at least one letter and one number
            if (password.Length < 8)
                return false;
                
            bool hasLetter = false;
            bool hasDigit = false;
            
            foreach (var c in password)
            {
                if (char.IsLetter(c)) hasLetter = true;
                if (char.IsDigit(c)) hasDigit = true;
            }
            
            return hasLetter && hasDigit;
        }
        
        /// <summary>
        /// Gets a warning message about data security for the UI.
        /// </summary>
        /// <param name="hasPassword">Whether user has set an export password</param>
        /// <returns>Localized warning message</returns>
        public static string GetSecurityWarningMessage(bool hasPassword)
        {
            if (hasPassword)
            {
                return "Sensitive data (WiFi passwords, tokens) will be encrypted in the export.";
            }
            else
            {
                return "? WARNING: Without a password, sensitive data will be REDACTED for security. " +
                       "WiFi passwords and credentials will NOT be included in the export.";
            }
        }
        
        #endregion
    }
}
