using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace Frost.Editor;

internal sealed class SettingsWindow : Window
{
	private readonly TextBox speed = new();
	private readonly TextBox boost = new();
	private readonly TextBox sensitivity = new();
	private readonly TextBlock error = new() {
		Foreground = Brushes.Firebrick, TextWrapping = TextWrapping.Wrap,
		Margin = new Thickness(0, 10, 0, 0)
	};
	internal EditorSettings Settings { get; private set; }

	internal SettingsWindow(EditorSettings settings)
	{
		Settings = settings;
		Title = "Editor Settings";
		Width = 490;
		SizeToContent = SizeToContent.Height;
		ResizeMode = ResizeMode.NoResize;
		WindowStartupLocation = WindowStartupLocation.CenterOwner;
		ShowInTaskbar = false;
		var body = new DockPanel { Margin = new Thickness(16) };
		var buttons = new StackPanel {
			Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right,
			Margin = new Thickness(0, 12, 0, 0)
		};
		var reset = new Button { Content = "Restore Defaults", Margin = new Thickness(4) };
		reset.Click += (_, _) => SetValues(new EditorSettings());
		var cancel = new Button { Content = "Cancel", IsCancel = true, MinWidth = 75,
			Margin = new Thickness(4) };
		var save = new Button { Content = "OK", IsDefault = true, MinWidth = 75,
			Margin = new Thickness(4) };
		save.Click += (_, _) => Save();
		buttons.Children.Add(reset);
		buttons.Children.Add(cancel);
		buttons.Children.Add(save);
		DockPanel.SetDock(buttons, Dock.Bottom);
		body.Children.Add(buttons);
		// Each settings category gets a tab as more editor preferences are added.
		var tabs = new TabControl();
		var camera = new StackPanel { Margin = new Thickness(12) };
		camera.Children.Add(new TextBlock {
			Text = "Editor camera", FontWeight = FontWeights.SemiBold,
			Margin = new Thickness(0, 0, 0, 10)
		});
		AddField(camera, "Movement speed (units/second)", speed, "0.01–1000");
		AddField(camera, "Shift speed multiplier", boost, "1–100");
		AddField(camera, "Look sensitivity", sensitivity, "0.01–100; 1 is the default");
		camera.Children.Add(new TextBlock {
			Text = "Applies to the editor fly camera. Game camera settings stay in its component. " +
				"Preferences are saved for this project on this computer.",
			TextWrapping = TextWrapping.Wrap, Foreground = Brushes.SlateGray,
			Margin = new Thickness(0, 12, 0, 0)
		});
		camera.Children.Add(error);
		tabs.Items.Add(new TabItem { Header = "Camera", Content = camera });
		body.Children.Add(tabs);
		Content = body;
		SetValues(settings);
	}

	private static void AddField(Panel panel, string label, TextBox text, string hint)
	{
		var row = new DockPanel { Margin = new Thickness(0, 4, 0, 4) };
		text.Width = 100;
		text.ToolTip = hint;
		DockPanel.SetDock(text, Dock.Right);
		row.Children.Add(text);
		row.Children.Add(new TextBlock { Text = label, VerticalAlignment = VerticalAlignment.Center });
		panel.Children.Add(row);
	}

	private void SetValues(EditorSettings settings)
	{
		speed.Text = settings.CameraSpeed.ToString(CultureInfo.CurrentCulture);
		boost.Text = settings.CameraBoost.ToString(CultureInfo.CurrentCulture);
		sensitivity.Text = settings.CameraSensitivity.ToString(CultureInfo.CurrentCulture);
		error.Text = "";
	}

	private static bool Number(TextBox text, out float value) =>
		float.TryParse(text.Text, NumberStyles.Float, CultureInfo.CurrentCulture, out value) ||
		float.TryParse(text.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out value);

	private void Save()
	{
		if (!Number(speed, out float speedValue) || !Number(boost, out float boostValue) ||
			!Number(sensitivity, out float sensitivityValue))
		{
			error.Text = "Enter a number in each field.";
			return;
		}
		var next = new EditorSettings { CameraSpeed = speedValue, CameraBoost = boostValue,
			CameraSensitivity = sensitivityValue };
		if (!next.IsValid)
		{
			error.Text = "Speed must be 0.01–1000, Shift multiplier 1–100, and sensitivity 0.01–100.";
			return;
		}
		Settings = next;
		DialogResult = true;
	}
}
