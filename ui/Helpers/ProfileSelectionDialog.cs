// ============================================================================
// ProfileSelectionDialog.cs
// Modern file picker for .wizz.zst profiles (Windows 10+ only)
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Runtime.InteropServices;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Modern file picker for .wizz.zst profiles using Windows 10+ COM APIs
    /// </summary>
    public static class ProfileSelectionDialog
    {
        /// <summary>
        /// Shows a modern file picker for selecting .wizz.zst profiles
        /// </summary>
        /// <param name="title">Dialog title</param>
        /// <returns>Selected file path, or null if cancelled</returns>
        public static string? ShowDialog(string title = "Select Profile")
        {
            IFileDialog? dialog = null;
            IShellItem? resultItem = null;
            
            try
            {
                dialog = (IFileDialog)new FileOpenDialog();
                
                dialog.GetOptions(out var options);
                
                // Enable file picking (not folder)
                options |= FOS.FOS_FILEMUSTEXIST | FOS.FOS_PATHMUSTEXIST | FOS.FOS_FORCEFILESYSTEM;
                dialog.SetOptions(options);
                
                dialog.SetTitle(title);
                
                // Set file type filter for .wizz.zst files
                var fileTypes = new COMDLG_FILTERSPEC[]
                {
                    new() { pszName = "OpenWizz Profiles", pszSpec = "*.wizz.zst" },
                    new() { pszName = "All Files", pszSpec = "*.*" }
                };
                
                dialog.SetFileTypes((uint)fileTypes.Length, fileTypes);
                dialog.SetFileTypeIndex(1);
                
                var hr = dialog.Show(IntPtr.Zero);
                
                if (hr != 0)
                    return null;
                
                dialog.GetResult(out resultItem);
                resultItem.GetDisplayName(SIGDN.SIGDN_FILESYSPATH, out var path);
                
                return path;
            }
            finally
            {
                if (resultItem is not null)
                    Marshal.ReleaseComObject(resultItem);
                if (dialog is not null)
                    Marshal.ReleaseComObject(dialog);
            }
        }

        #region Windows 10+ COM Interop

        [ComImport]
        [Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")]
        [ClassInterface(ClassInterfaceType.None)]
        private class FileOpenDialog { }

        [ComImport]
        [Guid("42f85136-db7e-439c-85f1-e4075d135fc8")]
        [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IFileDialog
        {
            [PreserveSig]
            int Show(IntPtr parent);
            
            void SetFileTypes(uint cFileTypes, [MarshalAs(UnmanagedType.LPArray)] COMDLG_FILTERSPEC[] rgFilterSpec);
            void SetFileTypeIndex(uint iFileType);
            void GetFileTypeIndex(out uint piFileType);
            void Advise(IntPtr pfde, out uint pdwCookie);
            void Unadvise(uint dwCookie);
            void SetOptions(FOS fos);
            void GetOptions(out FOS pfos);
            void SetDefaultFolder(IShellItem psi);
            void SetFolder(IShellItem psi);
            void GetFolder(out IShellItem ppsi);
            void GetCurrentSelection(out IShellItem ppsi);
            void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string pszName);
            void GetFileName([MarshalAs(UnmanagedType.LPWStr)] out string pszName);
            void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string pszTitle);
            void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string pszText);
            void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string pszLabel);
            void GetResult(out IShellItem ppsi);
            void AddPlace(IShellItem psi, int alignment);
            void SetDefaultExtension([MarshalAs(UnmanagedType.LPWStr)] string pszDefaultExtension);
            void Close(int hr);
            void SetClientGuid([In] ref Guid guid);
            void ClearClientData();
            void SetFilter(IntPtr pFilter);
        }

        [ComImport]
        [Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE")]
        [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IShellItem
        {
            void BindToHandler(IntPtr pbc, [In] ref Guid bhid, [In] ref Guid riid, out IntPtr ppv);
            void GetParent(out IShellItem ppsi);
            void GetDisplayName(SIGDN sigdnName, [MarshalAs(UnmanagedType.LPWStr)] out string ppszName);
            void GetAttributes(uint sfgaoMask, out uint psfgaoAttribs);
            void Compare(IShellItem psi, uint hint, out int piOrder);
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        private struct COMDLG_FILTERSPEC
        {
            [MarshalAs(UnmanagedType.LPWStr)]
            public string pszName;
            [MarshalAs(UnmanagedType.LPWStr)]
            public string pszSpec;
        }

        [Flags]
        private enum FOS : uint
        {
            FOS_FILEMUSTEXIST = 0x00001000,
            FOS_PATHMUSTEXIST = 0x00000800,
            FOS_FORCEFILESYSTEM = 0x00000040,
            FOS_NOCHANGEDIR = 0x00000008,
            FOS_DONTADDTORECENT = 0x02000000
        }

        private enum SIGDN : uint
        {
            SIGDN_FILESYSPATH = 0x80058000
        }

        #endregion
    }
}


