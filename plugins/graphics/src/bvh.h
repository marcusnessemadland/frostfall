/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */

#ifndef FROST_GRAPHICS_BVH_H
#define FROST_GRAPHICS_BVH_H

#include <frost/bounds.h>
#include <frost/timer.h>
#include <algorithm>
#include <vector>

namespace frost
{

	struct BvhNode
	{
		Aabb bounds;
		uint32_t first = 0, count = 0; // Internal nodes have two consecutive children.
	};
	static_assert(sizeof(BvhNode) == 32);

	struct BvhPrimitive
	{
		Aabb bounds;
		uint32_t id = 0, mask = UINT32_MAX;
	};
	struct Bvh
	{
		std::vector<BvhNode> nodes;
		std::vector<BvhPrimitive> primitives;
		std::vector<uint32_t> slots, masks;
		float cost = 0;
		uint32_t revision = 0, builds = 0, refits = 0;
		int64_t buildTicks = 0, refitTicks = 0;
	};

	static Aabb emptyBounds()
	{
		return { { kFloatLargest, kFloatLargest, kFloatLargest },
			{ -kFloatLargest, -kFloatLargest, -kFloatLargest } };
	}
	static Aabb unionBounds(const Aabb& _a, const Aabb& _b)
	{
		return { min(_a.min, _b.min), max(_a.max, _b.max) };
	}
	static float boundsArea(const Aabb& _bounds)
	{
		const Vec3 size = max(sub(_bounds.max, _bounds.min), Vec3{ 0, 0, 0 });
		return size.x * size.y + size.y * size.z + size.z * size.x;
	}
	static float boundsAxis(const Vec3& _value, uint8_t _axis)
	{
		return 0 == _axis ? _value.x : 1 == _axis ? _value.y : _value.z;
	}
	static Aabb transformBounds(const Aabb& _bounds, const float* _matrix)
	{
		const Vec3 center = mul(getCenter(_bounds), _matrix);
		const Vec3 extents = getExtents(_bounds);
		const Vec3 x = { _matrix[0], _matrix[1], _matrix[2] };
		const Vec3 y = { _matrix[4], _matrix[5], _matrix[6] };
		const Vec3 z = { _matrix[8], _matrix[9], _matrix[10] };
		const Vec3 radius =
			add(add(mul(abs(x), extents.x), mul(abs(y), extents.y)), mul(abs(z), extents.z));
		const Vec3 padding =
			add(mul(add(abs(center), radius), 0.000001f), Vec3{ 0.00001f, 0.00001f, 0.00001f });
		return { sub(sub(center, radius), padding), add(add(center, radius), padding) };
	}

	static void splitBvh(
		Bvh& _bvh, uint32_t _node, uint32_t _first, uint32_t _count, uint8_t _depth)
	{
		Aabb bounds = emptyBounds(), centers = emptyBounds();
		uint32_t mask = 0;
		for (uint32_t ii = _first; ii < _first + _count; ++ii)
		{
			const BvhPrimitive& primitive = _bvh.primitives[ii];
			bounds = unionBounds(bounds, primitive.bounds);
			const Vec3 center = getCenter(primitive.bounds);
			centers = unionBounds(centers, { center, center });
			mask |= primitive.mask;
		}
		_bvh.nodes[_node] = { bounds, _first, _count };
		_bvh.masks[_node] = mask;
		if (_count <= 4 || _depth == 48 || boundsArea(bounds) <= 0.0f) { return; }

		constexpr uint8_t kBins = 12;
		float bestCost = boundsArea(bounds) * float(_count);
		uint8_t bestAxis = 0, bestBin = kBins;
		for (uint8_t axis = 0; axis < 3; ++axis)
		{
			const float lo = boundsAxis(centers.min, axis),
						extent = boundsAxis(sub(centers.max, centers.min), axis);
			if (extent <= 0.0f) { continue; }
			Aabb bins[kBins];
			uint32_t counts[kBins] = {};
			for (Aabb& bin : bins) { bin = emptyBounds(); }
			for (uint32_t ii = _first; ii < _first + _count; ++ii)
			{
				const BvhPrimitive& primitive = _bvh.primitives[ii];
				const uint8_t bin = uint8_t(
					clamp((boundsAxis(getCenter(primitive.bounds), axis) - lo) / extent * kBins,
						0.0f, float(kBins - 1)));
				bins[bin] = unionBounds(bins[bin], primitive.bounds);
				++counts[bin];
			}
			Aabb right[kBins];
			uint32_t rightCount[kBins] = {};
			right[kBins - 1] = bins[kBins - 1];
			rightCount[kBins - 1] = counts[kBins - 1];
			for (int ii = kBins - 2; ii >= 0; --ii)
			{
				right[ii] = unionBounds(right[ii + 1], bins[ii]);
				rightCount[ii] = rightCount[ii + 1] + counts[ii];
			}
			Aabb left = emptyBounds();
			uint32_t leftCount = 0;
			for (uint8_t ii = 0; ii < kBins - 1; ++ii)
			{
				left = unionBounds(left, bins[ii]);
				leftCount += counts[ii];
				if (0 == leftCount || 0 == rightCount[ii + 1]) { continue; }
				const float cost = boundsArea(bounds) * 0.5f + boundsArea(left) * float(leftCount) +
					boundsArea(right[ii + 1]) * float(rightCount[ii + 1]);
				if (cost < bestCost)
				{
					bestCost = cost;
					bestAxis = axis;
					bestBin = ii;
				}
			}
		}
		if (kBins == bestBin) { return; }
		const float lo = boundsAxis(centers.min, bestAxis),
					extent = boundsAxis(sub(centers.max, centers.min), bestAxis);
		uint32_t leftCount = 0;
		for (uint32_t ii = _first; ii < _first + _count; ++ii)
		{
			const uint8_t bin = uint8_t(clamp(
				(boundsAxis(getCenter(_bvh.primitives[ii].bounds), bestAxis) - lo) / extent * kBins,
				0.0f, float(kBins - 1)));
			if (bin <= bestBin)
			{
				if (ii != _first + leftCount)
				{
					frost::swap(_bvh.primitives[ii], _bvh.primitives[_first + leftCount]);
				}
				++leftCount;
			}
		}
		const uint32_t child = uint32_t(_bvh.nodes.size());
		_bvh.nodes[_node].first = child;
		_bvh.nodes[_node].count = 0;
		_bvh.nodes.resize(child + 2);
		_bvh.masks.resize(child + 2);
		splitBvh(_bvh, child, _first, leftCount, _depth + 1);
		splitBvh(_bvh, child + 1, _first + leftCount, _count - leftCount, _depth + 1);
	}
	static float bvhCost(const Bvh& _bvh)
	{
		float cost = 0;
		for (const BvhNode& node : _bvh.nodes)
		{
			cost += boundsArea(node.bounds) * float(max(1u, node.count));
		}
		return _bvh.nodes.empty() ? 0.0f : cost / max(1e-20f, boundsArea(_bvh.nodes[0].bounds));
	}
	static void buildBvh(Bvh& _bvh)
	{
		const int64_t begin = getHPCounter();
		_bvh.nodes.clear();
		_bvh.masks.clear();
		_bvh.slots.clear();
		if (!_bvh.primitives.empty())
		{
			_bvh.nodes.resize(1);
			_bvh.masks.resize(1);
			splitBvh(_bvh, 0, 0, uint32_t(_bvh.primitives.size()), 0);
			uint32_t slots = 0;
			for (const BvhPrimitive& primitive : _bvh.primitives)
			{
				slots = max(slots, primitive.id + 1);
			}
			_bvh.slots.resize(slots, UINT32_MAX);
			for (uint32_t ii = 0; ii < _bvh.primitives.size(); ++ii)
			{
				_bvh.slots[_bvh.primitives[ii].id] = ii;
			}
		}
		_bvh.cost = bvhCost(_bvh);
		++_bvh.revision;
		++_bvh.builds;
		_bvh.buildTicks += getHPCounter() - begin;
	}
	static bool updateBvh(Bvh& _bvh, const std::vector<BvhPrimitive>& _primitives)
	{
		bool rebuild = _bvh.primitives.size() != _primitives.size(), changed = false;
		for (const BvhPrimitive& primitive : _primitives)
		{
			if (rebuild) { break; }
			if (primitive.id >= _bvh.slots.size() || UINT32_MAX == _bvh.slots[primitive.id])
			{
				rebuild = true;
				break;
			}
			BvhPrimitive& previous = _bvh.primitives[_bvh.slots[primitive.id]];
			changed |= 0 != memCmp(&primitive.bounds, &previous.bounds, sizeof(Aabb)) ||
				primitive.mask != previous.mask;
			previous = primitive;
		}
		if (rebuild)
		{
			_bvh.primitives = _primitives;
			buildBvh(_bvh);
			return true;
		}
		if (!changed) { return false; }
		const int64_t begin = getHPCounter();
		for (uint32_t ii = uint32_t(_bvh.nodes.size()); ii-- > 0;)
		{
			BvhNode& node = _bvh.nodes[ii];
			if (0 == node.count)
			{
				node.bounds =
					unionBounds(_bvh.nodes[node.first].bounds, _bvh.nodes[node.first + 1].bounds);
				_bvh.masks[ii] = _bvh.masks[node.first] | _bvh.masks[node.first + 1];
			}
			else {
				node.bounds = emptyBounds();
				_bvh.masks[ii] = 0;
				for (uint32_t jj = node.first; jj < node.first + node.count; ++jj)
				{
					node.bounds = unionBounds(node.bounds, _bvh.primitives[jj].bounds);
					_bvh.masks[ii] |= _bvh.primitives[jj].mask;
				}
			}
		}
		++_bvh.revision;
		++_bvh.refits;
		_bvh.refitTicks += getHPCounter() - begin;
		if (bvhCost(_bvh) > _bvh.cost * 1.5f) { buildBvh(_bvh); }
		return true;
	}

	// 0 outside, 1 intersecting, 2 contained. Touching bounds remain candidates.
	static uint8_t classifyBounds(const Aabb& _bounds, const Plane* _planes)
	{
		const Vec3 center = getCenter(_bounds), extents = getExtents(_bounds);
		bool inside = true;
		for (uint8_t ii = 0; ii < 6; ++ii)
		{
			const Plane& plane = _planes[ii];
			const float distance = dot(plane.normal, center) + plane.dist,
						radius = dot(abs(plane.normal), extents);
			const float tolerance = 0.0001f +
				(dot(abs(plane.normal), abs(center)) + abs(plane.dist) + radius) * 0.000001f;
			if (distance + radius < -tolerance) { return 0; }
			inside &= distance - radius >= tolerance;
		}
		return inside ? 2 : 1;
	}
	static bool intersectBounds(
		const Vec3& _origin, const Vec3& _direction, const Aabb& _bounds, float _near, float _far)
	{
		for (uint8_t axis = 0; axis < 3; ++axis)
		{
			const float origin = boundsAxis(_origin, axis),
						direction = boundsAxis(_direction, axis);
			const float lo = boundsAxis(_bounds.min, axis), hi = boundsAxis(_bounds.max, axis);
			if (0.0f == direction)
			{
				if (origin < lo || origin > hi) { return false; }
				continue;
			}
			const float a = (lo - origin) / direction, b = (hi - origin) / direction;
			_near = max(_near, min(a, b));
			_far = min(_far, max(a, b));
			if (_near > _far) { return false; }
		}
		return true;
	}
	template <typename TestT, typename VisitT>
	static bool visitBvh(const Bvh& _bvh, TestT&& _test, VisitT&& _visit)
	{
		if (_bvh.nodes.empty()) { return false; }
		uint32_t stack[64] = {}, count = 1;
		while (0 != count)
		{
			const uint32_t index = stack[--count];
			const BvhNode& node = _bvh.nodes[index];
			if (!_test(node.bounds, _bvh.masks[index])) { continue; }
			if (0 == node.count)
			{
				stack[count++] = node.first + 1;
				stack[count++] = node.first;
				continue;
			}
			for (uint32_t ii = node.first; ii < node.first + node.count; ++ii)
			{
				if (_visit(_bvh.primitives[ii])) { return true; }
			}
		}
		return false;
	}

} // namespace frost

#endif // FROST_GRAPHICS_BVH_H
