// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using System.Collections;

namespace OpenWizz.UI.Helpers; // Namespace scope fichier (plus propre)

public static class DataGridExtensions
{
    public static readonly DependencyProperty SelectedItemsListProperty =
        DependencyProperty.RegisterAttached(
            "SelectedItemsList",
            typeof(IList),
            typeof(DataGridExtensions),
            new PropertyMetadata(null, OnSelectedItemsListChanged));

    public static IList? GetSelectedItemsList(DependencyObject obj) => (IList?)obj.GetValue(SelectedItemsListProperty);
    public static void SetSelectedItemsList(DependencyObject obj, IList? value) => obj.SetValue(SelectedItemsListProperty, value);

    private static void OnSelectedItemsListChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
    {
        if (d is DataGrid dataGrid)
        {
            dataGrid.SelectionChanged -= DataGrid_SelectionChanged;
            dataGrid.SelectionChanged += DataGrid_SelectionChanged;
        }
    }

    private static void DataGrid_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (sender is not DataGrid dataGrid)
            return;

        var list = GetSelectedItemsList(dataGrid);
        if (list == null || dataGrid.IsReadOnly)
            return;

        foreach (var item in e.RemovedItems)
        {
            list.Remove(item);
        }

        foreach (var item in e.AddedItems)
        {
            list.Add(item);
        }
    }
}
