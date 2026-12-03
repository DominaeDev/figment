#pragma once

#include "util/EnumFlags.h"

namespace fig::gui
{
	enum class FilterFlag : int32_t
	{
		GenderMale		= 1 << 0,
		GenderFemale	= 1 << 1,
		GenderOther		= 1 << 2,

		New				= 1 << 4,
		Starred			= 1 << 5,
		Chats			= 1 << 6,
		Voiced			= 1 << 7,
		Hidden			= 1 << 8,
		SourceCreated	= 1 << 9,
		SourceImported	= 1 << 10,
	};
	using FilterFlags = EnumFlags<FilterFlag>;
}