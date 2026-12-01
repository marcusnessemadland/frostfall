/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#include "session.h"
#include <frost/profiler.h>
#include <imgui/imgui.h>
#include <bgfx/embedded_shader.h>
#include <debugdraw/vs_debugdraw_lines.bin.h>
#include <debugdraw/fs_debugdraw_lines.bin.h>
#include <algorithm>
#include <cfloat>

namespace frost::editor
{
	static const bgfx::EmbeddedShader shaders[] = {BGFX_EMBEDDED_SHADER(vs_debugdraw_lines),
												   BGFX_EMBEDDED_SHADER(fs_debugdraw_lines),
												   BGFX_EMBEDDED_SHADER_END()};
	static const Vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
	static const uint32_t colors[] = {0xff5050e8, 0xff60ce60, 0xffe09050};
	static Quaternion rotation(const World& world, Entity entity)
	{
		Quaternion result{0, 0, 0, 1};
		for (Entity current = entity; world.contains(current); current = world.getParent(current))
			if (const auto* transform = world.get<TransformComponent>(current))
				result = normalize(mul(transform->rotation, result));
		return result;
	}
	void Session::model(float* matrix, Entity entity) const
	{
		mtxIdentity(matrix);
		for (Entity current = entity; world.contains(current); current = world.getParent(current))
		{
			const auto* transform = world.get<TransformComponent>(current);
			if (!transform)
				continue;
			float local[16], next[16];
			mtxIdentity(local);
			const auto q = normalize(transform->rotation);
			store(local, mul(toXAxis(q), transform->scale.x));
			store(local + 4, mul(toYAxis(q), transform->scale.y));
			store(local + 8, mul(toZAxis(q), transform->scale.z));
			store(local + 12, transform->position);
			mtxMul(next, matrix, local);
			std::memcpy(matrix, next, sizeof(next));
		}
	}
	Vec3 Session::position(Id id) const
	{
		auto it = records.find(id);
		if (it == records.end())
			return {0, 0, 0};
		float matrix[16];
		model(matrix, it->second.entity);
		return {matrix[12], matrix[13], matrix[14]};
	}
	void Session::matrices()
	{
		const Entity entity = world.getResource<ActiveCameraResource>()->entity;
		const auto* camera = world.get<CameraComponent>(entity);
		const auto* display = world.getResource<DisplayResource>();
		if (!camera || display->width == 0 || display->height == 0)
			return;
		float matrix[16];
		model(matrix, entity);
		mtxFromQuaternion(overlay.view, rotation(world, entity),
						  {matrix[12], matrix[13], matrix[14]});
		const float aspect = float(display->width) / float(display->height);
		const bool homogeneous = bgfx::getCaps()->homogeneousDepth;
		if (camera->projection == CameraProjection::Orthographic)
		{
			const float half = camera->orthographicHeight * .5f;
			mtxOrtho(overlay.projection, -half * aspect, half * aspect, -half, half,
					 camera->nearPlane, camera->farPlane, 0.0f, homogeneous);
		}
		else
			mtxProj(overlay.projection, camera->fov, aspect, camera->nearPlane, camera->farPlane,
					homogeneous);
		float combined[16];
		mtxMul(combined, overlay.view, overlay.projection);
		mtxInverse(overlay.inverse, combined);
	}
	Ray Session::ray(float x, float y)
	{
		matrices();
		const auto* display = world.getResource<DisplayResource>();
		const float u = x / std::max(1u, display->width) * 2 - 1,
					v = 1 - y / std::max(1u, display->height) * 2;
		const Vec3 clipNear = mulH({u, v, bgfx::getCaps()->homogeneousDepth ? -1.0f : 0.0f},
								   overlay.inverse),
				   clipFar = mulH({u, v, 1.0f}, overlay.inverse);
		return {clipNear, normalize(sub(clipFar, clipNear))};
	}
	static bool intersects(const Ray& ray, const Aabb& bounds)
	{
		float minimum = 0, maximum = FLT_MAX;
		const float origin[] = {ray.origin.x, ray.origin.y, ray.origin.z},
					direction[] = {ray.direction.x, ray.direction.y, ray.direction.z},
					lo[] = {bounds.min.x, bounds.min.y, bounds.min.z},
					hi[] = {bounds.max.x, bounds.max.y, bounds.max.z};
		for (int axis = 0; axis < 3; ++axis)
		{
			if (frost::abs(direction[axis]) < 1e-10f)
			{
				if (origin[axis] < lo[axis] || origin[axis] > hi[axis])
					return false;
				continue;
			}
			const float a = (lo[axis] - origin[axis]) / direction[axis],
						b = (hi[axis] - origin[axis]) / direction[axis];
			minimum = std::max(minimum, std::min(a, b));
			maximum = std::min(maximum, std::max(a, b));
			if (minimum > maximum)
				return false;
		}
		return true;
	}
	static float triangle(const Ray& ray, const Vec3& a, const Vec3& b, const Vec3& c)
	{
		const Vec3 edge1 = sub(b, a), edge2 = sub(c, a), h = cross(ray.direction, edge2);
		const float determinant = dot(edge1, h);
		if (frost::abs(determinant) < 1e-8f)
			return FLT_MAX;
		const float inverse = 1 / determinant;
		const Vec3 s = sub(ray.origin, a);
		const float u = dot(s, h) * inverse;
		if (u < 0 || u > 1)
			return FLT_MAX;
		const Vec3 q = cross(s, edge1);
		const float v = dot(ray.direction, q) * inverse;
		if (v < 0 || u + v > 1)
			return FLT_MAX;
		const float distance = dot(edge2, q) * inverse;
		return distance > 0 ? distance : FLT_MAX;
	}
	Id Session::pick(float x, float y, float* distance)
	{
		const Ray worldRay = ray(x, y);
		Id closest = 0;
		float best = FLT_MAX;
		int nonspatial = 0;
		for (auto& [id, item] : records)
		{
			if (item.hidden || !world.contains(item.entity) || !isVisible(world, item.entity))
				continue;
			if (!world.get<TransformComponent>(item.entity) &&
				!world.get<MeshComponent>(item.entity))
			{
				if (x >= 8 && x <= 26 && y >= 40 + nonspatial * 22 && y <= 58 + nonspatial * 22)
				{
					if (distance)
						*distance = 10;
					return id;
				}
				++nonspatial;
				continue;
			}
			if (const auto* mesh = world.get<MeshComponent>(item.entity);
				mesh && isValid(mesh->handle))
			{
				float matrix[16], inverse[16];
				model(matrix, item.entity);
				const auto* transform = world.get<TransformComponent>(item.entity);
				if (transform &&
					(transform->scale.x == 0 || transform->scale.y == 0 || transform->scale.z == 0))
					continue;
				mtxInverse(inverse, matrix);
				const Vec3 origin = mul(worldRay.origin, inverse);
				const Ray local{
					origin, sub(mul(add(worldRay.origin, worldRay.direction), inverse), origin)};
				try
				{
					if (!intersects(local, assets.bounds(mesh->handle)))
						continue;
					for (const auto& section : assets.geometry(mesh->handle))
					{
						if (!intersects(local, section.bounds))
							continue;
						for (size_t index = 0; index + 2 < section.indices.size(); index += 3)
						{
							const float t =
								triangle(local, section.positions[section.indices[index]],
										 section.positions[section.indices[index + 1]],
										 section.positions[section.indices[index + 2]]);
							if (t < best)
							{
								best = t;
								closest = id;
							}
						}
					}
				}
				catch (const std::exception& exception)
				{
					status = exception.what();
				}
			}
			else
			{
				const Vec3 offset = sub(position(id), worldRay.origin);
				const float t = dot(offset, worldRay.direction);
				if (t <= 0)
					continue;
				const float miss = length(sub(offset, mul(worldRay.direction, t)));
				if (miss < std::max(.1f, t * .015f) && t < best)
				{
					best = t;
					closest = id;
				}
			}
		}
		if (distance)
			*distance = best == FLT_MAX ? 10 : best;
		return closest;
	}
	void Session::initializeOverlay()
	{
		// Keep the final view for ImGui, after editor overlays.
		overlay.viewId = bgfx::getCaps()->limits.maxViews - 2;
		overlay.layout.begin()
			.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
			.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
			.end();
		const auto renderer = bgfx::getRendererType();
		overlay.program = bgfx::createProgram(
			bgfx::createEmbeddedShader(shaders, renderer, "vs_debugdraw_lines"),
			bgfx::createEmbeddedShader(shaders, renderer, "fs_debugdraw_lines"), true);
		bgfx::setViewName(overlay.viewId, "Editor");
		bgfx::setViewMode(overlay.viewId, bgfx::ViewMode::Sequential);
	}
	void Session::shutdownOverlay()
	{
		if (bgfx::isValid(overlay.program))
			bgfx::destroy(overlay.program);
	}
	static void line(Overlay& overlay, const Vec3& a, const Vec3& b, uint32_t color)
	{
		overlay.lines.push_back({a.x, a.y, a.z, color});
		overlay.lines.push_back({b.x, b.y, b.z, color});
	}
	static void box(Overlay& overlay, const Aabb& bounds, const float* matrix, uint32_t color)
	{
		Vec3 corners[] = {
			{bounds.min.x, bounds.min.y, bounds.min.z}, {bounds.max.x, bounds.min.y, bounds.min.z},
			{bounds.min.x, bounds.max.y, bounds.min.z}, {bounds.max.x, bounds.max.y, bounds.min.z},
			{bounds.min.x, bounds.min.y, bounds.max.z}, {bounds.max.x, bounds.min.y, bounds.max.z},
			{bounds.min.x, bounds.max.y, bounds.max.z}, {bounds.max.x, bounds.max.y, bounds.max.z}};
		for (Vec3& corner : corners)
			corner = mul(corner, matrix);
		for (int index = 0; index < 8; ++index)
			for (int axis = 0; axis < 3; ++axis)
				if ((index & (1 << axis)) == 0)
					line(overlay, corners[index], corners[index | (1 << axis)], color);
	}
	static Vec3 center(const Session& session)
	{
		Vec3 result{0, 0, 0};
		size_t count = 0;
		for (Id id : session.selection)
		{
			auto it = session.records.find(id);
			if (it != session.records.end() && !it->second.hidden &&
				session.world.get<TransformComponent>(it->second.entity))
			{
				result = add(result, session.position(id));
				++count;
			}
		}
		return count ? mul(result, 1.0f / float(count)) : result;
	}
	static Vec3 axis(const Session& session, int index)
	{
		if ((session.space == 1 || session.tool == 2) && !session.selection.empty())
		{
			auto it = session.records.find(session.selection.front());
			if (it != session.records.end())
				return mul(axes[index], rotation(session.world, it->second.entity));
		}
		return axes[index];
	}
	static Vec3 screenPoint(const Session& session, const Vec3& point);
	static float gizmoScale()
	{
		return ImGui::GetCurrentContext() ? std::max(.001f, ImGui::GetIO().DisplayFramebufferScale.y) : 1.0f;
	}
	static float gizmoSize(const Session& session, const Vec3& point)
	{
		const float height = float(std::max(1u, session.world.getResource<DisplayResource>()->height));
		const float depth = session.overlay.projection[15] == 1.0f ? 1.0f
			: std::max(.01f, frost::abs(mul(point, session.overlay.view).z));
		return 180.0f * depth * gizmoScale() / std::max(.001f, height * session.overlay.projection[5]);
	}
	static void planeCorners(const Session& session, const Vec3& origin, float size, int normal, Vec3* corners)
	{
		const Vec3 a = mul(axis(session, (normal + 1) % 3), size), b = mul(axis(session, (normal + 2) % 3), size);
		corners[0] = add(origin, add(mul(a, .22f), mul(b, .22f)));
		corners[1] = add(origin, add(mul(a, .42f), mul(b, .22f)));
		corners[2] = add(origin, add(mul(a, .42f), mul(b, .42f)));
		corners[3] = add(origin, add(mul(a, .22f), mul(b, .42f)));
	}
	static bool planePoint(const Ray& ray, const Vec3& origin, const Vec3& normal, Vec3& point)
	{
		const float denominator = dot(ray.direction, normal);
		if (frost::abs(denominator) < .00001f) return false;
		const float distance = dot(sub(origin, ray.origin), normal) / denominator;
		if (distance < 0 || !isFinite(distance)) return false;
		point = add(ray.origin, mul(ray.direction, distance));
		return true;
	}
	static Vec3 ringPoint(const Session& session, const Vec3& origin, int index, float angle,
						  float size)
	{
		return add(origin, add(mul(axis(session, (index + 1) % 3), frost::cos(angle) * size),
							   mul(axis(session, (index + 2) % 3), frost::sin(angle) * size)));
	}
	void Session::draw()
	{
		FROST_PROFILER_SCOPE("Editor::draw", 0xffb080d0);
		if (gameMode)
			return;
		const auto* display = world.getResource<DisplayResource>();
		if (!display->width || !display->height)
			return;
		matrices();
		overlay.lines.clear();
		for (Id id : selection)
		{
			Record* item = find(id);
			if (!item || item->hidden)
				continue;
			if (showBounds)
				if (const auto* mesh = world.get<MeshComponent>(item->entity);
					mesh && isValid(mesh->handle))
				{
					float matrix[16];
					model(matrix, item->entity);
					try
					{
						box(overlay, assets.bounds(mesh->handle), matrix, 0xff50d0ff);
					}
					catch (const std::exception& exception)
					{
						status = exception.what();
					}
				}
		}
		bool hasTransform = false;
		for (Id id : selection)
			if (auto* item = find(id);
				item && !item->hidden && world.get<TransformComponent>(item->entity))
				hasTransform = true;
		if (hasTransform && ImGui::GetCurrentContext() && mul(center(*this), overlay.view).z > 0)
		{
			auto* draw = ImGui::GetBackgroundDrawList();
			const Vec3 origin = center(*this);
			const float size = gizmoSize(*this, origin);
			const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
			const auto point = [&](const Vec3& p)
			{
				const Vec3 v = screenPoint(*this, p);
				return ImVec2(v.x / std::max(.001f, scale.x), v.y / std::max(.001f, scale.y));
			};
			if (!dragging && ImGui::GetIO().WantCaptureMouse) hoverAxis = -1;
			for (int index = 0; index < 3; ++index)
			{
				const bool active = (dragging ? dragAxis : hoverAxis) == index;
				const uint32_t color = active ? 0xff70e8ff : colors[index];
				const float thickness = active ? 4.0f : 3.0f;
				if (tool == 1)
				{
					for (int segment = 0; segment < 64; ++segment)
						draw->AddLine(point(ringPoint(*this, origin, index, segment * kPi2 / 64, size)),
							point(ringPoint(*this, origin, index, (segment + 1) * kPi2 / 64, size)), color, thickness);
				}
				else
				{
					const ImVec2 start = point(origin), tip = point(add(origin, mul(axis(*this, index), size)));
					const float dx = tip.x - start.x, dy = tip.y - start.y, length = std::max(1.0f, frost::sqrt(dx * dx + dy * dy));
					draw->AddLine(start, tip, color, thickness);
					if (tool == 0)
						draw->AddTriangleFilled(tip, ImVec2(tip.x - dx / length * 13 - dy / length * 5, tip.y - dy / length * 13 + dx / length * 5),
							ImVec2(tip.x - dx / length * 13 + dy / length * 5, tip.y - dy / length * 13 - dx / length * 5), color);
					else draw->AddRectFilled(ImVec2(tip.x - 5, tip.y - 5), ImVec2(tip.x + 5, tip.y + 5), color);
					draw->AddText(ImVec2(tip.x + 6, tip.y - 7), color, index == 0 ? "X" : index == 1 ? "Y" : "Z");
				}
				if (tool == 0)
				{
					Vec3 corners[4] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}}; planeCorners(*this, origin, size, index, corners);
					ImVec2 quad[4]; for (int ii = 0; ii < 4; ++ii) quad[ii] = point(corners[ii]);
					const bool planeActive = (dragging ? dragAxis : hoverAxis) == index + 3;
					const uint32_t planeColor = planeActive ? 0xff70e8ff : colors[index];
					draw->AddQuadFilled(quad[0], quad[1], quad[2], quad[3], (planeColor & 0xffffff) | (planeActive ? 0x88000000 : 0x44000000));
					for (int ii = 0; ii < 4; ++ii) draw->AddLine(quad[ii], quad[(ii + 1) % 4], planeColor, planeActive ? 3.0f : 2.0f);
				}
			}
		}
		// Non-spatial entities have compact selectable screen markers down the left edge.
		int nonspatial = 0;
		for (const auto& [id, item] : records)
		{
			if (item.hidden || !world.contains(item.entity) ||
				world.get<TransformComponent>(item.entity) || world.get<MeshComponent>(item.entity))
				continue;
			const float top = 40.0f + nonspatial++ * 22.0f;
			Vec3 corners[4] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
			const float xs[] = {8, 26, 26, 8}, ys[] = {top, top, top + 18, top + 18};
			for (int ii = 0; ii < 4; ++ii)
				corners[ii] =
					mulH({xs[ii] / display->width * 2 - 1, 1 - ys[ii] / display->height * 2, .01f},
						 overlay.inverse);
			for (int ii = 0; ii < 4; ++ii)
				line(overlay, corners[ii], corners[(ii + 1) % 4],
					 std::find(selection.begin(), selection.end(), id) != selection.end()
						 ? 0xff50d0ff
						 : 0xffb0b0b0);
		}
		if (overlay.lines.empty())
			return;
		const uint32_t count = uint32_t(overlay.lines.size());
		if (bgfx::getAvailTransientVertexBuffer(count, overlay.layout) < count)
			return;
		bgfx::TransientVertexBuffer vertices;
		bgfx::allocTransientVertexBuffer(&vertices, count, overlay.layout);
		std::memcpy(vertices.data, overlay.lines.data(), count * sizeof(LineVertex));
		bgfx::setViewRect(overlay.viewId, 0, 0, uint16_t(display->width),
						  uint16_t(display->height));
		bgfx::setViewFrameBuffer(overlay.viewId, BGFX_INVALID_HANDLE);
		bgfx::setViewClear(overlay.viewId, BGFX_CLEAR_NONE);
		bgfx::setViewTransform(overlay.viewId, overlay.view, overlay.projection);
		bgfx::setVertexBuffer(0, &vertices);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_LINES |
					   BGFX_STATE_BLEND_ALPHA);
		bgfx::submit(overlay.viewId, overlay.program);
	}
	void Session::camera(double delta)
	{
		if (gameMode)
		{
			cameraNavigating = false;
			return;
		}
		const auto* display = world.getResource<DisplayResource>();
		const HWND window = static_cast<HWND>(display->nativeWindow);
		POINT point;
		GetCursorPos(&point);
		ScreenToClient(window, &point);
		const POINT previous = lastMouse;
		lastMouse = point;
		const bool capture = ImGui::GetCurrentContext() &&
			(ImGui::GetIO().WantCaptureMouse || ImGui::IsAnyItemActive());
		if (capture || (GetAsyncKeyState(VK_RBUTTON) & 0x8000) == 0 || GetFocus() != window)
		{
			cameraNavigating = false;
			return;
		}
		const POINT origin = cameraNavigating ? previous : point;
		cameraNavigating = true;
		cameraYaw += (point.x - origin.x) * .004f * cameraSensitivity;
		cameraPitch =
			frost::clamp(cameraPitch + (point.y - origin.y) * .004f * cameraSensitivity,
						 -toRad(89.0f), toRad(89.0f));
		auto* transform = world.getMut<TransformComponent>(editorCamera);
		transform->rotation = normalize(mul(rotateY(cameraYaw), rotateX(cameraPitch)));
		const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) ? 1.0f : 0.0f; };
		Vec3 movement{down('D') - down('A'), down('E') - down('Q'), down('W') - down('S')};
		const float magnitude = length(movement);
		if (magnitude > 1)
			movement = mul(movement, 1 / magnitude);
		const float speed = cameraSpeed * (down(VK_SHIFT) ? cameraBoost : 1.0f);
		transform->position =
			add(transform->position, mul(mul(movement, transform->rotation), float(delta) * speed));
	}
	void Session::focus()
	{
		if (selection.empty())
			return;
		const Vec3 target = center(*this);
		float radius = 1;
		for (Id id : selection)
		{
			Record* item = find(id);
			if (!item)
				continue;
			radius = std::max(radius, length(sub(position(id), target)));
			if (const auto* mesh = world.get<MeshComponent>(item->entity);
				mesh && isValid(mesh->handle))
			{
				float matrix[16];
				model(matrix, item->entity);
				const auto& bounds = assets.bounds(mesh->handle);
				radius = std::max(
					radius, length(sub(mul(bounds.min, matrix), mul(bounds.max, matrix))) * .5f);
			}
		}
		auto* transform = world.getMut<TransformComponent>(editorCamera);
		const Vec3 forward = mul(Vec3{0, 0, 1}, transform->rotation);
		transform->position = sub(target, mul(forward, radius * 2.5f));
	}
	static Vec3 screenPoint(const Session& session, const Vec3& point)
	{
		float combined[16];
		mtxMul(combined, session.overlay.view, session.overlay.projection);
		const Vec3 projected = mulH(point, combined);
		const auto* display = session.world.getResource<DisplayResource>();
		return {(projected.x + 1) * display->width * .5f, (1 - projected.y) * display->height * .5f,
				projected.z};
	}
	static float segmentDistance(float x, float y, const Vec3& a, const Vec3& b)
	{
		const float dx = b.x - a.x, dy = b.y - a.y, length2 = dx * dx + dy * dy;
		if (length2 < 1e-8f)
			return FLT_MAX;
		const float t = frost::clamp(((x - a.x) * dx + (y - a.y) * dy) / length2, 0.0f, 1.0f);
		const float ox = x - a.x - dx * t, oy = y - a.y - dy * t;
		return frost::sqrt(ox * ox + oy * oy);
	}
	static int gizmoHit(Session& session, int x, int y)
	{
		bool hasTransform = false;
		for (Id id : session.selection) if (auto* item = session.find(id); item && !item->hidden && session.world.get<TransformComponent>(item->entity)) hasTransform = true;
		if (!hasTransform) return -1;
		const Vec3 origin = center(session), projected = screenPoint(session, origin);
		if (projected.z > 1.0f || projected.z < (bgfx::getCaps()->homogeneousDepth ? -1.0f : 0.0f)) return -1;
		const float size = gizmoSize(session, origin);
		if (session.tool == 0)
			for (int normal = 0; normal < 3; ++normal)
			{
				Vec3 corners[4] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}}; planeCorners(session, origin, size, normal, corners);
				for (Vec3& corner : corners) corner = screenPoint(session, corner);
				float area = 0; bool positive = false, negative = false;
				for (int ii = 0; ii < 4; ++ii)
				{
					const Vec3 a = corners[ii], b = corners[(ii + 1) % 4];
					area += a.x * b.y - a.y * b.x;
					const float side = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
					positive |= side > 0; negative |= side < 0;
				}
				if (frost::abs(area) > 32 * gizmoScale() * gizmoScale() && !(positive && negative)) return normal + 3;
			}
		float best = 12 * gizmoScale(); int result = -1;
		for (int index = 0; index < 3; ++index)
		{
			const int segments = session.tool == 1 ? 64 : 1;
			for (int segment = 0; segment < segments; ++segment)
			{
				const Vec3 a = session.tool == 1 ? ringPoint(session, origin, index, segment * kPi2 / 64, size)
					: add(origin, mul(axis(session, index), size * .15f));
				const Vec3 b = session.tool == 1 ? ringPoint(session, origin, index, (segment + 1) * kPi2 / 64, size)
					: add(origin, mul(axis(session, index), size));
				const float distance = segmentDistance(float(x), float(y), screenPoint(session, a), screenPoint(session, b));
				if (distance < best) { best = distance; result = index; }
			}
		}
		return result;
	}
	void Session::pointerDown(int x, int y, bool control)
	{
		if (gameMode || (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse))
			return;
		matrices();
		dragAxis = gizmoHit(*this, x, y);
		if (dragAxis < 0)
		{
			select(pick(float(x), float(y)), control ? 1 : 0);
			return;
		}
		if (tool == 0 && dragAxis >= 3)
		{
			dragPlaneOrigin = center(*this); dragPlaneNormal = axis(*this, dragAxis - 3);
			if (!planePoint(ray(float(x), float(y)), dragPlaneOrigin, dragPlaneNormal, dragPlaneStart)) { dragAxis = -1; return; }
		}
		dragging = true;
		dragX = x;
		dragY = y;
		dragBefore.clear();
		dragAuthored.clear();
		for (Id id : selection)
		{
			Record* item = find(id);
			if (!item)
				continue;
			bool selectedParent = false;
			for (Id parent = item->parent; parent;)
			{
				if (std::find(selection.begin(), selection.end(), parent) != selection.end())
				{
					selectedParent = true;
					break;
				}
				const Record* record = find(parent);
				parent = record ? record->parent : 0;
			}
			if (selectedParent)
				continue;
			if (const auto* transform = world.get<TransformComponent>(item->entity))
			{
				dragBefore.emplace(id, *transform);
				dragAuthored[id] = item->authored["TransformComponent"];
			}
		}
	}
	void Session::pointerMove(int x, int y)
	{
		if (!dragging)
		{
			matrices();
			hoverAxis = x < 0 || y < 0 || (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse)
				? -1 : gizmoHit(*this, x, y);
			return;
		}
		const bool plane = tool == 0 && dragAxis >= 3;
		Vec3 planeDelta = {0, 0, 0};
		if (plane)
		{
			Vec3 point{0, 0, 0};
			if (!planePoint(ray(float(x), float(y)), dragPlaneOrigin, dragPlaneNormal, point)) return;
			const Vec3 a = axis(*this, (dragAxis - 3 + 1) % 3), b = axis(*this, (dragAxis - 3 + 2) % 3);
			float u = dot(sub(point, dragPlaneStart), a), v = dot(sub(point, dragPlaneStart), b);
			if (snapping && snap > 0) { u = std::round(u / snap) * snap; v = std::round(v / snap) * snap; }
			planeDelta = add(mul(a, u), mul(b, v));
		}
		for (const auto& [id, before] : dragBefore)
			if (auto* item = find(id))
				world.insert(item->entity, before);
		const Vec3 origin = center(*this), direction = axis(*this, dragAxis % 3);
		const float size = gizmoSize(*this, origin);
		const Vec3 a = screenPoint(*this, origin),
				   b = screenPoint(*this, add(origin, mul(direction, size)));
		const float dx = b.x - a.x, dy = b.y - a.y, pixels = std::max(1.0f, dx * dx + dy * dy);
		float amount = ((x - dragX) * dx + (y - dragY) * dy) / pixels * size;
		float angle = (x - dragX - y + dragY) * .01f;
		if (snapping)
		{
			amount = std::round(amount / snap) * snap;
			angle = toRad(std::round(toDeg(angle) / snap) * snap);
		}
		for (const auto& [id, before] : dragBefore)
		{
			Record& item = *find(id);
			auto* transform = world.getMut<TransformComponent>(item.entity);
			*transform = before;
			float parent[16], inverse[16];
			model(parent, world.getParent(item.entity));
			mtxInverse(inverse, parent);
			const Vec3 localDirection =
				normalize(sub(mul(add(origin, direction), inverse), mul(origin, inverse)));
			if (tool == 0)
			{
				const Vec3 delta =
					sub(mul(add(origin, plane ? planeDelta : mul(direction, amount)), inverse), mul(origin, inverse));
				transform->position = add(before.position, delta);
			}
			else if (tool == 1)
			{
				const float half = angle * .5f;
				const Quaternion delta{localDirection.x * frost::sin(half),
									   localDirection.y * frost::sin(half),
									   localDirection.z * frost::sin(half), frost::cos(half)};
				transform->rotation = normalize(mul(delta, before.rotation));
				const Vec3 localOrigin = mul(origin, inverse);
				transform->position =
					add(localOrigin, mul(sub(before.position, localOrigin), delta));
			}
			else
			{
				const float factor = std::max(.01f, 1 + amount / size);
				if (dragAxis == 0)
					transform->scale.x = before.scale.x * factor;
				else if (dragAxis == 1)
					transform->scale.y = before.scale.y * factor;
				else
					transform->scale.z = before.scale.z * factor;
			}
		}
		changed();
	}
	void Session::pointerUp(bool cancel)
	{
		if (!dragging)
			return;
		dragging = false;
		const auto before = dragBefore;
		const auto authored = dragAuthored;
		std::map<Id, TransformComponent> after;
		bool difference = false;
		for (const auto& [id, value] : before)
			if (auto* item = find(id))
				if (const auto* transform = world.get<TransformComponent>(item->entity))
				{
					after.emplace(id, *transform);
					difference |= fields(findReflectType("TransformComponent"), &value) !=
								  fields(findReflectType("TransformComponent"), transform);
				}
		if (cancel || !difference)
		{
			for (const auto& [id, value] : before)
				if (auto* item = find(id))
					world.insert(item->entity, value);
			changed();
			return;
		}
		auto apply = [this, before, after, authored](bool forward)
		{
			const auto* type = findReflectType("TransformComponent");
			for (const auto& [id, value] : after)
			{
				auto& item = *find(id);
				auto* live = world.getMut<TransformComponent>(item.entity);
				if (!live)
					continue;
				for (uint32_t index = 0; index < type->numFields; ++index)
				{
					const auto& property = type->fields[index];
					if (property.read(&before.at(id)) == property.read(&value))
						continue;
					property.assign(live, forward ? static_cast<const void*>(&value)
												  : static_cast<const void*>(&before.at(id)));
					item.authored["TransformComponent"][property.name] =
						forward ? property.read(&value) : authored.at(id).at(property.name);
				}
			}
		};
		auto forward = [apply] { apply(true); };
		auto backward = [apply] { apply(false); };
		execute({tool == 0	 ? "Move Entities"
				 : tool == 1 ? "Rotate Entities"
							 : "Scale Entities",
				 forward, backward});
	}
} // namespace frost::editor
