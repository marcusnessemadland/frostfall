using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Data;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;
using System.Xml;
using System.Xml.Linq;
using AvalonDock.Layout.Serialization;
using AvalonDock.Layout;
using Microsoft.Win32;

namespace Frost.Editor;

internal sealed record AssetRow(string Name, string Type, string Path, bool Directory, string Guid, bool Stale)
{
	private string Extension => System.IO.Path.GetExtension(Path).ToLowerInvariant();
	public string DisplayName => Name + (Stale ? " *" : "");
	public string BuildStatus => Stale ? "Needs compilation. Use Recompile if a binary already exists." : Name;
	public string Icon => Directory ? "\uE8B7" : Extension == ".asset" ? "\uE8A5" : Extension == ".bin" ? "\uE943" :
		Extension is ".png" or ".jpg" or ".jpeg" or ".tga" or ".dds" or ".hdr" ? "\uEB9F" :
		Extension is ".gltf" or ".glb" or ".obj" or ".fbx" ? "\uE7FC" : "\uE8A5";
	public Brush IconBrush => Directory ? Brushes.DarkGoldenrod : Extension == ".asset" ? Brushes.SlateGray : Extension == ".bin" ? Brushes.DarkSlateBlue : Brushes.SteelBlue;
}
internal sealed record TreeTag(string Id, string Component = "");
internal sealed record FolderTag(string Id);
internal sealed record EntityChoice(string Id, string Name, string Value);
internal sealed record PropertyEditor(string Component, string Field, FrameworkElement Control,
									  TextBlock Saved, TextBlock Live);

public partial class EditorWindow : Window
{
	private readonly Native native;
	private readonly Viewport viewport;
	private readonly DispatcherTimer timer;
	private readonly Stopwatch clock = Stopwatch.StartNew();
	private double previous;
	private double nextPoll;
	private bool ready;
	private bool refreshing;
	private bool ticking;
	private bool closeRequested;
	private bool closing;
	private ulong lastAssetVersion;
	private ulong inspectedAssetVersion = ulong.MaxValue;
	private FileSystemWatcher? sourceWatcher;
	private readonly DispatcherTimer externalRefreshTimer = new() { Interval = TimeSpan.FromMilliseconds(400) };
	private readonly Dictionary<string, TreeViewItem> entityTreeItems = new();
	private readonly HashSet<string> paintedSelection = new();
	private string selectionPaintKey = "";
	private static readonly Brush SelectionBrush = new SolidColorBrush(Color.FromRgb(202, 226, 239));
	private bool compilationWasRunning;
	private ulong lastLogId;
	private string hierarchyKey = "";
	private string sceneFilter = "";
	private readonly DispatcherTimer sceneSearchTimer = new() { Interval = TimeSpan.FromMilliseconds(180) };
	private string propertiesKey = "uninitialized";
	private string inspectedAsset = "";
	private string sourceRoot = "";
	private string runtimeRoot = "";
	private string projectRoot = "";
	private string folder = "";
	private string layoutFile = "";
	private string settingsFile = "";
	private EditorSettings settings = new();
	private string initialLayout = "";
	private string componentFilter = "";
	private JsonElement state;
	private Point dragStart;
	private Point assetDragStart;
	private AssetRow? assetDragRow;
	private readonly DispatcherTimer assetSearchTimer = new() { Interval = TimeSpan.FromMilliseconds(180) };
	private string assetSortProperty = "Name";
	private ListSortDirection assetSortDirection = ListSortDirection.Ascending;
	private readonly List<PropertyEditor> propertyEditors = new();
	private readonly Dictionary<string, object> panelContent;
	private LayoutDocument? sceneViewDocument;
	private readonly Dictionary<string, TextBox> assetEditors = new();
	private readonly Dictionary<string, TextBlock> assetSavedValues = new();

	internal EditorWindow(Native native)
	{
		this.native = native;
		InitializeComponent();
		assetSearchTimer.Tick += (_, _) => { assetSearchTimer.Stop(); RefreshAssetsCore(); };
		sceneSearchTimer.Tick += (_, _) => { sceneSearchTimer.Stop(); sceneFilter = SceneSearch.Text.Trim(); RefreshState(); };
		externalRefreshTimer.Tick += (_, _) => { externalRefreshTimer.Stop(); if (ready && !closing) { Execute("rescan"); RefreshAssetsCore(); } };
		panelContent = new Dictionary<string, object> { ["scene"] = ScenePanel.Content,
														["properties"] = PropertiesPanel.Content,
														["assets"] = AssetsPanel.Content,
														["output"] = OutputPanel.Content,
														["viewport"] = ViewportPanel.Content };
		viewport = new Viewport(native, Execute);
		ViewportContainer.Child = viewport;
		SceneTree.SelectedItemChanged += (_, _) =>
		{
			if (refreshing) return;
			if (SceneTree.SelectedItem is TreeViewItem { Tag: FolderTag folder })
			{
				inspectedAsset = ""; componentFilter = ""; propertiesKey = "";
				Execute("folderSelect", folder.Id); return;
			}
			if (SceneTree.SelectedItem is not TreeViewItem { Tag : TreeTag tag })
				return;
			if ((Keyboard.Modifiers & (ModifierKeys.Control | ModifierKeys.Shift)) != 0)
				return;
			inspectedAsset = "";
			componentFilter = tag.Component;
			Execute("select", new[] { tag.Id, "0" });
		};
		timer = new DispatcherTimer(
			DispatcherPriority.Background) { Interval = TimeSpan.FromMilliseconds(8) };
		timer.Tick += Tick;
		Loaded += (_, _) =>
		{
			using var config = native.Call("config");
			sourceRoot = config.RootElement.GetProperty("source").GetString()!;
			runtimeRoot = config.RootElement.GetProperty("runtime").GetString()!;
			sourceWatcher = new FileSystemWatcher(sourceRoot) { IncludeSubdirectories = true, NotifyFilter = NotifyFilters.LastWrite | NotifyFilters.FileName | NotifyFilters.DirectoryName };
			void SourcesChanged(object? source, FileSystemEventArgs args) => Dispatcher.BeginInvoke(() => {
				if (!ready || closing) return;
				externalRefreshTimer.Stop(); externalRefreshTimer.Start();
			});
			sourceWatcher.Changed += SourcesChanged; sourceWatcher.Created += SourcesChanged;
			sourceWatcher.Deleted += SourcesChanged; sourceWatcher.Renamed += SourcesChanged;
			sourceWatcher.EnableRaisingEvents = true;
			string project = config.RootElement.GetProperty("project").GetString()!;
			projectRoot = project;
			folder = projectRoot;
			string key =
				Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(project)))[..12];
			layoutFile = Path.Combine(
				Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
				"Frostfall", "Editor", key, "layout.xml");
			settingsFile = Path.Combine(Path.GetDirectoryName(layoutFile)!, "settings.json");
			RestoreSettings();
			initialLayout = SerializeLayout();
			RestoreLayout();
			ready = true;
			RefreshAssetsCore();
			RefreshState();
			previous = clock.Elapsed.TotalSeconds;
			timer.Start();
		};
	}

	private void Tick(object? sender, EventArgs e)
	{
		if (ticking || closing)
			return;
		ticking = true;
		try
		{
			if (closeRequested) { closeRequested = false; Dispatcher.BeginInvoke(Close, DispatcherPriority.Send); return; }
			viewport.FlushPointer();
			double now = clock.Elapsed.TotalSeconds;
			viewport.InputCapture = native.Tick(Math.Min(now - previous, .1));
			previous = now;
			if (now >= nextPoll)
			{
				RefreshState();
				nextPoll = now + .15;
			}
		}
		catch (Exception exception)
		{
			ShowError(exception);
		}
		finally
		{
			ticking = false;
			if (closeRequested && !closing)
			{
				closeRequested = false;
				Dispatcher.BeginInvoke(Close, DispatcherPriority.Send);
			}
		}
	}

	private void Execute(string action, string[] args)
	{
		if (!ready)
			return;
		if (action is "pointerDown" or "place" or "create" or "selectAll" or
					  "duplicate" or "delete" or "renameAsset" or "deleteAsset")
		{
			inspectedAsset = "";
			componentFilter = "";
			propertiesKey = "uninitialized";
		}
		try
		{
			if (action is "save" or "saveAll" or "saveAs")
			{
				SaveChanges(action == "saveAll", action == "saveAs");
				return;
			}
			if (action is "translate" or "rotate" or "scale")
			{
				ToolBox.SelectedIndex = action == "translate" ? 0 : action == "rotate" ? 1 : 2;
				return;
			}
			using var result = native.Call(action, args);
			if (result.RootElement.TryGetProperty("message", out var message))
				Status.Text = message.GetString();
			if (!action.StartsWith("pointer", StringComparison.Ordinal) && action != "cancelDrag")
				RefreshState();
		}
		catch (Exception exception)
		{
			ShowError(exception);
		}
	}
	private void Execute(string action, params object[] args) => Execute(
		action,
		args.Select(a => Convert.ToString(a, CultureInfo.InvariantCulture) ?? "").ToArray());
	private void ShowError(Exception exception)
	{
		Status.Text = exception.Message;
		MessageBox.Show(this, exception.Message, "Frostfall Editor", MessageBoxButton.OK,
						MessageBoxImage.Warning);
	}

	private void RefreshState()
	{
		if (!ready || refreshing)
			return;
		refreshing = true;
		try
		{
			using var result = native.Call("state");
			state = result.RootElement.Clone();
			ulong assetVersion = state.GetProperty("assetVersion").GetUInt64();
			if (lastAssetVersion != assetVersion) { lastAssetVersion = assetVersion; RefreshAssetsCore(); }
			if (state.GetProperty("logVersion").GetUInt64() > lastLogId) RefreshOutput();
			bool compiling = state.GetProperty("compiling").GetBoolean();
			if (compilationWasRunning && !compiling) RefreshAssetsCore();
			compilationWasRunning = compiling;
			Title = state.GetProperty("title").GetString() +
					(state.GetProperty("dirty").GetBoolean() ? " *" : "") + (compiling ? " [Compiling*]" : "");
			SceneTitle.Text = state.GetProperty("scene").GetString();
			(sceneViewDocument ?? ViewportPanel).Title = "Scene View (" + Path.GetFileNameWithoutExtension(SceneTitle.Text) + ")";
			PlayButton.IsEnabled = !state.GetProperty("playing").GetBoolean();
			StopButton.IsEnabled = !PlayButton.IsEnabled;
			ModeBox.SelectedIndex = state.GetProperty("gameMode").GetBoolean() ? 1 : 0;
			int debugView = state.GetProperty("debugView").GetInt32();
			DebugViewBox.SelectedValue = (debugView is >= 12 and <= 14 ? debugView : 0).ToString(CultureInfo.InvariantCulture);
			BudgetControls.Visibility = debugView is >= 12 and <= 14 ? Visibility.Visible : Visibility.Collapsed;
			if (!BudgetLimit.IsKeyboardFocusWithin)
				BudgetLimit.Text = state.GetProperty(debugView == 12 ? "lightBudget" : debugView == 13 ? "shadowBudget" : "vertexBudget").GetInt32().ToString(CultureInfo.InvariantCulture);
			BudgetUnits.Text = debugView == 12 ? "lights / pixel (tile maximum)" : debugView == 13 ? "shadow comparisons / pixel" : "vertices / 32px neighborhood";
			BudgetControls.ToolTip = debugView == 13 ? "Upper bound including filtering, cascade blending, and static + dynamic samples. Does not measure shadow-map rendering time."
				: debugView == 14 ? "Smooth density of submitted vertices, including seams, instances, and occluded geometry. White dots mark visible vertices."
				: "Maximum influencing light count over visible surfaces in each tile. Includes directional lights and local light volumes.";
			GamepadStatus.Text = "Gamepad: " +
				(state.GetProperty("gamepadConnected").GetBoolean() ? "connected" : "not connected") +
				(!state.GetProperty("playing").GetBoolean() ? " · Paused (press Play)"
				 : !state.GetProperty("gameMode").GetBoolean() ? " · Edit view" : "");
			Status.Text = state.GetProperty("status").GetString();
			string nextHierarchy = state.GetProperty("hierarchyVersion").GetUInt64().ToString() + sceneFilter;
			if (nextHierarchy != hierarchyKey)
			{
				BuildTree();
				hierarchyKey = nextHierarchy;
			}
			if (SceneTree.SelectedItem is TreeViewItem { Tag: FolderTag folder } folderItem &&
				folder.Id != state.GetProperty("selectedFolder").GetString()) folderItem.IsSelected = false;
			PaintSelection(SceneTree.Items);
			var types = state.GetProperty("types")
							.EnumerateArray()
							.Select(t => t.GetString()!)
							.OrderBy(t => t)
							.ToArray();
			if (!ComponentBox.Items.Cast<string>().SequenceEqual(types))
				ComponentBox.ItemsSource = types;
			if (inspectedAsset.Length == 0)
				RefreshProperties();
			else if (inspectedAssetVersion != assetVersion)
			{
				inspectedAssetVersion = assetVersion;
				RefreshAssetValues();
			}
			UndoItem.Header = state.GetProperty("undo").GetString();
			RedoItem.Header = state.GetProperty("redo").GetString();
			UndoItem.IsEnabled = state.GetProperty("cursor").GetInt32() > 0;
			RedoItem.IsEnabled = state.GetProperty("cursor").GetInt32() <
								 state.GetProperty("history").GetArrayLength();
		}
		finally
		{
			refreshing = false;
		}
	}

	private void DebugViewChanged(object sender, SelectionChangedEventArgs e)
	{
		if (ready && !refreshing && DebugViewBox.SelectedValue is string value) Execute("debugView", value);
	}
	private void BudgetKeyDown(object sender, KeyEventArgs e)
	{
		if (e.Key == Key.Enter) { BudgetChanged(sender, e); e.Handled = true; }
	}
	private void BudgetChanged(object sender, RoutedEventArgs e)
	{
		if (!ready || refreshing) return;
		if (!int.TryParse(BudgetLimit.Text, out int limit) || limit is < 1 or > 1000000)
		{
			Status.Text = "Budget limits must be between 1 and 1000000.";
			return;
		}
		int view = state.GetProperty("debugView").GetInt32();
		Execute("budgets", view == 12 ? limit : state.GetProperty("lightBudget").GetInt32(),
			view == 13 ? limit : state.GetProperty("shadowBudget").GetInt32(),
			view == 14 ? limit : state.GetProperty("vertexBudget").GetInt32());
	}

	private void BuildTree()
	{
		var expanded = new HashSet<string>();
		void Remember(ItemCollection items)
		{
			foreach (TreeViewItem item in items)
			{
				if (item.IsExpanded) expanded.Add(item.Tag is FolderTag f ? "folder:" + f.Id : item.Tag is TreeTag e ? e.Id : "");
				Remember(item.Items);
			}
		}
		Remember(SceneTree.Items);
		SceneTree.Items.Clear(); entityTreeItems.Clear(); selectionPaintKey = ""; paintedSelection.Clear();
		var nodes = state.GetProperty("nodes").EnumerateArray().Select(n => n.Clone()).ToArray();
		var folderData = state.GetProperty("folders").EnumerateArray().Select(n => n.Clone()).ToArray();
		var folderMap = folderData.ToDictionary(n => n.GetProperty("id").GetString()!);
		bool FolderMatches(string id)
		{
			while (folderMap.TryGetValue(id, out var folder))
			{
				if (MatchesSceneFilter(folder.GetProperty("name").GetString()!, sceneFilter)) return true;
				id = folder.GetProperty("parent").GetString()!;
			}
			return false;
		}
		var matches = nodes.Where(n => sceneFilter.Length == 0 || MatchesSceneFilter(n.GetProperty("name").GetString()!, sceneFilter)
			|| FolderMatches(n.GetProperty("folder").GetString()!) || n.GetProperty("components").EnumerateArray().Any(c => MatchesSceneFilter(c.GetString()!, sceneFilter)))
			.Select(n => n.GetProperty("id").GetString()!).ToHashSet();
		var map = nodes.ToDictionary(n => n.GetProperty("id").GetString()!);
		foreach (string id in matches.ToArray())
		{
			string parent = map[id].GetProperty("parent").GetString()!;
			while (map.TryGetValue(parent, out var node) && matches.Add(parent)) parent = node.GetProperty("parent").GetString()!;
		}
		var wanted = new HashSet<string>();
		void IncludeFolder(string id)
		{
			while (folderMap.TryGetValue(id, out var folder) && wanted.Add(id)) id = folder.GetProperty("parent").GetString()!;
		}
		foreach (var folder in folderData)
			if (sceneFilter.Length == 0 || FolderMatches(folder.GetProperty("id").GetString()!)) IncludeFolder(folder.GetProperty("id").GetString()!);
		foreach (string id in matches) IncludeFolder(map[id].GetProperty("folder").GetString()!);
		string selectedFolder = state.GetProperty("selectedFolder").GetString()!;
		if (folderMap.TryGetValue(selectedFolder, out var selectedFolderData))
		{
			string parent = selectedFolderData.GetProperty("parent").GetString()!;
			while (folderMap.TryGetValue(parent, out var ancestor))
			{
				expanded.Add("folder:" + parent); parent = ancestor.GetProperty("parent").GetString()!;
			}
		}
		var folderItems = new Dictionary<string, TreeViewItem>();
		foreach (var folder in folderData.OrderBy(f => f.GetProperty("name").GetString(), StringComparer.OrdinalIgnoreCase))
		{
			string id = folder.GetProperty("id").GetString()!, name = folder.GetProperty("name").GetString()!;
			if (!wanted.Contains(id)) continue;
			var item = new TreeViewItem { Header = SymbolLabel("\uE8B7", name, Brushes.DarkGoldenrod), Tag = new FolderTag(id),
				IsExpanded = expanded.Contains("folder:" + id) || sceneFilter.Length != 0, IsSelected = id == selectedFolder,
				ToolTip = "Organize entities without changing their transforms or parenting." };
			System.Windows.Automation.AutomationProperties.SetName(item, name + " folder");
			var menu = new ContextMenu();
			var create = new MenuItem { Header = "New subfolder…" }; create.Click += (_, _) => CreateSceneFolder(id);
			var rename = new MenuItem { Header = "Rename…" }; rename.Click += (_, _) => RenameSceneFolder(id);
			var remove = new MenuItem { Header = "Delete folder (keep contents)" }; remove.Click += (_, _) => Execute("folderDelete", id);
			menu.Items.Add(create); menu.Items.Add(rename); menu.Items.Add(remove); item.ContextMenu = menu;
			folderItems[id] = item;
		}
		foreach (var folder in folderData.OrderBy(f => f.GetProperty("name").GetString(), StringComparer.OrdinalIgnoreCase))
		{
			if (!folderItems.TryGetValue(folder.GetProperty("id").GetString()!, out var item)) continue;
			if (folderItems.TryGetValue(folder.GetProperty("parent").GetString()!, out var parent)) parent.Items.Add(item); else SceneTree.Items.Add(item);
		}
		foreach (var node in nodes)
		{
			string id = node.GetProperty("id").GetString()!;
			if (!matches.Contains(id)) continue;
			string name = node.GetProperty("name").GetString()!;
			var item = new TreeViewItem { Header = EntityHeader(id, name, node.GetProperty("visible").GetBoolean()), Tag = new TreeTag(id),
				IsExpanded = expanded.Contains(id) || sceneFilter.Length != 0, Foreground = Brushes.Black, ToolTip = name };
			System.Windows.Automation.AutomationProperties.SetName(item, name);
			foreach (var component in node.GetProperty("components").EnumerateArray())
				item.Items.Add(new TreeViewItem { Header = SymbolLabel("\uE8FD", component.GetString()!, Brushes.SlateGray), Tag = new TreeTag(id, component.GetString()!), Foreground = Brushes.SlateGray });
			entityTreeItems[id] = item;
		}
		foreach (var node in nodes)
		{
			string id = node.GetProperty("id").GetString()!, parent = node.GetProperty("parent").GetString()!, folder = node.GetProperty("folder").GetString()!;
			if (!entityTreeItems.TryGetValue(id, out var item)) continue;
			if (entityTreeItems.TryGetValue(parent, out var parentItem) && map[parent].GetProperty("folder").GetString() == folder) parentItem.Items.Add(item);
			else
			{
				if (map.TryGetValue(parent, out var parentNode)) item.ToolTip = node.GetProperty("name").GetString() + "\nTransform parent: " + parentNode.GetProperty("name").GetString();
				if (folderItems.TryGetValue(folder, out var container)) container.Items.Add(item); else SceneTree.Items.Add(item);
			}
		}
	}
	private void CreateSceneFolder(object sender, RoutedEventArgs e) => CreateSceneFolder(state.GetProperty("selectedFolder").GetString()!);
	private void CreateSceneFolder(string parent)
	{
		string? name = Prompt("New outliner folder", "Name", "Folder");
		if (name != null) Execute("folderCreate", parent, name);
	}
	private void RenameSceneFolder(string id)
	{
		string current = state.GetProperty("folders").EnumerateArray().First(f => f.GetProperty("id").GetString() == id).GetProperty("name").GetString()!;
		string? name = Prompt("Rename outliner folder", "Name", current);
		if (name != null) Execute("folderRename", id, name);
	}
	private static StackPanel SymbolLabel(string symbol, string name, Brush brush)
	{
		var panel = new StackPanel { Orientation = Orientation.Horizontal };
		panel.Children.Add(new TextBlock { Text = symbol, FontFamily = new FontFamily("Segoe MDL2 Assets"), Foreground = brush, Width = 19, VerticalAlignment = VerticalAlignment.Center });
		panel.Children.Add(new TextBlock { Text = name, Foreground = brush, VerticalAlignment = VerticalAlignment.Center });
		return panel;
	}
	private FrameworkElement EntityHeader(string id, string name, bool visible)
	{
		var panel = new DockPanel();
		var eye = new Button { Content = visible ? "\uE890" : "\uED1A", FontFamily = new FontFamily("Segoe MDL2 Assets"),
			ToolTip = visible ? "Hide in editor (not saved)" : "Show in editor (not saved)",
			Padding = new Thickness(2), Margin = new Thickness(5, 0, 0, 0), Background = Brushes.Transparent,
			BorderThickness = new Thickness(0), Foreground = visible ? Brushes.SlateGray : Brushes.LightGray };
		System.Windows.Automation.AutomationProperties.SetName(eye, (visible ? "Hide " : "Show ") + name);
		eye.Click += (_, e) => { Execute("visibility", id, visible ? "false" : "true"); e.Handled = true; };
		DockPanel.SetDock(eye, Dock.Right); panel.Children.Add(eye);
		var label = SymbolLabel("●", name, Brushes.Black);
		((TextBlock)label.Children[0]).FontFamily = new FontFamily("Segoe UI");
		((TextBlock)label.Children[0]).Foreground = Brushes.SteelBlue;
		label.Opacity = visible ? 1 : .5;
		panel.Children.Add(label);
		return panel;
	}
	private void PaintSelection(ItemCollection items)
	{
		string key = state.GetProperty("selected").GetRawText();
		if (key == selectionPaintKey) return;
		selectionPaintKey = key;
		foreach (string id in paintedSelection)
			if (entityTreeItems.TryGetValue(id, out var item)) item.Background = Brushes.Transparent;
		paintedSelection.Clear();
		foreach (var selected in state.GetProperty("selected").EnumerateArray())
		{
			string id = selected.GetString()!;
			if (entityTreeItems.TryGetValue(id, out var item)) { item.Background = SelectionBrush; paintedSelection.Add(id); }
		}
	}
	private static bool MatchesSceneFilter(string name, string query) =>
		query.Split(' ', StringSplitOptions.RemoveEmptyEntries).All(token =>
			token.StartsWith("SM_", StringComparison.OrdinalIgnoreCase) ||
			token.StartsWith("M_", StringComparison.OrdinalIgnoreCase) ||
			token.StartsWith("MI_", StringComparison.OrdinalIgnoreCase) ||
			token.StartsWith("T_", StringComparison.OrdinalIgnoreCase)
			? name.StartsWith(token, StringComparison.OrdinalIgnoreCase)
			: name.Contains(token, StringComparison.OrdinalIgnoreCase));
	private static TreeViewItem? TreeItem(object? source)
	{
		DependencyObject? current = source as DependencyObject;
		while (current != null && current is not TreeViewItem)
			current = current is Visual or System.Windows.Media.Media3D.Visual3D
						  ? VisualTreeHelper.GetParent(current)
						  : LogicalTreeHelper.GetParent(current);
		return current as TreeViewItem;
	}
	private void TreeMouseDown(object sender, MouseButtonEventArgs e)
	{
		dragStart = e.GetPosition(SceneTree);
		var item = TreeItem(e.OriginalSource);
		if (item?.Tag is not TreeTag tag)
			return;
		for (DependencyObject? current = e.OriginalSource as DependencyObject;
			 current != null && current != item;
			 current = current is Visual ? VisualTreeHelper.GetParent(current)
										 : LogicalTreeHelper.GetParent(current))
			if (current is ButtonBase)
				return;
		refreshing = true;
		try
		{
			item.IsSelected = true;
			item.Focus();
		}
		finally
		{
			refreshing = false;
		}
		inspectedAsset = "";
		componentFilter = tag.Component;
		propertiesKey = "";
		Execute("select", new[] { tag.Id, (Keyboard.Modifiers & ModifierKeys.Control) != 0 ? "1"
										  : (Keyboard.Modifiers & ModifierKeys.Shift) != 0 ? "2"
																						   : "0" });
		e.Handled = true;
	}
	private void TreeMouseMove(object sender, MouseEventArgs e)
	{
		if (e.LeftButton != MouseButtonState.Pressed ||
			(e.GetPosition(SceneTree) - dragStart).Length < 5)
			return;
		if (TreeItem(e.OriginalSource)?.Tag is FolderTag folder)
			DragDrop.DoDragDrop(SceneTree, new DataObject("Frost.SceneFolder", folder.Id), DragDropEffects.Move);
		else if (TreeItem(e.OriginalSource)?.Tag is TreeTag tag)
			DragDrop.DoDragDrop(SceneTree, new DataObject("Frost.Entity", tag.Id),
								DragDropEffects.Move);
	}
	private void TreeDrop(object sender, DragEventArgs e)
	{
		var target = TreeItem(e.OriginalSource)?.Tag;
		if (e.Data.GetData("Frost.SceneFolder") is string folder)
		{
			if (target is TreeTag) { Status.Text = "Drop folders onto another folder or empty space."; return; }
			Execute("folderMove", folder, (target as FolderTag)?.Id ?? "");
		}
		else if (e.Data.GetData("Frost.Entity") is string id)
		{
			if (target is TreeTag entity) Execute("reparent", id, entity.Id);
			else Execute("moveToFolder", id, (target as FolderTag)?.Id ?? "");
		}
		else return;
		e.Handled = true;
	}
	private void SceneSearchChanged(object sender, TextChangedEventArgs e)
	{
		if (ready)
		{
			sceneSearchTimer.Stop();
			sceneSearchTimer.Start();
		}
	}

	private void RefreshProperties()
	{
		var components = state.GetProperty("components")
							 .EnumerateArray()
							 .Where(c => componentFilter.Length == 0 ||
										 c.GetProperty("name").GetString() == componentFilter)
							 .ToArray();
		string key =
			string.Join(',',
						state.GetProperty("selected").EnumerateArray().Select(s => s.GetString())) +
			componentFilter + state.GetProperty("hierarchyVersion").GetUInt64() +
			string.Join(';',
						components.Select(
							c => c.GetProperty("name").GetString() +
								 string.Join(',', c.GetProperty("fields").EnumerateArray().Select(
													  f => f.GetProperty("name").GetString()))));
		if (key != propertiesKey)
		{
			Properties.Children.Clear();
			propertyEditors.Clear();
			propertiesKey = key;
			int count = state.GetProperty("selected").GetArrayLength();
			Properties.Children.Add(
				new TextBlock { Text = count == 0	? "Select an entity or asset."
									   : count == 1 ? state.GetProperty("selectionName").GetString()
													: $"{count} entities selected",
								Margin = new Thickness(8), FontWeight = FontWeights.SemiBold });
			foreach (var component in components)
			{
				string name = component.GetProperty("name").GetString()!;
				var heading = new DockPanel { Background = new SolidColorBrush(
												  Color.FromRgb(230, 235, 238)) };
				var remove = new Button { Content = "×", ToolTip = "Remove component",
										  Padding = new Thickness(5, 0, 5, 0) };
				remove.Click += (_, _) => Execute("removeComponent", name);
				DockPanel.SetDock(remove, Dock.Right);
				heading.Children.Add(remove);
				heading.Children.Add(new TextBlock {
					Text = name +
						   (component.GetProperty("persistent").GetBoolean() ? "" : " (live only)"),
					Margin = new Thickness(6, 4, 0, 4), FontWeight = FontWeights.SemiBold
				});
				var body = new StackPanel();
				body.Children.Add(heading);
				body.Children.Add(PropertyHeading());
				foreach (var field in component.GetProperty("fields").EnumerateArray())
					AddField(body, name, field);
				Properties.Children.Add(body);
			}
		}
		foreach (var editor in propertyEditors)
		{
			var component = components.FirstOrDefault(c => c.GetProperty("name").GetString() ==
														   editor.Component);
			if (component.ValueKind == JsonValueKind.Undefined)
				continue;
			var field = component.GetProperty("fields").EnumerateArray().First(
				f => f.GetProperty("name").GetString() == editor.Field);
			string value = field.GetProperty("value").GetString()!,
				   live = field.GetProperty("live").GetString()!;
			editor.Live.Text = DisplayValue(field, live);
			editor.Live.ToolTip = live;
			string savedValue = field.GetProperty("saved").GetString()!;
			editor.Saved.Text = DisplayValue(field, savedValue);
			editor.Saved.ToolTip = editor.Saved.Text;
			editor.Saved.Foreground = savedValue == value ? Brushes.SlateGray : Brushes.DarkGoldenrod;
			if (editor.Control.IsKeyboardFocusWithin)
				continue;
			switch (editor.Control)
			{
			case Vector3Editor vector:
				vector.Value = value;
				break;
			case TextBox text:
				if (text.Text != value)
					text.Text = value;
				text.Tag = value;
				break;
			case CheckBox check:
				check.IsChecked = value == "<mixed>" ? null : value == "true";
				check.Content = value == "<mixed>" ? "Mixed" : value == "true" ? "On" : "Off";
				break;
			case ComboBox combo when combo.Tag is "Entity":
				combo.SelectedValue = value;
				break;
			case ComboBox combo when int.TryParse(value, out int index):
				combo.SelectedIndex = index;
				break;
			}
		}
	}
	private IEnumerable<EntityChoice> EntityChoices()
	{
		yield return new EntityChoice("0", "None", state.GetProperty("emptyEntity").GetString()!);
		foreach (var node in state.GetProperty("nodes").EnumerateArray().OrderBy(n => n.GetProperty("name").GetString(), StringComparer.OrdinalIgnoreCase))
		{
			string id = node.GetProperty("id").GetString()!, name = node.GetProperty("name").GetString()!;
			yield return new EntityChoice(id, name + " [" + id + "]", node.GetProperty("entity").GetString()!);
		}
	}
	private void AddField(StackPanel body, string component, JsonElement field)
	{
		string name = field.GetProperty("name").GetString()!,
			   value = field.GetProperty("value").GetString()!,
			   kind = field.GetProperty("kind").GetString()!;
		var row = PropertyGrid();
		var label = new TextBlock { Text = name, VerticalAlignment = VerticalAlignment.Center,
									TextTrimming = TextTrimming.CharacterEllipsis, ToolTip = name };
		row.Children.Add(label);
		FrameworkElement control;
		if (kind == "Entity")
		{
			var picker = new ComboBox { ItemsSource = EntityChoices().ToArray(), DisplayMemberPath = "Name",
				SelectedValuePath = "Value", SelectedValue = value, IsEditable = true, IsTextSearchEnabled = true,
				MaxDropDownHeight = 320, AllowDrop = true, Tag = "Entity", ToolTip = "Choose a scene entity, type its name, or drag it from the hierarchy. None clears the reference." };
			picker.SelectionChanged += (_, _) => {
				if (!refreshing && picker.SelectedItem is EntityChoice choice)
					Execute("entityReference", component, name, choice.Id);
			};
			picker.PreviewDragOver += (_, e) => { e.Effects = e.Data.GetDataPresent("Frost.Entity") ? DragDropEffects.Link : DragDropEffects.None; e.Handled = true; };
			picker.Drop += (_, e) => { if (e.Data.GetData("Frost.Entity") is string id) Execute("entityReference", component, name, id); e.Handled = true; };
			control = picker;
		}
		else if (kind == "Bool")
		{
			var check =
				new CheckBox { IsChecked = value == "<mixed>" ? null : value == "true",
							   IsThreeState = false, Content = value == "<mixed>" ? "Mixed" : value == "true" ? "On" : "Off",
							   ToolTip = "Mixed means the selected entities have different values. Click to set On or Off.", VerticalAlignment = VerticalAlignment.Center };
			check.Click += (_, _) =>
				Execute("property", component, name, check.IsChecked == true ? "true" : "false");
			control = check;
		}
		else if (kind is "Vector" or "Quaternion")
		{
			control = new Vector3Editor(value, next => Execute(kind == "Quaternion" ? "rotationEuler" : "property", component, name, next)) { Angles = kind == "Quaternion" };
			if (kind == "Quaternion")
				label.ToolTip = name + " — Euler angles in degrees (X, Y, Z; rotation order ZYX)";
		}
		else if (kind == "Enum" && field.GetProperty("options").GetArrayLength() > 0)
		{
			var combo =
				new ComboBox { ItemsSource = field.GetProperty("options")
												 .EnumerateArray()
												 .Select(o => o.GetString())
												 .ToArray(),
							   SelectedIndex = int.TryParse(value, out int index) ? index : -1 };
			combo.SelectionChanged += (_, _) =>
			{
				if (!refreshing)
					Execute("property", component, name, combo.SelectedIndex);
			};
			control = combo;
		}
		else
		{
			var text = new TextBox {
				Text = value, Tag = value, MinWidth = 40, AllowDrop = kind is "Asset" or "Entity",
				ToolTip = kind == "Quaternion" ? "Quaternion: X Y Z W"
						  : kind == "Asset"	   ? "Asset GUID; drag an asset here, or enter none"
											   : name
			};
			void Commit()
			{
				if (text.Text == (string?)text.Tag)
					return;
				string next = text.Text;
				Execute("property", component, name, next);
				text.Tag = next;
			}
			text.LostKeyboardFocus += (_, _) => Commit();
			text.KeyDown += (_, e) =>
			{
				if (e.Key == Key.Enter)
				{
					Commit();
					Keyboard.ClearFocus();
					e.Handled = true;
				}
			};
			text.PreviewDragOver += (_, e) =>
			{
				e.Effects = e.Data.GetDataPresent(DataFormats.FileDrop) ||
									e.Data.GetDataPresent("Frost.Entity")
								? DragDropEffects.Link
								: DragDropEffects.None;
				e.Handled = true;
			};
			text.Drop += (_, e) =>
			{
				if (kind == "Entity" && e.Data.GetData("Frost.Entity") is string id)
					Execute("entityReference", component, name, id);
				else if (kind == "Asset" &&
						 e.Data.GetData(DataFormats.FileDrop) is string[] paths && paths.Length > 0)
					Execute("assetReference", component, name, paths[0]);
				e.Handled = true;
			};
			control = text;
		}
		Grid.SetColumn(control, 2);
		row.Children.Add(control);
		var saved = new TextBlock { Foreground = Brushes.SlateGray, VerticalAlignment = VerticalAlignment.Center,
			TextTrimming = TextTrimming.CharacterEllipsis, Margin = new Thickness(4, 0, 7, 0) };
		var live = new TextBlock { Foreground = Brushes.SteelBlue, VerticalAlignment = VerticalAlignment.Center,
			TextTrimming = TextTrimming.CharacterEllipsis, Margin = new Thickness(6, 0, 0, 0) };
		Grid.SetColumn(saved, 1); Grid.SetColumn(live, 3);
		row.Children.Add(saved); row.Children.Add(live); body.Children.Add(row);
		propertyEditors.Add(new PropertyEditor(component, name, control, saved, live));
	}
	private static Grid PropertyGrid()
	{
		var grid = new Grid { Margin = new Thickness(5, 2, 5, 2), MinWidth = 460 };
		grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(100) });
		grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(100) });
		grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(160, GridUnitType.Star), MinWidth = 160 });
		grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(100) });
		return grid;
	}
	private string DisplayValue(JsonElement field, string value)
	{
		if (value == "<mixed>") return "Mixed";
		string? kind = field.GetProperty("kind").GetString();
		if (kind == "Entity") return EntityChoices().FirstOrDefault(choice => choice.Value == value)?.Name ?? (value == "<mixed>" ? "Mixed" : "Unavailable");
		if (kind == "Bool") return value == "true" ? "On" : value == "false" ? "Off" : value;
		if (kind == "Enum" && int.TryParse(value, out int index) && index >= 0 && index < field.GetProperty("options").GetArrayLength())
			return field.GetProperty("options")[index].GetString()!;
		return value;
	}
	private static Grid PropertyHeading()
	{
		var row = PropertyGrid();
		string[] headings = ["Property", "Saved", "Value", "Live value"];
		for (int i = 0; i < headings.Length; ++i)
		{
			var label = new TextBlock { Text = headings[i], FontSize = 11, FontWeight = FontWeights.SemiBold, Foreground = Brushes.SlateGray };
			Grid.SetColumn(label, i); row.Children.Add(label);
		}
		return row;
	}
	private void AddComponent(object sender, RoutedEventArgs e)
	{
		if (ComponentBox.SelectedItem is string type)
			Execute("addComponent", type);
	}
	private void ComponentTypeChanged(object sender, SelectionChangedEventArgs e)
	{
		if (AddComponentButton != null)
			AddComponentButton.IsEnabled = ComponentBox.SelectedItem != null;
	}

	private void RefreshAssetsCore()
	{
		using var result = native.Call("browse", folder, AssetSearch.Text);
		string relative = Path.GetRelativePath(projectRoot, folder);
		AssetFolder.Text = relative == "." ? Path.GetFileName(projectRoot) : relative;
		AssetFolder.ToolTip = folder;
		var rows = result.RootElement.GetProperty("assets")
					   .EnumerateArray()
					   .Select(a => new AssetRow(a.GetProperty("name").GetString()!,
												 a.GetProperty("type").GetString()!,
												 a.GetProperty("path").GetString()!,
												 a.GetProperty("directory").GetBoolean(),
												 a.GetProperty("guid").GetString()!, a.GetProperty("stale").GetBoolean()))
					   .ToArray();
		AssetList.ItemsSource = rows;
		SortAssetRows();
	}
	private void AssetSelected(object sender, SelectionChangedEventArgs e)
	{
		if (!ready || AssetList.SelectedItem is not AssetRow { Directory : false } row)
			return;
		inspectedAsset = row.Path;
		componentFilter = "";
		propertiesKey = "";
		try
		{
			using var result = native.Call("assetProperties", row.Path);
			Properties.Children.Clear();
			propertyEditors.Clear();
			assetEditors.Clear();
			assetSavedValues.Clear();
			Properties.Children.Add(new TextBlock { Text = row.Name, Margin = new Thickness(8),
													FontWeight = FontWeights.SemiBold });
			inspectedAssetVersion = lastAssetVersion;
			Properties.Children.Add(PropertyHeading());
			if (row.Type == "Scene")
			{
				var open = new Button { Content = "Open Scene", HorizontalAlignment = HorizontalAlignment.Left };
				open.Click += (_, _) => OpenScenePath(row.Path);
				Properties.Children.Add(open);
			}
			foreach (var field in result.RootElement.GetProperty("fields").EnumerateArray())
			{
				string key = field.GetProperty("key").GetString()!,
					   value = field.GetProperty("value").GetString()!;
				var propertyRow = PropertyGrid();
				propertyRow.Children.Add(new TextBlock { Text = key,
														Margin = new Thickness(6, 5, 6, 1),
														Foreground = Brushes.SlateGray, TextTrimming = TextTrimming.CharacterEllipsis, ToolTip = key });
				var text =
					new TextBox { Text = value, Tag = value,
								  IsReadOnly = field.TryGetProperty("readOnly", out var readOnly) &&
											   readOnly.GetBoolean(),
								  Margin = new Thickness(6, 0, 6, 2) };
				void Commit()
				{
					if (text.Text != (string?)text.Tag)
					{
						Execute("assetProperty", row.Path, key, text.Text);
						text.Tag = text.Text;
					}
				}
				text.LostKeyboardFocus += (_, _) => Commit();
				text.KeyDown += (_, args) =>
				{
					if (args.Key == Key.Enter)
					{
						Commit();
						args.Handled = true;
					}
				};
				var saved = new TextBlock { Text = field.TryGetProperty("saved", out var baseline) ? baseline.GetString() : value,
					Foreground = Brushes.SlateGray, VerticalAlignment = VerticalAlignment.Center, TextTrimming = TextTrimming.CharacterEllipsis };
				Grid.SetColumn(saved, 1); Grid.SetColumn(text, 2);
				assetSavedValues[key] = saved;
				propertyRow.Children.Add(saved); propertyRow.Children.Add(text);
				var live = new TextBlock { Text = "—", Foreground = Brushes.SlateGray, ToolTip = "Source descriptions have no live runtime field value." };
				Grid.SetColumn(live, 3); propertyRow.Children.Add(live);
				Properties.Children.Add(propertyRow);
				assetEditors[key] = text;
			}
			if (result.RootElement.GetProperty("fields").GetArrayLength() == 0)
				Properties.Children.Add(
					new TextBlock { Text = "Source file. Open it in its authoring application, " +
										   "or compile its .asset description.",
									TextWrapping = TextWrapping.Wrap, Margin = new Thickness(8) });
		}
		catch (Exception exception)
		{
			ShowError(exception);
		}
	}
	private void RefreshAssetValues()
	{
		using var result = native.Call("assetProperties", inspectedAsset);
		foreach (var field in result.RootElement.GetProperty("fields").EnumerateArray())
		{
			string key = field.GetProperty("key").GetString()!,
				   value = field.GetProperty("value").GetString()!;
			if (assetSavedValues.TryGetValue(key, out var saved)) saved.Text = field.TryGetProperty("saved", out var baseline) ? baseline.GetString() : value;
			if (assetEditors.TryGetValue(key, out var text) && !text.IsKeyboardFocusWithin)
			{
				text.Text = value;
				text.Tag = value;
			}
		}
	}
	private void AssetDoubleClick(object sender, MouseButtonEventArgs e)
	{
		if (e.OriginalSource is not DependencyObject origin ||
			ItemsControl.ContainerFromElement(AssetList, origin) is not ListViewItem { DataContext: AssetRow row })
			return;
		if (row.Directory)
		{
			folder = row.Path;
			RefreshAssetsCore();
		}
		else if (Path.GetExtension(row.Path) == ".bin")
			return;
		else if (row.Type == "Scene")
			OpenScenePath(row.Path);
		else
			Process.Start(new ProcessStartInfo(row.Path) { UseShellExecute = true });
	}
	private void AssetMouseMove(object sender, MouseEventArgs e)
	{
		if (e.LeftButton != MouseButtonState.Pressed || assetDragRow is not { Directory: false } row)
			return;
		var point = e.GetPosition(AssetList);
		if (Math.Abs(point.X - assetDragStart.X) < SystemParameters.MinimumHorizontalDragDistance &&
			Math.Abs(point.Y - assetDragStart.Y) < SystemParameters.MinimumVerticalDragDistance)
			return;
		assetDragRow = null;
		var data = new DataObject(DataFormats.FileDrop, new[] { row.Path });
		data.SetData("Frost.Asset", row.Path);
		DragDrop.DoDragDrop(AssetList, data, DragDropEffects.Copy | DragDropEffects.Link);
		e.Handled = true;
	}
	private void AssetMouseDown(object sender, MouseButtonEventArgs e)
	{
		assetDragRow = null;
		if (e.ClickCount != 1 || e.OriginalSource is not DependencyObject origin)
			return;
		var container = ItemsControl.ContainerFromElement(AssetList, origin) as ListViewItem;
		if (container?.DataContext is AssetRow { Directory: false } row)
		{
			assetDragRow = row;
			assetDragStart = e.GetPosition(AssetList);
		}
	}
	private void AssetMouseUp(object sender, MouseButtonEventArgs e) => assetDragRow = null;
	private void SortAssetRows()
	{
		var view = CollectionViewSource.GetDefaultView(AssetList.ItemsSource);
		if (view == null) return;
		using (view.DeferRefresh())
		{
			view.SortDescriptions.Clear();
			view.SortDescriptions.Add(new SortDescription("Directory", ListSortDirection.Descending));
			view.SortDescriptions.Add(new SortDescription(assetSortProperty, assetSortDirection));
		}
	}
	private void AssetSort(object sender, RoutedEventArgs e)
	{
		assetDragRow = null;
		if (e.OriginalSource is not GridViewColumnHeader header || header.Column?.Header is not string name)
			return;
		assetSortDirection = assetSortProperty == name && assetSortDirection == ListSortDirection.Ascending
			? ListSortDirection.Descending : ListSortDirection.Ascending;
		assetSortProperty = name;
		SortAssetRows();
	}
	private void AssetUp(object sender, RoutedEventArgs e)
	{
		if (string.Equals(Path.GetFullPath(folder), Path.GetFullPath(projectRoot),
			StringComparison.OrdinalIgnoreCase))
			return;
		folder = string.Equals(Path.GetFullPath(folder), Path.GetFullPath(sourceRoot),
			StringComparison.OrdinalIgnoreCase) ||
			string.Equals(Path.GetFullPath(folder), Path.GetFullPath(runtimeRoot),
			StringComparison.OrdinalIgnoreCase)
			? projectRoot : Path.GetDirectoryName(folder) ?? projectRoot;
		RefreshAssetsCore();
	}
	private string AuthoringFolder => folder == projectRoot ? sourceRoot : folder;
	private void AssetSearchChanged(object sender, TextChangedEventArgs e)
	{
		if (ready)
		{
			assetSearchTimer.Stop();
			assetSearchTimer.Start();
		}
	}
	private void RefreshAssets(object sender, RoutedEventArgs e)
	{
		Execute("rescan");
		RefreshAssetsCore();
	}
	private void ImportAssets(object sender, RoutedEventArgs e)
	{
		var dialog = new OpenFileDialog { Multiselect = true, Title = "Import asset source files" };
		if (dialog.ShowDialog(this) == true)
		{
			Execute("import", new[] { AuthoringFolder }.Concat(dialog.FileNames).ToArray());
			RefreshAssetsCore();
		}
	}
	private void AssetFilesDrop(object sender, DragEventArgs e)
	{
		if (!e.Data.GetDataPresent("Frost.Asset") && e.Data.GetData(DataFormats.FileDrop) is string[] files)
		{
			Execute("import", new[] { AuthoringFolder }.Concat(files).ToArray());
			RefreshAssetsCore();
		}
		e.Handled = true;
	}
	private void AssetFilesDragOver(object sender, DragEventArgs e)
	{
		e.Effects = !e.Data.GetDataPresent("Frost.Asset") && e.Data.GetDataPresent(DataFormats.FileDrop)
			? DragDropEffects.Copy : DragDropEffects.None;
		e.Handled = true;
	}
	private void NewFolder(object sender, RoutedEventArgs e)
	{
		string? name = Prompt("New folder", "Name", "New Folder");
		if (name != null)
		{
			Execute("newFolder", AuthoringFolder, name);
			RefreshAssetsCore();
		}
	}
	private void RenameAsset(object sender, RoutedEventArgs e)
	{
		if (AssetList.SelectedItem is not AssetRow row)
			return;
		string? name = Prompt("Rename asset", "Name", row.Name);
		if (name != null)
		{
			Execute("renameAsset", row.Path, name);
			RefreshAssetsCore();
		}
	}
	private void DeleteAsset(object sender, RoutedEventArgs e)
	{
		if (AssetList.SelectedItem is not AssetRow row)
			return;
		if (MessageBox.Show(this, $"Delete {row.Name}? This can be undone.", "Delete asset",
							MessageBoxButton.YesNo,
							MessageBoxImage.Question) == MessageBoxResult.Yes)
		{
			Execute("deleteAsset", row.Path);
			inspectedAsset = "";
			RefreshAssetsCore();
		}
	}
	private void CompileAsset(object sender, RoutedEventArgs e)
	{
		ShowPanel("output");
		Execute("compile", AssetList.SelectedItem is AssetRow row ? row.Path : AuthoringFolder);
	}
	private void RecompileAsset(object sender, RoutedEventArgs e)
	{
		ShowPanel("output");
		Execute("recompile", AssetList.SelectedItem is AssetRow row ? row.Path : AuthoringFolder);
	}
	private void CompileAllAssets(object sender, RoutedEventArgs e)
	{
		ShowPanel("output");
		Execute("compileAll");
	}
	private void RecompileAllAssets(object sender, RoutedEventArgs e)
	{
		ShowPanel("output");
		Execute("recompileAll");
	}
	private void AssetRightMouseDown(object sender, MouseButtonEventArgs e)
	{
		assetDragRow = null;
		if (e.OriginalSource is not DependencyObject origin) return;
		if (ItemsControl.ContainerFromElement(AssetList, origin) is ListViewItem item)
		{
			item.IsSelected = true;
			item.Focus();
		}
		else AssetList.SelectedItem = null;
	}
	private void RefreshOutput()
	{
		using var result = native.Call("logs", lastLogId.ToString(CultureInfo.InvariantCulture));
		var text = new StringBuilder();
		foreach (var entry in result.RootElement.GetProperty("entries").EnumerateArray())
			text.Append('[').Append(entry.GetProperty("level").GetString()).Append("] ")
				.AppendLine(entry.GetProperty("message").GetString());
		lastLogId = result.RootElement.GetProperty("next").GetUInt64();
		if (OutputText.Text.Length > 400000) OutputText.Text = OutputText.Text[^200000..];
		OutputText.AppendText(text.ToString());
		if (FollowOutput.IsChecked == true) OutputText.ScrollToEnd();
	}
	private void ClearOutput(object sender, RoutedEventArgs e) => OutputText.Clear();
	private void ShowOutput(object sender, RoutedEventArgs e) => ShowPanel("output");
	private void ShowInExplorer(object sender, RoutedEventArgs e)
	{
		if (AssetList.SelectedItem is AssetRow row)
			Process.Start(new ProcessStartInfo(
				"explorer.exe", "/select,\"" + row.Path + "\"") { UseShellExecute = true });
	}
	private void ViewportDragOver(object sender, DragEventArgs e)
	{
		e.Effects = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy
																: DragDropEffects.None;
		e.Handled = true;
	}
	private void ViewportDrop(object sender, DragEventArgs e)
	{
		if (e.Data.GetData(DataFormats.FileDrop) is string[] files && files.Length > 0)
		{
			Point point = e.GetPosition(ViewportContainer);
			var dpi = VisualTreeHelper.GetDpi(ViewportContainer);
			Execute("place", files[0], point.X * dpi.DpiScaleX, point.Y * dpi.DpiScaleY);
		}
		e.Handled = true;
	}

	private bool ConfirmDiscard()
	{
		if (state.ValueKind == JsonValueKind.Undefined || !state.GetProperty("dirty").GetBoolean())
			return true;
		var answer = MessageBox.Show(this, "Save changes before continuing?", "Unsaved changes",
									 MessageBoxButton.YesNoCancel, MessageBoxImage.Question);
		if (answer == MessageBoxResult.Cancel)
			return false;
		if (answer == MessageBoxResult.Yes && !SaveChanges(all: true))
			return false;
		return true;
	}
	private void NewScene(object sender, RoutedEventArgs e)
	{
		if (!ConfirmDiscard())
			return;
		inspectedAsset = "";
		Execute("newScene", "");
	}
	private void OpenScene(object sender, RoutedEventArgs e)
	{
		var dialog = new OpenFileDialog { Filter = "Scene source (*.asset)|*.asset",
										  InitialDirectory = sourceRoot };
		if (dialog.ShowDialog(this) == true)
			OpenScenePath(dialog.FileName);
	}
	private void OpenScenePath(string path)
	{
		if (ConfirmDiscard())
		{
			inspectedAsset = "";
			componentFilter = "";
			Execute("openScene", path);
		}
	}
	private void Save(object sender, RoutedEventArgs e) => Execute("save");
	private void SaveAs(object sender, RoutedEventArgs e) => Execute("saveAs");
	private bool SaveChanges(bool all = false, bool saveAs = false)
	{
		try
		{
			bool untitled = state.GetProperty("untitled").GetBoolean();
			if (saveAs || (untitled && (all || Path.GetExtension(inspectedAsset) != ".asset")))
			{
				var dialog = new SaveFileDialog { Filter = "Scene source (*.asset)|*.asset",
					InitialDirectory = sourceRoot, FileName = untitled ? "scene.asset" : SceneTitle.Text };
				if (dialog.ShowDialog(this) != true) return false;
				using var result = native.Call("saveAsPath", dialog.FileName, all ? "1" : "0");
				RefreshAssetsCore();
			}
			else
			{
				using var result = native.Call(all ? "saveAll" : "save");
			}
			RefreshState();
			return true;
		}
		catch (Exception exception)
		{
			ShowError(exception);
			return false;
		}
	}
	private void SaveAll(object sender, RoutedEventArgs e) => Execute("saveAll");
	private void SavePrefab(object sender, RoutedEventArgs e)
	{
		var dialog = new SaveFileDialog { Filter = "Prefab scene source (*.asset)|*.asset",
										  InitialDirectory = AuthoringFolder, FileName = "entity.asset" };
		if (dialog.ShowDialog(this) == true)
		{
			Execute("savePrefab", dialog.FileName);
			RefreshAssetsCore();
		}
	}
	private void Exit(object sender, RoutedEventArgs e) => Close();
	private void Undo(object sender, RoutedEventArgs e) => Execute("undo");
	private void Redo(object sender, RoutedEventArgs e) => Execute("redo");
	private void Duplicate(object sender, RoutedEventArgs e) => Execute("duplicate");
	private void CreateEntity(object sender, RoutedEventArgs e)
	{
		inspectedAsset = "";
		Execute("create");
	}
	private void DeleteEntity(object sender, RoutedEventArgs e)
	{
		string folder = state.GetProperty("selectedFolder").GetString()!;
		if (folder.Length != 0) Execute("folderDelete", folder); else Execute("delete");
	}
	private void SelectAll(object sender, RoutedEventArgs e)
	{
		inspectedAsset = "";
		Execute("selectAll");
	}
	private void Unparent(object sender, RoutedEventArgs e) => Execute("unparent");
	private void FocusSelection(object sender, RoutedEventArgs e) => Execute("focus");
	private void RenameEntity(object sender, RoutedEventArgs e)
	{
		string folder = state.GetProperty("selectedFolder").GetString()!;
		if (folder.Length != 0) { RenameSceneFolder(folder); return; }
		if (state.GetProperty("selected").GetArrayLength() != 1)
			return;
		string? name = Prompt("Rename entity", "Name",
							  state.GetProperty("selectionName").GetString() ?? "Entity");
		if (name != null)
			Execute("rename", name);
	}
	private void EditOpened(object sender, RoutedEventArgs e)
	{
		RefreshState();
		HistoryMenu.Items.Clear();
		int cursor = state.GetProperty("cursor").GetInt32(), index = 0;
		foreach (var command in state.GetProperty("history").EnumerateArray())
		{
			int target = ++index;
			var item = new MenuItem { Header = command.GetString(), IsCheckable = true,
									  IsChecked = target <= cursor,
									  ToolTip = target <= cursor ? "Undo back to this point"
																 : "Redo through this point" };
			item.Click += (_, _) => Execute("history", target <= cursor ? target - 1 : target);
			HistoryMenu.Items.Add(item);
		}
		HistoryMenu.IsEnabled = index > 0;
	}
	private void ModeChanged(object sender, SelectionChangedEventArgs e)
	{
		if (ready && !refreshing)
		{
			Execute("mode", ModeBox.SelectedIndex);
			if (ModeBox.SelectedIndex == 1)
				Dispatcher.BeginInvoke(viewport.FocusInput, DispatcherPriority.Input);
		}
	}
	private void Play(object sender, RoutedEventArgs e)
	{
		Execute("play");
		if (ModeBox.SelectedIndex == 1)
			Dispatcher.BeginInvoke(viewport.FocusInput, DispatcherPriority.Input);
	}
	private void Stop(object sender, RoutedEventArgs e) => Execute("stop");
	private void ToolChanged(object sender, SelectionChangedEventArgs e)
	{
		if (!ready)
			return;
		SpaceBox.IsEnabled = ToolBox.SelectedIndex != 2;
		if (ToolBox.SelectedIndex == 2)
			SpaceBox.SelectedIndex = 1;
		Execute("tool", ToolBox.SelectedIndex);
	}
	private void SpaceChanged(object sender, SelectionChangedEventArgs e)
	{
		if (ready)
			Execute("space", SpaceBox.SelectedIndex);
	}
	private void SnapChanged(object sender, RoutedEventArgs e)
	{
		if (ready &&
			double.TryParse(SnapValue.Text, NumberStyles.Float, CultureInfo.InvariantCulture,
							out double value) &&
			value > 0)
			Execute("snap", SnapBox.IsChecked == true ? "1" : "0", value);
	}
	private void BoundsChanged(object sender,
							   RoutedEventArgs e) => Execute("bounds",
															 BoundsItem.IsChecked ? "1" : "0");
	private void ShowPanel(string id)
	{
		var panel =
			Docking.Layout.Descendents().OfType<LayoutAnchorable>().First(p => p.ContentId == id);
		panel.Show();
		panel.IsActive = true;
	}
	private void ApplySettings(EditorSettings next)
	{
		using var result = native.Call("cameraSettings",
			next.CameraSpeed.ToString("R", CultureInfo.InvariantCulture),
			next.CameraBoost.ToString("R", CultureInfo.InvariantCulture),
			next.CameraSensitivity.ToString("R", CultureInfo.InvariantCulture));
		settings = next;
	}
	private void RestoreSettings()
	{
		try
		{
			if (File.Exists(settingsFile))
			{
				var saved = JsonSerializer.Deserialize<EditorSettings>(File.ReadAllText(settingsFile));
				if (saved?.IsValid == true)
					settings = saved;
			}
		}
		catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or JsonException)
		{
			Status.Text = "Settings reset: " + exception.Message;
		}
		ApplySettings(settings);
	}
	private void ShowSettings(object sender, RoutedEventArgs e)
	{
		var dialog = new SettingsWindow(settings) { Owner = this };
		if (dialog.ShowDialog() != true)
			return;
		try
		{
			Directory.CreateDirectory(Path.GetDirectoryName(settingsFile)!);
			File.WriteAllText(settingsFile, JsonSerializer.Serialize(dialog.Settings,
				new JsonSerializerOptions { WriteIndented = true }));
			ApplySettings(dialog.Settings);
		}
		catch (Exception exception)
		{
			ShowError(exception);
		}
	}
	private void ShowScene(object sender, RoutedEventArgs e) => ShowPanel("scene");
	private void ShowProperties(object sender, RoutedEventArgs e) => ShowPanel("properties");
	private void ShowAssets(object sender, RoutedEventArgs e) => ShowPanel("assets");
	private string SerializeLayout()
	{
		using var writer = new StringWriter(CultureInfo.InvariantCulture);
		new XmlLayoutSerializer(Docking).Serialize(writer);
		return writer.ToString();
	}
	private void ReadLayout(string xml)
	{
		// Preserve existing docking while adding Output below the viewport to older layouts.
		var document = XDocument.Parse(xml);
		if (!document.Descendants().Any(e => (string?)e.Attribute("ContentId") == "output"))
		{
			var viewport = document.Descendants().FirstOrDefault(e => (string?)e.Attribute("ContentId") == "viewport");
			var pane = viewport?.Parent;
			var initial = XDocument.Parse(initialLayout);
			var outputPane = initial.Descendants().First(e => (string?)e.Attribute("ContentId") == "output").Parent!;
			if (pane != null)
			{
				var center = new XElement(pane.Name.Namespace + "LayoutPanel", new XAttribute("Orientation", "Vertical"));
				pane.ReplaceWith(center);
				center.Add(pane, new XElement(outputPane));
				xml = document.ToString();
			}
		}
		var serializer = new XmlLayoutSerializer(Docking);
		serializer.LayoutSerializationCallback += (_, e) =>
		{
			if (panelContent.TryGetValue(e.Model.ContentId, out var control))
				e.Content = control;
			else
				e.Cancel = true;
		};
		using var reader = new StringReader(xml);
		serializer.Deserialize(reader);
		sceneViewDocument = Docking.Layout.Descendents().OfType<LayoutDocument>().FirstOrDefault(p => p.ContentId == "viewport");
	}
	private void RestoreLayout()
	{
		if (!File.Exists(layoutFile))
			return;
		try
		{
			ReadLayout(File.ReadAllText(layoutFile));
			string windowFile = Path.ChangeExtension(layoutFile, ".window");
			if (!File.Exists(windowFile))
				return;
			var values = File.ReadAllLines(windowFile)
							 .Select(s => double.Parse(s, CultureInfo.InvariantCulture))
							 .ToArray();
			if (values.Length < 5)
				return;
			Left = Math.Clamp(values[0], SystemParameters.VirtualScreenLeft,
							  SystemParameters.VirtualScreenLeft +
								  SystemParameters.VirtualScreenWidth - 100);
			Top = Math.Clamp(values[1], SystemParameters.VirtualScreenTop,
							 SystemParameters.VirtualScreenTop +
								 SystemParameters.VirtualScreenHeight - 100);
			Width = Math.Max(MinWidth, values[2]);
			Height = Math.Max(MinHeight, values[3]);
			WindowState = values[4] == 1 ? WindowState.Maximized : WindowState.Normal;
		}
		catch (Exception exception) when (exception is IOException or XmlException or
											  FormatException or InvalidOperationException)
		{
			Status.Text = "Layout reset: " + exception.Message;
		}
	}
	private void ResetLayout(object sender, RoutedEventArgs e) => ReadLayout(initialLayout);
	private void OnClosing(object? sender, CancelEventArgs e)
	{
		if (!ready)
			return;
		using (var result = native.Call("canClose"))
		{
			if (result.RootElement.GetProperty("busy").GetBoolean())
			{
				closeRequested = true;
				e.Cancel = true;
				return;
			}
		}
		if (!ConfirmDiscard())
		{
			e.Cancel = true;
			return;
		}
		closing = true;
		using (native.Call("cancelCompile")) { }
		timer.Stop();
		sourceWatcher?.Dispose(); externalRefreshTimer.Stop(); assetSearchTimer.Stop(); sceneSearchTimer.Stop();
		try
		{
			Directory.CreateDirectory(Path.GetDirectoryName(layoutFile)!);
			File.WriteAllText(layoutFile, SerializeLayout());
			var rect = RestoreBounds;
			File.WriteAllLines(Path.ChangeExtension(layoutFile, ".window"),
							   new[] { rect.Left, rect.Top, rect.Width, rect.Height,
									   WindowState == WindowState.Maximized ? 1.0 : 0.0 }
								   .Select(v => v.ToString(CultureInfo.InvariantCulture)));
		}
		catch (IOException exception)
		{
			MessageBox.Show(this, exception.Message, "Save editor layout");
		}
		ready = false;
		viewport.Detach();
	}
	private void OnKeyDown(object sender, KeyEventArgs e)
	{
		if (viewport.CaptureKeyboard) return;
		if (!ready)
			return;
		bool control = Keyboard.Modifiers.HasFlag(ModifierKeys.Control),
			 shift = Keyboard.Modifiers.HasFlag(ModifierKeys.Shift);
		if (e.OriginalSource is TextBox)
		{
			if (!control || e.Key is not(Key.S or Key.O or Key.N))
				return;
			Keyboard.ClearFocus();
		}
		Action? action =
			e.Key switch { Key.S when control &&shift => () => SaveAs(this, e),
						   Key.S when control => () => Save(this, e),
						   Key.N when control => () => NewScene(this, e),
						   Key.O when control => () => OpenScene(this, e),
						   Key.Z when control => () => Execute(shift ? "redo" : "undo"),
						   Key.Y when control => () => Execute("redo"),
						   Key.D when control => () => Execute("duplicate"),
						   Key.A when control => () => Execute("selectAll"),
						   Key.Delete => () => Execute("delete"),
						   Key.F2 => () => RenameEntity(this, e),
						   Key.F => () => Execute("focus"),
						   _ => null };
		if (action != null)
		{
			action();
			e.Handled = true;
		}
	}
	private static string? Prompt(string title, string label, string value)
	{
		var window = new Window { Title = title,
								  Width = 380,
								  Height = 150,
								  ResizeMode = ResizeMode.NoResize,
								  WindowStartupLocation = WindowStartupLocation.CenterOwner,
								  Owner = Application.Current.MainWindow };
		var panel = new StackPanel { Margin = new Thickness(12) };
		panel.Children.Add(new TextBlock { Text = label });
		var text = new TextBox { Text = value, Margin = new Thickness(0, 5, 0, 8) };
		panel.Children.Add(text);
		var button = new Button { Content = "OK", IsDefault = true,
								  HorizontalAlignment = HorizontalAlignment.Right, MinWidth = 70 };
		button.Click += (_, _) =>
		{
			if (!string.IsNullOrWhiteSpace(text.Text))
				window.DialogResult = true;
		};
		panel.Children.Add(button);
		window.Content = panel;
		window.Loaded += (_, _) =>
		{
			text.Focus();
			text.SelectAll();
		};
		return window.ShowDialog() == true ? text.Text.Trim() : null;
	}
	private void ShowControls(object sender, RoutedEventArgs e) => MessageBox.Show(
		this,
		"Viewport: right mouse + WASD to fly; Q/E down/up; Shift to move faster.\nF focuses " +
		"selection. Ctrl-click adds to selection.\nW/E/R choose move/rotate/scale. Drag an axis " +
		"to transform.\nDrag entities in Scene to parent them. Drag mesh or prefab assets into " +
		"the viewport.\nCtrl+S saves authored changes; Ctrl+Z / Ctrl+Y undo and redo.\nCustom " +
		"components marked live only are not supported by the current scene compiler.",
		"Editor controls");
	private void ShowAbout(object sender, RoutedEventArgs e) =>
		MessageBox.Show(this,
						"Frostfall Editor\nOptional scene and asset authoring tools.\nC++ / WPF " +
						"· AvalonDock\nCopyright 2026–2027 Marcus Nesse Madland",
						"About Frostfall Editor");
}
