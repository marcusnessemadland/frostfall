/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_REFLECTION_H_HEADER_GUARD
#define FROST_REFLECTION_H_HEADER_GUARD

#include <frost/ecs.h>
#include <frost/math.h>
#include <frost/guid.h>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

namespace frost
{

	/// Opt-in property metadata. It has no dependency on an editor or UI toolkit.
	enum class ReflectKind : uint8_t
	{
		Bool,
		Signed,
		Unsigned,
		Float,
		Vector,
		Quaternion,
		String,
		Enum,
		Entity,
		Asset
	};
	struct ReflectEnum
	{
		const char* const* names = nullptr;
		uint32_t count = 0;
	};
	template <typename Ty> ReflectEnum reflectEnum(Ty)
	{
		return {};
	}

	struct ReflectField
	{
		const char* name;
		ReflectKind kind;
		uint32_t count;
		ReflectEnum values;
		std::string (*read)(const void*);
		bool (*write)(void*, const char*);
		void (*assign)(void*, const void*);
		uint32_t assetType = 0;
		bool (*writeResolvedAsset)(void*, uint16_t) = nullptr;
		void (*writeEntity)(void*, Entity) = nullptr;
	};

	struct ReflectType
	{
		const char* name;
		const EcsType* ecsType;
		const ReflectField* fields;
		uint32_t numFields;
		const void* (*get)(const World&, Entity);
		void* (*getMut)(World&, Entity);
		const void* (*getResource)(const World&);
		void* (*getResourceMut)(World&);
		void (*insert)(World&, Entity, const void*);
		bool (*remove)(World&, Entity);
		void* (*copy)(const void*);
		void (*assign)(void*, const void*);
		void (*destroy)(void*);
		ReflectType* next = nullptr;
	};

	/// Registry identity is process local; persistent formats must use their own stable schema IDs.
	inline ReflectType* s_reflectTypes = nullptr;
	inline bool registerReflectType(ReflectType* _type)
	{
		for (auto* it = s_reflectTypes; it; it = it->next)
		{
			if (it->ecsType == _type->ecsType)
			{
				return true;
			}
		}
		_type->next = s_reflectTypes;
		s_reflectTypes = _type;
		return true;
	}
	inline const ReflectType* getReflectTypes()
	{
		return s_reflectTypes;
	}
	inline const ReflectType* findReflectType(const char* _name)
	{
		for (auto* it = s_reflectTypes; it; it = it->next)
		{
			if (0 == std::strcmp(it->name, _name))
			{
				return it;
			}
		}
		return nullptr;
	}

	inline const ReflectField* findReflectField(const ReflectType* _type, const char* _name)
	{
		if (nullptr != _type)
		{
			for (uint32_t ii = 0; ii < _type->numFields; ++ii)
			{
				if (0 == std::strcmp(_type->fields[ii].name, _name))
				{
					return &_type->fields[ii];
				}
			}
		}
		return nullptr;
	}

	/// Specialize for application handles. Resolution is supplied by the asset owner.
	template <typename Ty> struct ReflectAsset
	{
		static constexpr bool enabled = false;
	};
	template <typename Ty> struct ReflectHandle
	{
		static constexpr bool enabled = true;
		inline static Guid (*guid)(Ty) = nullptr;
		inline static bool (*resolve)(const char*, Ty&) = nullptr;
		static std::string read(Ty _value)
		{
			if (!isValid(_value) || !guid)
			{
				return "none";
			}
			char text[37];
			toString(text, sizeof(text), guid(_value));
			return text;
		}
		static bool write(Ty& _value, const char* _text)
		{
			if (0 == std::strcmp(_text, "none") || *_text == '\0')
			{
				_value = {};
				return true;
			}
			return resolve && resolve(_text, _value);
		}
	};

	namespace reflect_detail
	{
		template <typename Ty> std::string number(Ty _value)
		{
			char bytes[64];
			const auto result = std::to_chars(bytes, bytes + sizeof(bytes), _value);
			return result.ec == std::errc{} ? std::string(bytes, result.ptr) : std::string{};
		}
		template <typename Ty> bool parse(const char* _text, Ty& _value)
		{
			const char* end = _text + std::strlen(_text);
			Ty value{};
			const auto result = std::from_chars(_text, end, value);
			if (result.ec != std::errc{} || result.ptr != end)
			{
				return false;
			}
			if constexpr (std::is_floating_point_v<Ty>)
			{
				if (!std::isfinite(value))
				{
					return false;
				}
			}
			_value = value;
			return true;
		}
		inline bool floats(const char* _text, float* _values, uint32_t _count)
		{
			const char* end = _text + std::strlen(_text);
			for (uint32_t ii = 0; ii < _count; ++ii)
			{
				while (_text != end && (*_text == ' ' || *_text == ','))
				{
					++_text;
				}
				const auto result = std::from_chars(_text, end, _values[ii]);
				if (result.ec != std::errc{} || !std::isfinite(_values[ii]))
				{
					return false;
				}
				_text = result.ptr;
			}
			while (_text != end && *_text == ' ')
			{
				++_text;
			}
			return _text == end;
		}
		template <typename Ty> ReflectEnum enumInfo()
		{
			if constexpr (std::is_enum_v<Ty>)
			{
				return reflectEnum(static_cast<Ty>(0));
			}
			else
			{
				return {};
			}
		}
		template <typename Ty> constexpr ReflectKind kind()
		{
			if constexpr (std::is_same_v<Ty, bool>)
			{
				return ReflectKind::Bool;
			}
			else if constexpr (std::is_enum_v<Ty>)
			{
				return ReflectKind::Enum;
			}
			else if constexpr (std::is_integral_v<Ty>)
			{
				return std::is_signed_v<Ty> ? ReflectKind::Signed : ReflectKind::Unsigned;
			}
			else if constexpr (std::is_floating_point_v<Ty>)
			{
				return ReflectKind::Float;
			}
			else if constexpr (std::is_same_v<Ty, Vec3>)
			{
				return ReflectKind::Vector;
			}
			else if constexpr (std::is_same_v<Ty, Quaternion>)
			{
				return ReflectKind::Quaternion;
			}
			else if constexpr (std::is_same_v<Ty, Entity>)
			{
				return ReflectKind::Entity;
			}
			else if constexpr (ReflectAsset<Ty>::enabled)
			{
				return ReflectKind::Asset;
			}
			else
			{
				static_assert(std::is_same_v<Ty, std::string>,
							  "Unsupported reflected property type");
				return ReflectKind::String;
			}
		}
		template <typename Ty> std::string read(const Ty& _value)
		{
			if constexpr (std::is_same_v<Ty, bool>)
			{
				return _value ? "true" : "false";
			}
			else if constexpr (std::is_enum_v<Ty>)
			{
				return number(static_cast<std::underlying_type_t<Ty>>(_value));
			}
			else if constexpr (std::is_arithmetic_v<Ty>)
			{
				return number(_value);
			}
			else if constexpr (std::is_same_v<Ty, std::string>)
			{
				return _value;
			}
			else if constexpr (std::is_same_v<Ty, Entity>)
			{
				return number(_value.idx) + ":" + number(_value.generation);
			}
			else if constexpr (ReflectAsset<Ty>::enabled)
			{
				return ReflectAsset<Ty>::read(_value);
			}
			else
			{
				std::string result =
					number(_value.x) + " " + number(_value.y) + " " + number(_value.z);
				if constexpr (std::is_same_v<Ty, Quaternion>)
				{
					result += " " + number(_value.w);
				}
				return result;
			}
		}
		template <typename Ty> bool write(Ty& _value, const char* _text)
		{
			if constexpr (std::is_same_v<Ty, bool>)
			{
				if (!std::strcmp(_text, "true") || !std::strcmp(_text, "1"))
				{
					_value = true;
					return true;
				}
				if (!std::strcmp(_text, "false") || !std::strcmp(_text, "0"))
				{
					_value = false;
					return true;
				}
				return false;
			}
			else if constexpr (std::is_enum_v<Ty>)
			{
				std::underlying_type_t<Ty> value;
				if (!parse(_text, value))
				{
					return false;
				}
				const ReflectEnum options = reflectEnum(Ty{});
				if (options.count && (value < 0 || uint64_t(value) >= options.count))
				{
					return false;
				}
				_value = static_cast<Ty>(value);
				return true;
			}
			else if constexpr (std::is_arithmetic_v<Ty>)
			{
				return parse(_text, _value);
			}
			else if constexpr (std::is_same_v<Ty, std::string>)
			{
				_value = _text;
				return true;
			}
			else if constexpr (ReflectAsset<Ty>::enabled)
			{
				return ReflectAsset<Ty>::write(_value, _text);
			}
			else if constexpr (std::is_same_v<Ty, Entity>)
			{
				const std::string text(_text);
				const auto split = text.find(':');
				if (split == std::string::npos)
				{
					return false;
				}
				Entity value;
				if (!parse(text.substr(0, split).c_str(), value.idx) ||
					!parse(text.c_str() + split + 1, value.generation))
				{
					return false;
				}
				_value = value;
				return true;
			}
			else
			{
				float values[4];
				if (!floats(_text, values, std::is_same_v<Ty, Quaternion> ? 4 : 3))
				{
					return false;
				}
				if constexpr (std::is_same_v<Ty, Quaternion>)
				{
					const float length = values[0] * values[0] + values[1] * values[1] +
										 values[2] * values[2] + values[3] * values[3];
					if (length < 1e-12f)
					{
						return false;
					}
					_value = normalize(Quaternion{values[0], values[1], values[2], values[3]});
				}
				else
				{
					_value = {values[0], values[1], values[2]};
				}
				return true;
			}
		}

		template <typename Owner, typename Ty, Ty Owner::* Member>
		ReflectField field(const char* _name)
		{
			ReflectField result{_name,
					kind<Ty>(),
					std::is_same_v<Ty, Vec3>		 ? 3u
					: std::is_same_v<Ty, Quaternion> ? 4u
													 : 1u,
					enumInfo<Ty>(),
					[](const void* object)
					{ return read(static_cast<const Owner*>(object)->*Member); },
					[](void* object, const char* text)
					{ return write(static_cast<Owner*>(object)->*Member, text); },
					[](void* object, const void* source)
					{
						static_cast<Owner*>(object)->*Member =
							static_cast<const Owner*>(source)->*Member;
					}};
			if constexpr (std::is_same_v<Ty, Entity>)
				result.writeEntity = [](void* object, Entity value) { static_cast<Owner*>(object)->*Member = value; };
			if constexpr (ReflectAsset<Ty>::enabled && requires(Ty value) { value.idx; })
			{
				if constexpr (requires { ReflectAsset<Ty>::assetType; })
					result.assetType = ReflectAsset<Ty>::assetType;
				result.writeResolvedAsset = [](void* object, uint16_t index)
				{ static_cast<Owner*>(object)->*Member = Ty{index}; return true; };
			}
			return result;
		}
		template <typename Ty>
		ReflectType type(const char* _name, const ReflectField* _fields, uint32_t _count)
		{
			return {_name,
					getEcsType<Ty>(),
					_fields,
					_count,
					[](const World& world, Entity entity) -> const void*
					{ return world.get<Ty>(entity); },
					[](World& world, Entity entity) -> void* { return world.getMut<Ty>(entity); },
					[](const World& world) -> const void* { return world.getResource<Ty>(); },
					[](World& world) -> void* { return world.getResourceMut<Ty>(); },
					[](World& world, Entity entity, const void* value)
					{ world.insert(entity, value ? *static_cast<const Ty*>(value) : Ty{}); },
					[](World& world, Entity entity) { return world.remove<Ty>(entity); },
					[](const void* value) -> void*
					{ return value ? new Ty(*static_cast<const Ty*>(value)) : new Ty(); },
					[](void* target, const void* source)
					{ *static_cast<Ty*>(target) = *static_cast<const Ty*>(source); },
					[](void* value) { delete static_cast<Ty*>(value); }};
		}
	} // namespace reflect_detail
} // namespace frost

// Component declarations stay ordinary aggregate structs. Only named fields are exposed.
#define FROST_REFLECT_FIELD(_member)                                                               \
	frost::reflect_detail::field<FrostReflectSelf, decltype(FrostReflectSelf::_member),            \
								 &FrostReflectSelf::_member>(#_member)
#define FROST_REFLECT_MAP_1(a) FROST_REFLECT_FIELD(a)
#define FROST_REFLECT_MAP_2(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_1(__VA_ARGS__)
#define FROST_REFLECT_MAP_3(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_2(__VA_ARGS__)
#define FROST_REFLECT_MAP_4(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_3(__VA_ARGS__)
#define FROST_REFLECT_MAP_5(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_4(__VA_ARGS__)
#define FROST_REFLECT_MAP_6(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_5(__VA_ARGS__)
#define FROST_REFLECT_MAP_7(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_6(__VA_ARGS__)
#define FROST_REFLECT_MAP_8(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_7(__VA_ARGS__)
#define FROST_REFLECT_MAP_9(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_8(__VA_ARGS__)
#define FROST_REFLECT_MAP_10(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_9(__VA_ARGS__)
#define FROST_REFLECT_MAP_11(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_10(__VA_ARGS__)
#define FROST_REFLECT_MAP_12(a, ...) FROST_REFLECT_FIELD(a), FROST_REFLECT_MAP_11(__VA_ARGS__)
#define FROST_REFLECT_PICK(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, NAME, ...) NAME
#define FROST_REFLECT_FIELDS(...)                                                                  \
	FROST_REFLECT_PICK(__VA_ARGS__, FROST_REFLECT_MAP_12, FROST_REFLECT_MAP_11,                    \
					   FROST_REFLECT_MAP_10, FROST_REFLECT_MAP_9, FROST_REFLECT_MAP_8,             \
					   FROST_REFLECT_MAP_7, FROST_REFLECT_MAP_6, FROST_REFLECT_MAP_5,              \
					   FROST_REFLECT_MAP_4, FROST_REFLECT_MAP_3, FROST_REFLECT_MAP_2,              \
					   FROST_REFLECT_MAP_1)(__VA_ARGS__)
#define FROST_REFLECT(_type, ...)                                                                  \
	static frost::ReflectType& reflect()                                                           \
	{                                                                                              \
		using FrostReflectSelf = _type;                                                            \
		static const frost::ReflectField fields[] = {FROST_REFLECT_FIELDS(__VA_ARGS__)};           \
		static frost::ReflectType type = frost::reflect_detail::type<_type>(                       \
			#_type, fields, uint32_t(sizeof(fields) / sizeof(fields[0])));                         \
		return type;                                                                               \
	}                                                                                              \
	inline static const bool frostReflected = frost::registerReflectType(&reflect())

// Values are consecutive from zero. Non-contiguous enums can remain numeric properties.
#define FROST_REFLECT_ENUM(_type, ...)                                                             \
	inline frost::ReflectEnum reflectEnum(_type)                                                   \
	{                                                                                              \
		static const char* names[] = {__VA_ARGS__};                                                \
		return {names, uint32_t(sizeof(names) / sizeof(names[0]))};                                \
	}

#endif // FROST_REFLECTION_H_HEADER_GUARD
