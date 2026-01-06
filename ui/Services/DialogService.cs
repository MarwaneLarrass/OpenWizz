using System.Windows;

namespace OpenWizz.UI.Services
{
    public interface IDialogService
    {
        void ShowError(string message, string title = "Error");
        void ShowWarning(string message, string title = "Warning");
        void ShowInfo(string message, string title = "Information");
        bool ShowConfirmation(string message, string title = "Confirm");
        string? SelectFolder(string description = "Select folder");
        string? SelectFile(string filter = "All Files (*.*)|*.*", string title = "Select file");
    }

    public class DialogService : IDialogService
    {
        public void ShowError(string message, string title = "Error")
        {
            MessageBox.Show(message, title, MessageBoxButton.OK, MessageBoxImage.Error);
        }

        public void ShowWarning(string message, string title = "Warning")
        {
            MessageBox.Show(message, title, MessageBoxButton.OK, MessageBoxImage.Warning);
        }

        public void ShowInfo(string message, string title = "Information")
        {
            MessageBox.Show(message, title, MessageBoxButton.OK, MessageBoxImage.Information);
        }

        public bool ShowConfirmation(string message, string title = "Confirm")
        {
            return MessageBox.Show(message, title, MessageBoxButton.YesNo, MessageBoxImage.Question) == MessageBoxResult.Yes;
        }

        public string? SelectFolder(string description = "Select folder")
        {
            var dialog = new Microsoft.Win32.SaveFileDialog
            {
                Title = description,
                FileName = "Select Folder",
                Filter = "Folder|*.none",
                CheckFileExists = false
            };

            if (dialog.ShowDialog() == true)
            {
                return System.IO.Path.GetDirectoryName(dialog.FileName);
            }
            return null;
        }

        public string? SelectFile(string filter = "All Files (*.*)|*.*", string title = "Select file")
        {
            var dialog = new Microsoft.Win32.OpenFileDialog
            {
                Title = title,
                Filter = filter
            };

            return dialog.ShowDialog() == true ? dialog.FileName : null;
        }
    }
}
