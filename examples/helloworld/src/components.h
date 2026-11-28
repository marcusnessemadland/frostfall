/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_EXAMPLE_COMPONENTS_H
#define FROST_EXAMPLE_COMPONENTS_H
#include <frost/reflection.h>
namespace
{
	struct NameComponent
	{
		std::string name;
		FROST_REFLECT(NameComponent, name);
	};
} // namespace
#endif
