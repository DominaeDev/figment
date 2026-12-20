#pragma once

#include "data/CharacterGender.h"
#include "io/XmlData.h"
#include "tts/VoicePrint.h"

namespace fig::data
{
	struct VoiceSettings : public XmlData<"VoiceSettings", 0>
	{
		fig::string name;
		fig::tts::VoicePrint voicePrint;

		static auto XmlFields() noexcept
		{
			return Fields(
				Element { "Name",			&VoiceSettings::name },
				Element { "Voice",			&VoiceSettings::voicePrint}
			);

			static_assert(IsXmlSerializable<VoiceSettings>);
		}
	};
}
