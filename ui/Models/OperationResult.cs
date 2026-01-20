// ============================================================================
// OperationResult.cs
// Operation result with detailed error information
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

namespace OpenWizz.UI.Models
{
    /// <summary>
    /// Operation result with detailed error information
    /// </summary>
    public class OperationResult
    {
        /// <summary>
        /// Prefix used in the message to indicate a temporary password was set
        /// </summary>
        private const string PasswordSetPrefix = "TEMP_PASSWORD_SET:";
        
        public bool Success { get; init; }
        public string ErrorMessage { get; init; } = string.Empty;
        public int ErrorCode { get; init; }
        
        /// <summary>
        /// Indicates if a temporary password was set during the operation
        /// </summary>
        public bool TemporaryPasswordSet => !string.IsNullOrEmpty(TemporaryPassword);
        
        /// <summary>
        /// The temporary password that was set (if any)
        /// Extracted from ErrorMessage when format is "TEMP_PASSWORD_SET:password"
        /// This only happens when password policy requires a password but none was provided
        /// </summary>
        public string? TemporaryPassword
        {
            get
            {
                if (string.IsNullOrEmpty(ErrorMessage))
                {
                    return null;
                }
                
                if (ErrorMessage.StartsWith(PasswordSetPrefix, StringComparison.Ordinal))
                {
                    return ErrorMessage[PasswordSetPrefix.Length..];
                }
                
                return null;
            }
        }
        
        /// <summary>
        /// Typed error code for easier error handling
        /// </summary>
        public ErrorCode ErrorCodeTyped => (ErrorCode)ErrorCode;
        
        /// <summary>
        /// Check if error is related to file system
        /// </summary>
        public bool IsFileSystemError => ErrorCode >= 11 && ErrorCode <= 20;
        
        /// <summary>
        /// Check if error is related to permissions
        /// </summary>
        public bool IsPermissionError => ErrorCode >= 41 && ErrorCode <= 50 || ErrorCode == 4 || ErrorCode == 12 || ErrorCode == 31;
        
        /// <summary>
        /// Check if error is related to archive operations
        /// </summary>
        public bool IsArchiveError => ErrorCode >= 21 && ErrorCode <= 30;
        
        /// <summary>
        /// Check if error is related to registry operations
        /// </summary>
        public bool IsRegistryError => ErrorCode >= 31 && ErrorCode <= 40;
        
        /// <summary>
        /// Get user-friendly error message with context
        /// </summary>
        public string GetUserFriendlyMessage()
        {
            if (Success)
                return "Operation completed successfully";
            
            return ErrorCodeTyped switch
            {
                Models.ErrorCode.PROFILE_NOT_FOUND => "Profile not found. Please verify the username is correct.",
                Models.ErrorCode.PROFILE_IN_USE => "Profile is currently in use. Please log out the user and try again.",
                Models.ErrorCode.PROFILE_ACCESS_DENIED => "Access denied to profile. Please run as Administrator.",
                Models.ErrorCode.FILE_NOT_FOUND => "File not found: " + ErrorMessage,
                Models.ErrorCode.FILE_ACCESS_DENIED => "Access denied to file. Please check permissions.",
                Models.ErrorCode.INSUFFICIENT_DISK_SPACE => "Insufficient disk space. Please free up space and try again.",
                Models.ErrorCode.ARCHIVE_CORRUPTED => "Archive file is corrupted. Please try a different backup.",
                Models.ErrorCode.REGISTRY_ACCESS_DENIED => "Access denied to registry. Please run as Administrator.",
                Models.ErrorCode.INSUFFICIENT_PRIVILEGES => "Insufficient privileges. Please run as Administrator.",
                Models.ErrorCode.VSS_NOT_AVAILABLE => "Volume Shadow Copy Service is not available.",
                _ => ErrorMessage
            };
        }
        
        public static OperationResult Succeeded() => new() { Success = true };
        public static OperationResult Failed(string message, int code = -1) => 
            new() { Success = false, ErrorMessage = message, ErrorCode = code };
    }
}
