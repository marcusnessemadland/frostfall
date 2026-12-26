/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_ANIMATION_H_HEADER_GUARD
#define FROST_PLUGIN_ANIMATION_H_HEADER_GUARD

#include <frost/asset.h>
#include <frost/handle.h>

namespace frost
{
	constexpr uint32_t kAssetTypeSkeleton = FROST_MAKEFOURCC('S', 'K', 'E', 'L');
	constexpr uint32_t kAssetTypeAnimation = FROST_MAKEFOURCC('A', 'N', 'I', 'M');
	FROST_HANDLE(SkeletonHandle);
	FROST_HANDLE(AnimationHandle);

	/// Main-thread asset creation after plugin startup. Consumes memory on every path.
	/// An animation retains its resolved skeleton until its last reference is released.
	SkeletonHandle createSkeleton(const Memory* _memory, Error* _err = ErrorIgnore{});
	AnimationHandle createAnimation(const Memory* _memory, SkeletonHandle _skeleton
		, Error* _err = ErrorIgnore{});
	Guid getGuid(SkeletonHandle _handle);
	Guid getGuid(AnimationHandle _handle);
	void addRef(SkeletonHandle _handle);
	void addRef(AnimationHandle _handle);
	void release(SkeletonHandle _handle);
	void release(AnimationHandle _handle);

	struct AnimationPlayback
	{
		enum Enum { Loop, Once };
	};
	struct Animator;

	/// One owned main-thread playback instance. Retains its skeleton and target.
	/// Destroy before plugin shutdown. Initially displays the skeleton rest pose.
	Animator* createAnimator(SkeletonHandle _skeleton);
	void destroyAnimator(Animator* _animator);

	/// Repeating the current target and mode preserves time. Changing either
	/// starts at zero and fades from the currently displayed local pose.
	bool setAnimationTarget(Animator& _animator, AnimationHandle _clip
		, float _fadeSeconds = 0.0f, AnimationPlayback::Enum _mode = AnimationPlayback::Loop);
	/// Restart at a clip-local time in seconds, clearing any active fade.
	void restartAnimation(Animator& _animator, float _seconds = 0.0f);
	/// Nonnegative speed multiplier. Zero pauses the clip clock.
	void setAnimationRate(Animator& _animator, float _rate);
	/// True when a Once target reaches the end. Its final pose is held.
	bool isAnimationFinished(const Animator& _animator);
	void updateAnimator(Animator& _animator, float _deltaSeconds);

	/// Resolve mesh or attachment joint names once. Returns -1 if absent.
	int findSkeletonJoint(SkeletonHandle _skeleton, const char* _name);
	/// Borrowed column-major matrices in skeleton joint order, updated in place.
	struct AnimationPose
	{
		const float* matrices;
		uint16_t count;
	};
	AnimationPose getAnimationPose(const Animator& _animator);
}
#endif // FROST_PLUGIN_ANIMATION_H_HEADER_GUARD
