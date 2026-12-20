#pragma once

#include "Figment.h"
#include "tts/TTSTypes.h"

namespace fig::tts
{
	struct VoicePrint
	{
		enum class Source {
			Generated = 0,
			Reference,
		} source;
		fig::uuid modelId {};
		fig::string generationPrompt;
		fig::string referenceText;
		fig::string language;
		std::vector<fig::string> keys;
		uint32_t seed {};

		AudioData audioData;
		
		static constexpr auto SourceMapping = std::array<std::pair<Source, std::string_view>, 2> {
			std::pair { Source::Generated,	"generated" },
			std::pair { Source::Reference,	"reference" },
		};

		static auto XmlFields() noexcept
		{
			using namespace fig::data;
			return Fields(
				Element { "Model",			&VoicePrint::modelId },
				Element { "Source",			&VoicePrint::source,
					[](auto& value) { return enum_serialize(value, VoicePrint::SourceMapping); },
					[](auto& value) { return enum_deserialize(value, VoicePrint::SourceMapping); }
				},
				Element { "Prompt",			&VoicePrint::generationPrompt },
				Element { "Seed",			&VoicePrint::seed },
				Element { "Transcript",		&VoicePrint::referenceText },
				Element { "Language",		&VoicePrint::language },
				Element { "Keys",			&VoicePrint::keys },
				Element { "Data",			&VoicePrint::audioData,
					[](auto&& data) { return data.AsBase64(); },
					[](auto&& data) { return AudioData::FromBase64(data); }
				}
					
			);
			static_assert(IsXmlSerializable<VoicePrint>);
		}
	};
}