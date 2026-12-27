/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#include <physics/plugin.h>
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <math.h>
#include <string.h>

namespace frost
{
	struct ShapeAsset
	{
		JPH::RefConst<JPH::Shape> shape;
		Guid guid;
		uint32_t refs = 0;
	};

	struct PhysicsActor
	{
		Entity entity;
		JPH::BodyID body;
		JPH::Ref<JPH::CharacterVirtual> character;
		float stepHeight = 0;
	};

	struct PhysicsScene
	{
		JPH::BroadPhaseLayerInterfaceTable broad{ 2, 2 };
		JPH::ObjectLayerPairFilterTable pairs{ 2 };
		JPH::ObjectVsBroadPhaseLayerFilterTable filter;
		JPH::TempAllocatorImplWithMallocFallback scratch{ 4 * 1024 * 1024 };
		JPH::JobSystemSingleThreaded jobs{ JPH::cMaxPhysicsJobs };
		JPH::PhysicsSystem system;
		JPH::Array<PhysicsActor> actors;

		PhysicsScene()
			: filter(prepareLayers(), 2, pairs, 2)
		{
			system.Init(16384, 0, 32768, 16384, broad, filter, pairs);
		}

		JPH::BroadPhaseLayerInterfaceTable& prepareLayers()
		{
			broad.MapObjectToBroadPhaseLayer(1, JPH::BroadPhaseLayer(1));
			pairs.EnableCollision(0, 1);
			pairs.EnableCollision(1, 1);
			return broad;
		}

		void remove(uint32_t _index)
		{
			auto& actor = actors[_index];
			if (!actor.body.IsInvalid())
			{
				system.GetBodyInterface().RemoveBody(actor.body);
				system.GetBodyInterface().DestroyBody(actor.body);
			}
			actors.erase(actors.begin() + _index);
		}
	};

	struct PhysicsResource { PhysicsScene* scene = NULL; };
	static uint32_t s_scenes = 0;
	static ShapeAsset s_assets[1024];

	static JPH::Vec3 toJolt(Vec3 _v) { return { _v.x, _v.y, _v.z }; }
	static Vec3 fromJolt(JPH::Vec3Arg _v) { return { _v.GetX(), _v.GetY(), _v.GetZ() }; }
	static bool finitePoint(Vec3 _v) { return isfinite(_v.x) && isfinite(_v.y) && isfinite(_v.z); }

	static CollisionHandle storeShape(const JPH::ShapeSettings::ShapeResult& _shape
		, Guid _guid, Error* _error)
	{
		if (_shape.IsValid())
		{
			for (uint16_t i = 0; i < FROST_COUNTOF(s_assets); ++i)
			{
				if (s_assets[i].refs) { continue; }
				s_assets[i] = { _shape.Get(), _guid, 1 };
				return { i };
			}
		}
		FROST_ERROR_SET(_error, kErrorAssetHeader, "Invalid collision geometry or shape capacity exceeded.");
		return {};
	}

	CollisionHandle createTriangleCollision(const Vec3* _vertices, uint32_t _count, Error* _error)
	{
		if (s_scenes && NULL != _vertices && _count && _count % 3 == 0)
		{
			JPH::TriangleList triangles;
			triangles.reserve(_count / 3);
			for (uint32_t i = 0; i < _count; i += 3)
			{
				if (!finitePoint(_vertices[i]) || !finitePoint(_vertices[i+1]) || !finitePoint(_vertices[i+2]))
				{
					FROST_ERROR_SET(_error, kErrorAssetHeader, "Non-finite collision vertex.");
					return {};
				}
				triangles.emplace_back(toJolt(_vertices[i]), toJolt(_vertices[i+1]), toJolt(_vertices[i+2]));
			}
			return storeShape(JPH::MeshShapeSettings(triangles).Create(), kInvalidGuid, _error);
		}
		FROST_ERROR_SET(_error, kErrorAssetHeader, "Expected complete collision triangles.");
		return {};
	}

	static uint32_t word(const uint8_t* _bytes)
	{
		return uint32_t(_bytes[0]) | uint32_t(_bytes[1]) << 8
			| uint32_t(_bytes[2]) << 16 | uint32_t(_bytes[3]) << 24;
	}

	static CollisionHandle decodeShape(const Memory* _memory, Error* _error)
	{
		AssetHeader header;
		if (!s_scenes || !readAssetHeader(_memory, &header, _error) || header.type != kAssetTypeCollision
			|| header.payloadVersion != 1 || header.dependencyCount || header.payloadSize < 8
			|| !isValid(header.guid)) { return {}; }
		const uint8_t* bytes = static_cast<const uint8_t*>(_memory->data) + header.payloadOffset;
		uint32_t kind = word(bytes), count = word(bytes + 4);
		if (kind > 1 || count < 3 || 8ull + count * 12ull != header.payloadSize
			|| (kind == 0 && count % 3) || (kind == 1 && (count < 4 || count > JPH::ConvexHullShape::cMaxPointsInHull))) { return {}; }
		JPH::Array<JPH::Vec3> points;
		points.reserve(count);
		for (uint32_t i = 0; i < count; ++i)
		{
			Vec3 point(InitNone);
			uint32_t xyz[3];
			for (uint32_t axis = 0; axis < 3; ++axis) { xyz[axis] = word(bytes + 8 + 12*i + 4*axis); }
			memcpy(&point, xyz, sizeof(xyz));
			if (!finitePoint(point)) { return {}; }
			points.push_back(toJolt(point));
		}
		if (kind == 1) { return storeShape(JPH::ConvexHullShapeSettings(points).Create(), header.guid, _error); }
		JPH::TriangleList triangles;
		triangles.reserve(count / 3);
		for (uint32_t i = 0; i < count; i += 3) { triangles.emplace_back(points[i], points[i+1], points[i+2]); }
		return storeShape(JPH::MeshShapeSettings(triangles).Create(), header.guid, _error);
	}

	CollisionHandle createCollision(const Memory* _memory, Error* _error)
	{
		CollisionHandle result = decodeShape(_memory, _error);
		release(_memory);
		if (!isValid(result)) { FROST_ERROR_SET(_error, kErrorAssetHeader, "Invalid collision asset."); }
		return result;
	}

	Guid getGuid(CollisionHandle _handle)
	{
		return _handle.idx < FROST_COUNTOF(s_assets) && s_assets[_handle.idx].refs
			? s_assets[_handle.idx].guid : kInvalidGuid;
	}

	void addRef(CollisionHandle _handle)
	{
		if (_handle.idx < FROST_COUNTOF(s_assets) && s_assets[_handle.idx].refs) { ++s_assets[_handle.idx].refs; }
	}

	void release(CollisionHandle _handle)
	{
		if (_handle.idx < FROST_COUNTOF(s_assets) && s_assets[_handle.idx].refs && !--s_assets[_handle.idx].refs)
		{
			s_assets[_handle.idx] = {};
		}
	}

	static PhysicsScene* sceneFor(World& _world)
	{
		const PhysicsResource* resource = _world.getResource<PhysicsResource>();
		return NULL != resource ? resource->scene : NULL;
	}

	bool RigidBodyComponent::create(World& _world, Entity _entity, CollisionHandle _shape
		, const RigidBodyDesc& _desc, Error* _error)
	{
		PhysicsScene* scene = sceneFor(_world);
		Quaternion q = _desc.rotation;
		JPH::Quat rotation(q.x, q.y, q.z, q.w);
		if (!scene || !_world.contains(_entity) || _shape.idx >= FROST_COUNTOF(s_assets)
			|| !s_assets[_shape.idx].refs || !finitePoint(_desc.position) || !rotation.IsNormalized()
			|| !isfinite(_desc.mass) || _desc.mass < 0
			|| (_desc.mass > 0 && s_assets[_shape.idx].shape->MustBeStatic()))
		{
			FROST_ERROR_SET(_error, kErrorPhysicsCreate, "Invalid rigid body or dynamic triangle mesh.");
			return false;
		}
		bool dynamic = _desc.mass > 0;
		JPH::BodyCreationSettings settings(s_assets[_shape.idx].shape, toJolt(_desc.position), rotation,
			dynamic ? JPH::EMotionType::Dynamic : JPH::EMotionType::Static, dynamic ? 1 : 0);
		if (dynamic)
		{
			settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
			settings.mMassPropertiesOverride.mMass = _desc.mass;
		}
		PhysicsActor actor;
		actor.entity = _entity;
		actor.body = scene->system.GetBodyInterface().CreateAndAddBody(settings,
			dynamic ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
		if (actor.body.IsInvalid())
		{
			FROST_ERROR_SET(_error, kErrorPhysicsCreate, "Physics body capacity exceeded.");
			return false;
		}
		_world.remove<CharacterComponent>(_entity);
		_world.insert(_entity, RigidBodyComponent{ _desc.position, q, { 0, 0, 0 } });
		scene->actors.push_back(actor);
		return true;
	}

	struct SpawnFloorFilter : JPH::BodyFilter
	{
		JPH::BodyID floor;
		bool ShouldCollide(const JPH::BodyID& _id) const override { return _id == floor; }
	};

	bool CharacterComponent::create(World& _world, Entity _entity, Vec3 _feet
		, const CharacterDesc& _desc, Error* _error)
	{
		PhysicsScene* scene = sceneFor(_world);
		if (!scene || !_world.contains(_entity) || !finitePoint(_feet)
			|| !isfinite(_desc.height) || !isfinite(_desc.radius) || _desc.radius <= 0
			|| _desc.height <= 2 * _desc.radius || !isfinite(_desc.stepHeight) || _desc.stepHeight < 0
			|| !(_desc.slopeDegrees > 0 && _desc.slopeDegrees < 90))
		{
			FROST_ERROR_SET(_error, kErrorPhysicsCreate, "Invalid character capsule or movement limits.");
			return false;
		}
		JPH::CharacterVirtualSettings settings;
		settings.mShape = new JPH::CapsuleShape(_desc.height * 0.5f - _desc.radius, _desc.radius);
		settings.mShapeOffset = JPH::Vec3(0, _desc.height * 0.5f, 0);
		settings.mMaxSlopeAngle = toRad(_desc.slopeDegrees);
		settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -_desc.radius);
		PhysicsActor actor;
		actor.entity = _entity;
		actor.stepHeight = _desc.stepHeight;
		actor.character = new JPH::CharacterVirtual(&settings, toJolt(_feet), JPH::Quat::sIdentity(), &scene->system);
		CharacterComponent state;
		if (_desc.spawnFloor != Entity())
		{
			SpawnFloorFilter filter;
			for (const auto& existing : scene->actors)
			{
				if (existing.entity == _desc.spawnFloor) { filter.floor = existing.body; break; }
			}
			// During level replacement both terrains are live. Settle on the incoming one.
			float reach = max(_desc.stepHeight, _desc.radius);
			auto up = JPH::Vec3::sAxisY() * reach;
			actor.character->SetPosition(toJolt(_feet) + up);
			actor.character->StickToFloor(-2.0f * up, scene->system.GetDefaultBroadPhaseLayerFilter(1)
				, scene->system.GetDefaultLayerFilter(1), filter, {}, scene->scratch);
			state.grounded = actor.character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
			if (!state.grounded)
			{
				FROST_ERROR_SET(_error, kErrorPhysicsCreate, "No supporting floor at character spawn.");
				return false;
			}
		}
		_world.remove<RigidBodyComponent>(_entity);
		state.position = fromJolt(actor.character->GetPosition());
		_world.insert(_entity, state);
		scene->actors.push_back(actor);
		return true;
	}

	static void stepPhysics(World& _world)
	{
		PhysicsScene* active = sceneFor(_world);
		if (NULL == active) { return; }
		PhysicsScene& scene = *active;
		float dt = float(_world.getResource<TimeResource>()->fixedDelta);
		JPH::Vec3 gravity = scene.system.GetGravity();
		for (auto& actor : scene.actors)
		{
			if (actor.character == NULL) { continue; }
			auto& character = *actor.character;
			auto& state = *_world.getMut<CharacterComponent>(actor.entity);
			character.UpdateGroundVelocity();
			JPH::Vec3 velocity = toJolt(state.desiredVelocity);
			bool onGround = character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
			velocity.SetY(onGround ? 0.0f : character.GetLinearVelocity().GetY());
			if (onGround) { velocity += character.GetGroundVelocity(); }
			character.SetLinearVelocity(velocity + gravity * dt);
			JPH::CharacterVirtual::ExtendedUpdateSettings settings;
			settings.mWalkStairsStepUp = JPH::Vec3::sAxisY() * actor.stepHeight;
			settings.mStickToFloorStepDown = -settings.mWalkStairsStepUp;
			auto before = character.GetPosition();
			character.ExtendedUpdate(dt, gravity, settings, scene.system.GetDefaultBroadPhaseLayerFilter(1),
				scene.system.GetDefaultLayerFilter(1), {}, {}, scene.scratch);
			state.position = fromJolt(character.GetPosition());
			state.velocity = fromJolt((character.GetPosition() - before) / dt);
			state.grounded = character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
		}
		scene.system.Update(dt, 1, &scene.scratch, &scene.jobs);
		auto& bodies = scene.system.GetBodyInterface();
		for (const auto& actor : scene.actors)
		{
			if (actor.body.IsInvalid() || bodies.GetMotionType(actor.body) == JPH::EMotionType::Static) { continue; }
			auto& state = *_world.getMut<RigidBodyComponent>(actor.entity);
			auto q = bodies.GetRotation(actor.body);
			state.position = fromJolt(bodies.GetPosition(actor.body));
			state.rotation = { q.GetX(), q.GetY(), q.GetZ(), q.GetW() };
			state.velocity = fromJolt(bodies.GetLinearVelocity(actor.body));
		}
	}

	static void removeActor(World& _world, Entity _entity, EcsLifecycle::Enum _event, void*)
	{
		if (_event != EcsLifecycle::Replace) { return; }
		PhysicsScene* scene = sceneFor(_world);
		if (!scene) { return; }
		for (uint32_t i = 0; i < scene->actors.size(); ++i)
		{
			if (scene->actors[i].entity == _entity) { scene->remove(i); return; }
		}
	}

	static void startupPhysics(World& _world)
	{
		void* storage = alloc(_world.getAllocator(), sizeof(PhysicsScene), alignof(PhysicsScene));
		if (NULL == storage) { return; }
		if (!s_scenes++)
		{
			JPH::RegisterDefaultAllocator();
			JPH::Factory::sInstance = new JPH::Factory();
			JPH::RegisterTypes();
		}
		_world.getResourceMut<PhysicsResource>()->scene = FROST_PLACEMENT_NEW(storage, PhysicsScene)();
		_world.setComponentHook<RigidBodyComponent>(removeActor);
		_world.setComponentHook<CharacterComponent>(removeActor);
	}

	static void shutdownPhysics(World& _world)
	{
		auto& resource = *_world.getResourceMut<PhysicsResource>();
		if (NULL == resource.scene) { return; }
		while (!resource.scene->actors.empty())
		{
			resource.scene->remove(uint32_t(resource.scene->actors.size() - 1));
		}
		deleteObject(_world.getAllocator(), resource.scene, alignof(PhysicsScene));
		resource.scene = NULL;
		if (!--s_scenes)
		{
			for (auto& asset : s_assets) { asset = {}; }
			JPH::UnregisterTypes();
			delete JPH::Factory::sInstance;
			JPH::Factory::sInstance = NULL;
		}
	}

	void PhysicsPlugin::build(App& _app)
	{
		_app.insertResource<PhysicsResource>();
		_app.addSystems(EcsStage::Startup, startupPhysics);
		_app.addSystems(EcsStage::FixedUpdate, stepPhysics);
		_app.addSystems(EcsStage::Shutdown, shutdownPhysics);
	}
}
