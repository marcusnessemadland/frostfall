/*
 * Copyright 2026-2027 Marcus Nesse Madland. All rights reserved.
 * License: See LICENSE in the project root.
 */
#ifndef FROST_EDITOR_WIRE_H
#define FROST_EDITOR_WIRE_H
#include <cstdint>
#include <string>
#include <vector>
#include <cstdio>

namespace frost::editor
{
	/// Private, same-process ABI. Text arguments are UTF-8 and percent escaped, one per line.
	struct Bridge
	{
		void* context;
		const char*(__cdecl* request)(void*, const char*);
		uint32_t(__cdecl* tick)(void*, double);
		void* window;
	};
	inline std::string quote(const std::string& text)
	{
		std::string result = "\"";
		for (unsigned char ch : text)
		{
			switch (ch)
			{
			case '\\':
				result += "\\\\";
				break;
			case '"':
				result += "\\\"";
				break;
			case '\n':
				result += "\\n";
				break;
			case '\r':
				result += "\\r";
				break;
			case '\t':
				result += "\\t";
				break;
			default:
				if (ch < 32)
				{
					char escaped[7];
					std::snprintf(escaped, sizeof(escaped), "\\u%04x", ch);
					result += escaped;
				}
				else
				{
					result += char(ch);
				}
			}
		}
		return result + '"';
	}
	inline std::string unescape(const std::string& text)
	{
		const auto digit = [](char ch)
		{
			return ch >= '0' && ch <= '9'	? ch - '0'
				   : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10
				   : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
											: -1;
		};
		std::string result;
		for (size_t ii = 0; ii < text.size(); ++ii)
		{
			if (text[ii] == '%' && ii + 2 < text.size() && digit(text[ii + 1]) >= 0 &&
				digit(text[ii + 2]) >= 0)
			{
				result += char(digit(text[ii + 1]) * 16 + digit(text[ii + 2]));
				ii += 2;
			}
			else
			{
				result += text[ii];
			}
		}
		return result;
	}
	inline std::vector<std::string> arguments(const char* request)
	{
		std::vector<std::string> result;
		std::string text(request);
		for (size_t begin = 0;;)
		{
			const auto end = text.find('\n', begin);
			result.push_back(unescape(text.substr(begin, end - begin)));
			if (end == std::string::npos)
			{
				break;
			}
			begin = end + 1;
		}
		return result;
	}
} // namespace frost::editor
#endif
