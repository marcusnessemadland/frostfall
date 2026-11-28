using System.Text.Json.Serialization;

namespace Frost.Editor;

internal sealed record EditorSettings
{
	public float CameraSpeed { get; init; } = 2;
	public float CameraBoost { get; init; } = 4;
	public float CameraSensitivity { get; init; } = 1;

	[JsonIgnore]
	public bool IsValid => float.IsFinite(CameraSpeed) && CameraSpeed is >= .01f and <= 1000 &&
		float.IsFinite(CameraBoost) && CameraBoost is >= 1 and <= 100 &&
		float.IsFinite(CameraSensitivity) && CameraSensitivity is >= .01f and <= 100;
}
