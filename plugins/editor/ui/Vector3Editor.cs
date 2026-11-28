using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;

namespace Frost.Editor;

internal sealed class Vector3Editor : Grid
{
	private readonly TextBox[] coordinates = new TextBox[3];
	private readonly Action<string> changed;
	private string value = "";
	internal bool Angles { get; init; }

	internal Vector3Editor(string initialValue, Action<string> changed)
	{
		this.changed = changed;
		string[] axes = ["X", "Y", "Z"];
		for (int index = 0; index < coordinates.Length; ++index)
		{
			ColumnDefinitions.Add(new ColumnDefinition {
				Width = new GridLength(1, GridUnitType.Star)
			});
			var axis = new DockPanel { Margin = new Thickness(index == 0 ? 0 : 4, 0, 0, 0) };
			axis.Children.Add(new TextBlock {
				Text = axes[index], Margin = new Thickness(0, 0, 3, 0),
				VerticalAlignment = VerticalAlignment.Center, Foreground = Brushes.SlateGray
			});
			var text = new TextBox { MinWidth = 24 };
			text.LostKeyboardFocus += (_, _) => Commit();
			text.KeyDown += (_, e) =>
			{
				if (e.Key == Key.Enter)
				{
					Commit();
					e.Handled = true;
				}
				else if (e.Key == Key.Escape)
				{
					Value = value;
					Keyboard.ClearFocus();
					e.Handled = true;
				}
			};
			coordinates[index] = text;
			axis.Children.Add(text);
			SetColumn(axis, index);
			Children.Add(axis);
		}
		Value = initialValue;
	}

	internal string Value
	{
		get => value;
		set
		{
			if (this.value == value && coordinates.All(text => text.Text == (string?)text.Tag)) return;
			this.value = value;
			var parts = value.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
			for (int index = 0; index < coordinates.Length; ++index)
			{
				var text = coordinates[index];
				text.Text = parts.Length == 3 ? parts[index] : "";
				text.Tag = text.Text;
				text.ClearValue(Control.BorderBrushProperty);
				text.ToolTip = value == "<mixed>"
					? "Mixed values. Enter all three coordinates to apply a vector to the selection."
					: Angles ? "Euler angle in degrees (X/Y/Z, ZYX rotation order)"
					: "Number (X/Y/Z; linear RGB for colors)";
			}
		}
	}

	private void Commit()
	{
		if (coordinates.All(text => text.Text == (string?)text.Tag))
			return;
		var parts = new string[3];
		for (int index = 0; index < coordinates.Length; ++index)
		{
			var text = coordinates[index];
			if ((!float.TryParse(text.Text, NumberStyles.Float, CultureInfo.InvariantCulture,
							 out float number) &&
				 !float.TryParse(text.Text, NumberStyles.Float, CultureInfo.CurrentCulture,
							 out number)) || !float.IsFinite(number))
			{
				text.BorderBrush = Brushes.IndianRed;
				text.ToolTip = "Enter a finite number for each coordinate.";
				return;
			}
			text.ClearValue(Control.BorderBrushProperty);
			parts[index] = number.ToString("R", CultureInfo.InvariantCulture);
		}
		Value = string.Join(' ', parts);
		changed(Value);
	}
}
