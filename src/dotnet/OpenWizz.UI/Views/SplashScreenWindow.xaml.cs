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
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Media.Animation;
using OpenWizz.UI.Helpers;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// Animated splash screen with loading progress
    /// </summary>
    public partial class SplashScreenWindow : Window
    {
        public SplashScreenWindow()
        {
            InitializeComponent();
            
            // Apply dark mode to title bar if system is using dark theme
            Loaded += (s, e) =>
            {
                bool useDarkMode = ThemeService.Instance.IsDarkMode;
                WindowThemeHelper.ApplyDarkMode(this, useDarkMode);
            };
        }

        /// <summary>
        /// Updates the loading progress with smooth animation
        /// </summary>
        public void UpdateProgress(int progress, string message, string details = "")
        {
            Dispatcher.Invoke(() =>
            {
                // Animate progress bar
                var animation = new DoubleAnimation
                {
                    To = (progress / 100.0) * MainContent.ActualWidth - 80, // -80 for margins
                    Duration = TimeSpan.FromMilliseconds(300),
                    EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
                };
                ProgressFill.BeginAnimation(WidthProperty, animation);

                // Update text
                ProgressText.Text = $"{progress}%";
                LoadingText.Text = message;
                
                if (!string.IsNullOrEmpty(details))
                {
                    LoadingDetails.Text = details;
                }
            });
        }

        /// <summary>
        /// Closes splash screen with fade out animation
        /// </summary>
        public async Task CloseWithAnimation()
        {
            await Dispatcher.InvokeAsync(async () =>
            {
                // Fade out animation
                var fadeOut = new DoubleAnimation
                {
                    To = 0.0,
                    Duration = TimeSpan.FromMilliseconds(500),
                    EasingFunction = new CubicEase { EasingMode = EasingMode.EaseIn }
                };

                fadeOut.Completed += (s, e) => Close();
                MainContent.BeginAnimation(OpacityProperty, fadeOut);

                // Wait for animation to complete
                await Task.Delay(500);
            });
        }

        /// <summary>
        /// Sets the final success state
        /// </summary>
        public void SetSuccess(string message = "Ready!")
        {
            Dispatcher.Invoke(() =>
            {
                UpdateProgress(100, message, "? Initialization complete");
                
                // Add success glow effect
                ProgressFill.Effect = new System.Windows.Media.Effects.DropShadowEffect
                {
                    Color = System.Windows.Media.Color.FromRgb(34, 197, 94), // Green
                    BlurRadius = 12,
                    ShadowDepth = 0,
                    Opacity = 0.8
                };
            });
        }

        /// <summary>
        /// Sets error state
        /// </summary>
        public void SetError(string message, string details)
        {
            Dispatcher.Invoke(() =>
            {
                LoadingText.Text = "? " + message;
                LoadingText.Foreground = new System.Windows.Media.SolidColorBrush(
                    System.Windows.Media.Color.FromRgb(239, 68, 68)); // Red
                LoadingDetails.Text = details;
                
                // Add error glow effect
                ProgressFill.Effect = new System.Windows.Media.Effects.DropShadowEffect
                {
                    Color = System.Windows.Media.Color.FromRgb(239, 68, 68), // Red
                    BlurRadius = 12,
                    ShadowDepth = 0,
                    Opacity = 0.8
                };
            });
        }
    }
}
