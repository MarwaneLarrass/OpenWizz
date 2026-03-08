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

using System;
using System.Runtime.InteropServices;
using System.Windows;

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Hybrid picker supporting both .wizz.zst files (current) and .wizz folders (legacy)
/// </summary>
public static class ProfileSelectionDialog
{
        /// <summary>
        /// Shows a dialog to select profile (.wizz.zst file or .wizz folder)
        /// This dialog now supports selecting both files and legacy .wizz folders in one view.
        /// </summary>
        /// <param name="title">Dialog title</param>
        /// <returns>Selected path, or null if cancelled</returns>
        public static string? ShowDialog(string title = "Select Profile")
        {
            // Show file dialog directly - supports .wizz.zst, .wizz, .zip, and .7z files
            // No longer prompts the user to choose between file and folder
            return ShowFileDialog(title);
        }

        private static string? ShowFileDialog(string title)
        {
            IFileDialog? dialog = null;
            IShellItem? resultItem = null;
            
            try
            {
                dialog = (IFileDialog)new FileOpenDialog();
                
                dialog.GetOptions(out var options);
                options |= FOS.FOS_FILEMUSTEXIST | FOS.FOS_PATHMUSTEXIST | FOS.FOS_FORCEFILESYSTEM;
                dialog.SetOptions(options);
                
                dialog.SetTitle(title);
                
                // Set file type filter for all supported archive formats
                var fileTypes = new COMDLG_FILTERSPEC[]
                {
                    new() { pszName = "OpenWizz Profiles (*.wizz.zst)", pszSpec = "*.wizz.zst" },
                    new() { pszName = "Legacy Profiles (*.wizz)", pszSpec = "*.wizz" },
                    new() { pszName = "ZIP Archives (*.zip)", pszSpec = "*.zip" },
                    new() { pszName = "7-Zip Archives (*.7z)", pszSpec = "*.7z" },
                    new() { pszName = "All Supported Formats", pszSpec = "*.wizz.zst;*.wizz;*.zip;*.7z" },
                    new() { pszName = "All Files", pszSpec = "*.*" }
                };
                
                dialog.SetFileTypes((uint)fileTypes.Length, fileTypes);
                dialog.SetFileTypeIndex(5); // Default to "All Supported Formats"
                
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
            FOS_PICKFOLDERS = 0x00000020,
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



