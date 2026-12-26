/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include <animation/plugin.h>
#include "archive.h"
#include <type_traits>
#include <ozz/animation/runtime/blending_job.h>
#include <ozz/animation/runtime/local_to_model_job.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/base/containers/vector.h>
#include <ozz/base/maths/soa_transform.h>

namespace frost
{
	template<typename T>
	struct AnimationAsset
	{
		T object;
		Guid guid;
		uint32_t refs = 1;
		SkeletonHandle skeleton;
	};

	static AllocatorI* s_allocator = NULL;
	static AnimationAsset<ozz::animation::Skeleton>* s_skeletons[256] = {};
	static AnimationAsset<ozz::animation::Animation>* s_animations[1024] = {};

	template<typename T, size_t N>
	static uint16_t createAsset(const Memory* _memory, uint32_t _type, SkeletonHandle _skeleton
		, AnimationAsset<T>* (&_slots)[N], Error* _err)
	{
		AssetHeader header;
		bool valid = _err->isOk() && NULL != s_allocator && readAssetHeader(_memory, &header, _err)
			&& header.type == _type && header.payloadVersion == 1;
		if (valid && _type == kAssetTypeAnimation)
		{
			AssetDependency dependency;
			valid = header.dependencyCount == 1 && readAssetDependency(_memory, 0, &dependency, _err)
				&& dependency.type == kAssetTypeSkeleton && isValid(getGuid(_skeleton))
				&& dependency.guid == getGuid(_skeleton);
		}
		else if (valid) { valid = header.dependencyCount == 0; }

		uint16_t idx = 0;
		while (idx < N && NULL != _slots[idx]) { ++idx; }
		if (valid && idx < N)
		{
			void* storage = alloc(s_allocator, sizeof(AnimationAsset<T>));
			if (NULL != storage)
			{
				AnimationAsset<T>* asset = FROST_PLACEMENT_NEW(storage, AnimationAsset<T>)();
				valid = readAnimationArchive(_memory, header, asset->object);
				if constexpr (std::is_same_v<T, ozz::animation::Animation>)
				{
					valid = valid && asset->object.num_tracks() == s_skeletons[_skeleton.idx]->object.num_joints();
				}
				if (valid)
				{
					asset->guid = header.guid;
					asset->skeleton = _skeleton;
					addRef(_skeleton);
					_slots[idx] = asset;
					release(_memory);
					return idx;
				}
				deleteObject(s_allocator, asset);
			}
		}
		release(_memory);
		FROST_ERROR_SET(_err, kErrorAssetHeader, "Invalid animation asset, dependency or capacity.");
		return kInvalidHandle;
	}

	SkeletonHandle createSkeleton(const Memory* _memory, Error* _err)
	{
		return { createAsset(_memory, kAssetTypeSkeleton, {}, s_skeletons, _err) };
	}

	AnimationHandle createAnimation(const Memory* _memory, SkeletonHandle _skeleton, Error* _err)
	{
		return { createAsset(_memory, kAssetTypeAnimation, _skeleton, s_animations, _err) };
	}


	Guid getGuid(SkeletonHandle _handle)
	{
		return _handle.idx < FROST_COUNTOF(s_skeletons) && NULL != s_skeletons[_handle.idx]
			? s_skeletons[_handle.idx]->guid : kInvalidGuid;
	}

	void addRef(SkeletonHandle _handle)
	{
		if (_handle.idx < FROST_COUNTOF(s_skeletons) && NULL != s_skeletons[_handle.idx])
		{
			++s_skeletons[_handle.idx]->refs;
		}
	}

	void release(SkeletonHandle _handle)
	{
		if (_handle.idx < FROST_COUNTOF(s_skeletons) && NULL != s_skeletons[_handle.idx]
			&& 0 == --s_skeletons[_handle.idx]->refs)
		{
			deleteObject(s_allocator, s_skeletons[_handle.idx]);
			s_skeletons[_handle.idx] = NULL;
		}
	}

	Guid getGuid(AnimationHandle _handle)
	{
		return _handle.idx < FROST_COUNTOF(s_animations) && NULL != s_animations[_handle.idx]
			? s_animations[_handle.idx]->guid : kInvalidGuid;
	}

	void addRef(AnimationHandle _handle)
	{
		if (_handle.idx < FROST_COUNTOF(s_animations) && NULL != s_animations[_handle.idx])
		{
			++s_animations[_handle.idx]->refs;
		}
	}

	void release(AnimationHandle _handle)
	{
		if (_handle.idx < FROST_COUNTOF(s_animations) && NULL != s_animations[_handle.idx]
			&& 0 == --s_animations[_handle.idx]->refs)
		{
			release(s_animations[_handle.idx]->skeleton);
			deleteObject(s_allocator, s_animations[_handle.idx]);
			s_animations[_handle.idx] = NULL;
		}
	}

	struct Animator
	{
		SkeletonHandle skeleton;
		AnimationHandle target;
		AnimationPlayback::Enum mode = AnimationPlayback::Loop;
		double seconds = 0;
		float rate = 1;
		float fade = 0;
		float elapsed = 0;
		ozz::animation::SamplingJob::Context context;
		ozz::vector<ozz::math::SoaTransform> locals, source, sampled;
		ozz::vector<ozz::math::Float4x4> models;
		ozz::vector<float> matrices;
	};

	void updateAnimator(Animator& _animator, float _deltaSeconds)
	{
		Animator& a = _animator;
		if (!isfinite(_deltaSeconds) || _deltaSeconds < 0) { return; }
		auto& skeleton = s_skeletons[a.skeleton.idx]->object;
		if (isValid(a.target))
		{
			auto& clip = s_animations[a.target.idx]->object;
			a.seconds += double(_deltaSeconds) * a.rate;
			a.seconds = a.mode == AnimationPlayback::Loop ? fmod(a.seconds, clip.duration())
				: fmin(a.seconds, clip.duration());
			ozz::animation::SamplingJob sample;
			sample.animation = &clip;
			sample.context = &a.context;
			sample.ratio = float(a.seconds / clip.duration());
			sample.output = ozz::make_span(a.sampled);
			if (!sample.Run()) { return; }

			a.elapsed += _deltaSeconds;
			if (a.elapsed < a.fade)
			{
				ozz::animation::BlendingJob::Layer layers[2];
				layers[1].weight = a.elapsed / a.fade;
				layers[0].weight = 1 - layers[1].weight;
				layers[0].transform = ozz::make_span(a.source);
				layers[1].transform = ozz::make_span(a.sampled);
				ozz::animation::BlendingJob blend;
				blend.layers = ozz::make_span(layers);
				blend.rest_pose = skeleton.joint_rest_poses();
				blend.output = ozz::make_span(a.locals);
				if (!blend.Run()) { return; }
			}
			else { a.locals = a.sampled; }
		}
		ozz::animation::LocalToModelJob model;
		model.skeleton = &skeleton;
		model.input = ozz::make_span(a.locals);
		model.output = ozz::make_span(a.models);
		if (!model.Run()) { return; }
		for (size_t i = 0; i < a.models.size(); ++i)
		{
			for (int col = 0; col < 4; ++col)
			{
				ozz::math::StorePtrU(a.models[i].cols[col], &a.matrices[i * 16 + col * 4]);
			}
		}
	}

	Animator* createAnimator(SkeletonHandle _skeleton)
	{
		if (!isValid(getGuid(_skeleton))) { return NULL; }
		void* storage = alloc(s_allocator, sizeof(Animator));
		if (NULL == storage) { return NULL; }
		Animator* a = FROST_PLACEMENT_NEW(storage, Animator)();
		a->skeleton = _skeleton;
		addRef(_skeleton);
		auto& skeleton = s_skeletons[_skeleton.idx]->object;
		auto rest = skeleton.joint_rest_poses();
		a->locals.assign(rest.begin(), rest.end());
		a->source.resize(rest.size());
		a->sampled.resize(rest.size());
		a->models.resize(skeleton.num_joints());
		a->matrices.resize(skeleton.num_joints() * 16);
		a->context.Resize(skeleton.num_joints());
		updateAnimator(*a, 0);
		return a;
	}

	void destroyAnimator(Animator* _animator)
	{
		if (NULL == _animator) { return; }
		release(_animator->target);
		release(_animator->skeleton);
		deleteObject(s_allocator, _animator);
	}

	bool setAnimationTarget(Animator& _animator, AnimationHandle _clip
		, float _fadeSeconds, AnimationPlayback::Enum _mode)
	{
		if (!isValid(getGuid(_clip)) || !isfinite(_fadeSeconds) || _fadeSeconds < 0
			|| s_animations[_clip.idx]->skeleton.idx != _animator.skeleton.idx) { return false; }
		if (_animator.target.idx == _clip.idx && _animator.mode == _mode) { return true; }
		addRef(_clip);
		release(_animator.target);
		_animator.context.Invalidate();
		_animator.source = _animator.locals;
		_animator.target = _clip;
		_animator.seconds = 0;
		_animator.elapsed = 0;
		_animator.fade = _fadeSeconds;
		_animator.mode = _mode;
		updateAnimator(_animator, 0);
		return true;
	}

	void restartAnimation(Animator& _animator, float _seconds)
	{
		if (!isfinite(_seconds) || _seconds < 0) { return; }
		_animator.seconds = _seconds;
		_animator.fade = 0;
		updateAnimator(_animator, 0);
	}

	void setAnimationRate(Animator& _animator, float _rate)
	{
		if (isfinite(_rate) && _rate >= 0) { _animator.rate = _rate; }
	}

	bool isAnimationFinished(const Animator& _animator)
	{
		return isValid(_animator.target) && _animator.mode == AnimationPlayback::Once
			&& _animator.seconds >= s_animations[_animator.target.idx]->object.duration();
	}

	AnimationPose getAnimationPose(const Animator& _animator)
	{
		return { _animator.matrices.data(), uint16_t(_animator.models.size()) };
	}

	int findSkeletonJoint(SkeletonHandle _skeleton, const char* _name)
	{
		if (!isValid(getGuid(_skeleton)) || NULL == _name) { return -1; }
		auto names = s_skeletons[_skeleton.idx]->object.joint_names();
		for (size_t i = 0; i < names.size(); ++i)
		{
			if (0 == strcmp(names[i], _name)) { return int(i); }
		}
		return -1;
	}

	static void startupAnimation(World& _world)
	{
		s_allocator = _world.getAllocator();
	}

	static void shutdownAnimation()
	{
		for (auto& asset : s_animations)
		{
			if (NULL != asset) { deleteObject(s_allocator, asset); asset = NULL; }
		}
		for (auto& asset : s_skeletons)
		{
			if (NULL != asset) { deleteObject(s_allocator, asset); asset = NULL; }
		}
		s_allocator = NULL;
	}

	void AnimationPlugin::build(App& _app)
	{
		_app.addSystems(EcsStage::Startup, startupAnimation);
		_app.addSystems(EcsStage::Shutdown, shutdownAnimation);
	}
}
