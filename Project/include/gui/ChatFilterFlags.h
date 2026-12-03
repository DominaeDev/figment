#pragma once

#include "util/EnumFlags.h"

namespace fig::gui
{
	enum class ChatFilterFlag : int32_t
	{
		Starred			= 1 << 1,
		Hidden			= 1 << 2,
	};
	using ChatFilterFlags = EnumFlags<ChatFilterFlag>;
}