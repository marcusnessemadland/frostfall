using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Windows;

namespace Frost.Editor;

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct Bridge
{
	public nint Context;
	public delegate *unmanaged[Cdecl]<nint, byte *, byte *> Request;
	public delegate *unmanaged[Cdecl]<nint, double, uint> Tick;
	public nint Window;
}

internal sealed unsafe class Native
{
	private readonly Bridge bridge;
	public nint Window => bridge.Window;
	public Native(nint address) => bridge = Marshal.PtrToStructure<Bridge>(address);
	public JsonDocument Call(string action, params string[] arguments)
	{
		string request =
			string.Join('\n', new[] { action }.Concat(arguments).Select(Uri.EscapeDataString));
		byte[] bytes = Encoding.UTF8.GetBytes(request + '\0');
		fixed(byte *text = bytes)
		{
			var response = bridge.Request(bridge.Context, text);
			string json = Marshal.PtrToStringUTF8((nint)response) ?? "{}";
			var document = JsonDocument.Parse(json);
			if (document.RootElement.TryGetProperty("error", out var error))
			{
				string message = error.GetString() ?? "Editor operation failed.";
				document.Dispose();
				throw new InvalidOperationException(message);
			}
			return document;
		}
	}
	public uint Tick(double delta) => bridge.Tick(bridge.Context, delta);
}

public static class Entry
{
	[UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
	public static int Run(nint bridge)
	{
		try
		{
			var app = new Application { ShutdownMode = ShutdownMode.OnMainWindowClose };
			app.DispatcherUnhandledException += (_, e) =>
			{
				MessageBox.Show(e.Exception.Message, "Frostfall Editor", MessageBoxButton.OK,
								MessageBoxImage.Error);
				e.Handled = true;
			};
			return app.Run(new EditorWindow(new Native(bridge)));
		}
		catch (Exception exception)
		{
			System.IO.File.WriteAllText(
				System.IO.Path.Combine(AppContext.BaseDirectory, "editor-error.log"),
				exception.ToString());
			MessageBox.Show(exception.ToString(), "Frostfall Editor startup", MessageBoxButton.OK,
							MessageBoxImage.Error);
			return 1;
		}
	}
}
