#ifndef FROST_SCENE_REFLECTION_H
#define FROST_SCENE_REFLECTION_H
#include <scene/scene.h>
#include <frost/reflection.h>
#include <string>

namespace frost
{
	inline const ReflectType* findSceneReflectType(const std::string& name)
	{
		if (const auto* type = findReflectType(name.c_str())) return type;
		return findReflectType((name + "Component").c_str());
	}
	inline const ReflectField* findSceneReflectField(const ReflectType* type, const std::string& name)
	{
		if (type)
			for (uint32_t i = 0; i < type->numFields; ++i)
				if (name == type->fields[i].name) return &type->fields[i];
		return nullptr;
	}
}
#endif
