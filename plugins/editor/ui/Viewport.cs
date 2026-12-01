using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Interop;
using System.Windows.Input;

namespace Frost.Editor;

internal sealed class Viewport : HwndHost
{
	private readonly Native native;
	private readonly Action<string, string[]> command;
	private nint window;
	private nint oldStyle;
	private DropTarget? dropTarget;
	private bool pointerPending, pointerEditing;
	private char highSurrogate;
	internal uint InputCapture { get; set; }
	internal bool CaptureKeyboard => window != 0 && GetFocus() == window && (InputCapture & 2) != 0;
	private int pointerX, pointerY;
	internal void FlushPointer()
	{
		if (!pointerPending) return;
		pointerPending = false;
		command("pointerMove", new[] { pointerX.ToString(), pointerY.ToString() });
	}
	public Viewport(Native native, Action<string, string[]> command)
	{
		this.native = native;
		this.command = command;
		Focusable = true;
	}
	protected override HandleRef BuildWindowCore(HandleRef parent)
	{
		window = native.Window;
		oldStyle = GetWindowLongPtr(window, -16);
		SetWindowLongPtr(window, -16,
						 (nint)(((long)oldStyle & ~0x80CF0000L) | 0x40000000L | 0x10000000L));
		SetParent(window, parent.Handle);
		ShowWindow(window, 5);
		dropTarget = new DropTarget(window, command);
		RevokeDragDrop(window);
		int registered = RegisterDragDrop(window, dropTarget);
		if (registered < 0 && registered != unchecked((int)0x80040101))
			Marshal.ThrowExceptionForHR(registered);
		return new HandleRef(this, window);
	}
	public void Detach()
	{
		if (window == 0)
			return;
		RevokeDragDrop(window);
		dropTarget = null;
		ShowWindow(window, 0);
		SetParent(window, 0);
		SetWindowLongPtr(window, -16, oldStyle);
		window = 0;
	}
	protected override void DestroyWindowCore(HandleRef hwnd) => Detach();
	internal void FocusInput()
	{
		Focus();
		if (window != 0)
			SetFocus(window);
	}
	private void TextInput(char character)
	{
		if (char.IsControl(character)) return;
		if (char.IsHighSurrogate(character)) { highSurrogate = character; return; }
		string text;
		if (char.IsLowSurrogate(character))
		{
			if (highSurrogate == '\0') return;
			text = new string(new[] { highSurrogate, character });
		}
		else { text = character.ToString(); }
		highSurrogate = '\0';
		using var result = native.Call("textInput", text);
	}
	protected override bool TranslateCharCore(ref MSG msg, ModifierKeys modifiers)
	{
		if (CaptureKeyboard && msg.message == 0x0102)
		{
			TextInput((char)msg.wParam);
			return true;
		}
		return base.TranslateCharCore(ref msg, modifiers);
	}
	protected override nint WndProc(nint hwnd, int msg, nint wParam, nint lParam, ref bool handled)
	{
		int x = (short)((long)lParam & 0xffff), y = (short)(((long)lParam >> 16) & 0xffff);
		switch (msg)
		{
		case 0x0008:
			highSurrogate = '\0';
			break;
		case 0x0102:
			if (CaptureKeyboard)
			{
				TextInput((char)wParam);
				handled = true;
				return 0;
			}
			break;
		case 0x0201:
			SetFocus(hwnd);
			if ((InputCapture & 1) != 0) break;
			pointerEditing = true;
			SetCapture(hwnd);
			command("pointerDown",
					new[] { x.ToString(), y.ToString(), ((long)wParam & 8) != 0 ? "1" : "0" });
			break;
		case 0x0200:
			pointerPending = true; pointerX = x; pointerY = y;
			break;
		case 0x02A3:
			if (!pointerEditing) { pointerPending = true; pointerX = pointerY = -1; }
			break;
		case 0x0204:
			SetFocus(hwnd);
			break;
		case 0x0202:
			if (!pointerEditing) break;
			pointerEditing = false;
			FlushPointer();
			command("pointerUp", new[] { x.ToString(), y.ToString() });
			ReleaseCapture();
			break;
		case 0x0100:
			if (CaptureKeyboard) break;
			bool control = (GetKeyState(0x11) & 0x8000) != 0;
			bool shift = (GetKeyState(0x10) & 0x8000) != 0;
			string? action = (int)wParam switch { 0x53 when control => shift ? "saveAs" : "save",
												  0x5a when control => shift ? "redo" : "undo",
												  0x59 when control => "redo",
												  0x44 when control => "duplicate",
												  0x41 when control => "selectAll",
												  0x2e => "delete",
												  0x46 => "focus",
												  0x1b => "cancelDrag",
												  0x57 when (GetKeyState(0x02) & 0x8000) ==
													  0 => "translate",
												  0x45 when (GetKeyState(0x02) & 0x8000) ==
													  0 => "rotate",
												  0x52 when (GetKeyState(0x02) & 0x8000) ==
													  0 => "scale",
												  _ => null };
			if (action != null)
			{
				command(action, Array.Empty<string>());
				handled = true;
			}
			break;
		case 0x0215:
			pointerPending = false;
			// SDL and HwndHost can transfer capture back to this same viewport.
			if (lParam != hwnd && pointerEditing)
			{
				pointerEditing = false;
				command("cancelDrag", Array.Empty<string>());
			}
			break;
		}
		return base.WndProc(hwnd, msg, wParam, lParam, ref handled);
	}
	[DllImport("user32.dll")]
	private static extern nint SetParent(nint child, nint parent);
	[DllImport("user32.dll", EntryPoint = "GetWindowLongPtrW")]
	private static extern nint GetWindowLongPtr(nint hwnd, int index);
	[DllImport("user32.dll", EntryPoint = "SetWindowLongPtrW")]
	private static extern nint SetWindowLongPtr(nint hwnd, int index, nint value);
	[DllImport("user32.dll")]
	private static extern bool ShowWindow(nint hwnd, int command);
	[DllImport("user32.dll")]
	private static extern nint GetFocus();
	[DllImport("user32.dll")]
	private static extern nint SetFocus(nint hwnd);
	[DllImport("user32.dll")]
	private static extern nint SetCapture(nint hwnd);
	[DllImport("user32.dll")]
	private static extern bool ReleaseCapture();
	[DllImport("user32.dll")]
	private static extern short GetKeyState(int key);
	[DllImport("ole32.dll")]
	private static extern int RegisterDragDrop(
		nint window, [MarshalAs(UnmanagedType.Interface)] IDropTarget target);
	[DllImport("ole32.dll")]
	private static extern int RevokeDragDrop(nint window);

	[ComVisible(true), Guid("00000122-0000-0000-C000-000000000046"),
	 InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
	private interface IDropTarget
	{
		[PreserveSig]
		int DragEnter([MarshalAs(UnmanagedType.Interface)] System.Runtime.InteropServices.ComTypes
						  .IDataObject data,
					  uint keys, long point, ref uint effect);
		[PreserveSig]
		int DragOver(uint keys, long point, ref uint effect);
		[PreserveSig]
		int DragLeave();
		[PreserveSig]
		int Drop([MarshalAs(UnmanagedType.Interface)] System.Runtime.InteropServices.ComTypes
					 .IDataObject data,
				 uint keys, long point, ref uint effect);
	}
	[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
	private sealed class DropTarget : IDropTarget
	{
		private readonly nint window;
		private readonly Action<string, string[]> command;
		public DropTarget(nint window, Action<string, string[]> command)
		{
			this.window = window;
			this.command = command;
		}
		public int DragEnter(System.Runtime.InteropServices.ComTypes.IDataObject data, uint keys,
							 long point, ref uint effect)
		{
			effect = HasFiles(data) ? 1u : 0u;
			return 0;
		}
		public int DragOver(uint keys, long point, ref uint effect)
		{
			effect &= 1u;
			return 0;
		}
		public int DragLeave() => 0;
		public int Drop(System.Runtime.InteropServices.ComTypes.IDataObject data, uint keys,
						long point, ref uint effect)
		{
			var format = FileFormat();
			if (!HasFiles(data))
			{
				effect = 0;
				return 0;
			}
			data.GetData(ref format, out var medium);
			try
			{
				uint size = DragQueryFile(medium.unionmember, 0, null, 0);
				var name = new System.Text.StringBuilder((int)size + 1);
				DragQueryFile(medium.unionmember, 0, name, (uint)name.Capacity);
				var position =
					new NativePoint { X = (int)(point & 0xffffffff), Y = (int)(point >> 32) };
				ScreenToClient(window, ref position);
				command("place",
						new[] { name.ToString(), position.X.ToString(), position.Y.ToString() });
				effect = 1;
			}
			finally
			{
				ReleaseStgMedium(ref medium);
			}
			return 0;
		}
		private static System.Runtime.InteropServices.ComTypes.FORMATETC FileFormat() => new() {
			cfFormat = 15,
			dwAspect = System.Runtime.InteropServices.ComTypes.DVASPECT.DVASPECT_CONTENT,
			lindex = -1, tymed = System.Runtime.InteropServices.ComTypes.TYMED.TYMED_HGLOBAL
		};
		private static bool HasFiles(System.Runtime.InteropServices.ComTypes.IDataObject data)
		{
			var format = FileFormat();
			return data.QueryGetData(ref format) == 0;
		}
		[StructLayout(LayoutKind.Sequential)]
		private struct NativePoint
		{
			public int X, Y;
		}
		[DllImport("user32.dll")]
		private static extern bool ScreenToClient(nint window, ref NativePoint point);
		[DllImport("shell32.dll", CharSet = CharSet.Unicode)]
		private static extern uint DragQueryFile(nint drop, uint index,
												 System.Text.StringBuilder? file, uint size);
		[DllImport("ole32.dll")]
		private static extern void ReleaseStgMedium(
			ref System.Runtime.InteropServices.ComTypes.STGMEDIUM medium);
	}
}
