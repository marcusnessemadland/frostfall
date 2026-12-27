/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_PLUGIN_PHYSICS_H_HEADER_GUARD
#define FROST_PLUGIN_PHYSICS_H_HEADER_GUARD

#include <frost/asset.h>
#include <frost/ecs.h>
#include <frost/handle.h>
#include <frost/math.h>

namespace frost
{
	constexpr uint32_t kAssetTypeCollision = FROST_MAKEFOURCC('C', 'O', 'L', 'L');
	FROST_HANDLE(CollisionHandle);
	FROST_ERROR_RESULT(kErrorPhysicsCreate, FROST_MAKEFOURCC('p', 'h', 'y', 1));

	/// Main-thread collision assets. Consumes memory on both success and failure.
	CollisionHandle createCollision(const Memory* _memory, Error* _error = ErrorIgnore{});
	/// Procedural static triangle soup. Three counter-clockwise points per face.
	CollisionHandle createTriangleCollision(const Vec3* _vertices, uint32_t _count
		, Error* _error = ErrorIgnore{});
	void addRef(CollisionHandle _handle);
	void release(CollisionHandle _handle);
	Guid getGuid(CollisionHandle _handle);

	struct RigidBodyDesc
	{
		Vec3 position{ 0, 0, 0 };
		Quaternion rotation{ 0, 0, 0, 1 };
		float mass = 0; // Kilograms. Zero creates a static body.
	};

	struct RigidBodyComponent
	{
		Vec3 position{ 0, 0, 0 };
		Quaternion rotation{ 0, 0, 0, 1 };
		Vec3 velocity{ 0, 0, 0 };

		/// Attach or replace. The body retains its shape. Removing this component
		/// or despawning the entity removes the body from the simulation.
		static bool create(World& _world, Entity _entity, CollisionHandle _shape
			, const RigidBodyDesc& _desc, Error* _error = ErrorIgnore{});
	};

	struct CharacterDesc
	{
		float radius = 0.3f;
		float height = 1.2f; // Full capsule height in metres.
		float stepHeight = 0.35f;
		float slopeDegrees = 45.0f;
		Entity spawnFloor; // Optional body to settle onto at creation, within one step.
	};

	struct CharacterComponent
	{
		Vec3 desiredVelocity{ 0, 0, 0 }; // Horizontal world-space metres per second.
		Vec3 position{ 0, 0, 0 }; // Foot position after the fixed step.
		Vec3 velocity{ 0, 0, 0 }; // Actual displacement per second.
		bool grounded = false;

		static bool create(World& _world, Entity _entity, Vec3 _feet, const CharacterDesc& _desc
			, Error* _error = ErrorIgnore{});
	};
}
#endif // FROST_PLUGIN_PHYSICS_H_HEADER_GUARD
