#pragma once

#include "gui/GUITypes.h"
#include "data/CharacterName.h"
#include "data/CharacterGender.h"
#include "data/CharacterAttribute.h"
#include "data/CharacterTrait.h"
#include "util/SearchIndex.h"
#include "text/Context.h"

namespace fig::data
{
	using CharacterRule = fig::string; // for now

	struct ExampleDialogue
	{
		fig::string input;
		fig::string response;

		static auto XmlFields() noexcept
		{
			return Fields(
				Element("Input", &ExampleDialogue::input),
				Element("Response", &ExampleDialogue::response)
			);

			static_assert(IsXmlSerializable<ExampleDialogue>);
		}
	};

	class Character
	{
	public:
		fig::io::FileError LoadFromXml(const fig::path& filename);
		fig::io::FileError LoadFromXml(const fig::string& doc);
		fig::io::FileError LoadFromXml(fig::string_view doc);
		void SaveToXml(fig::bytes& buffer) const;

		std::optional<CharacterAttribute> FindAttribute(const fig::handle& attributeId) const noexcept;
		std::optional<fig::string> GetAttribute(const fig::handle& attributeId) const noexcept;
		const std::vector<CharacterAttribute>& GetAttributes() const noexcept { return _attributes; }
		const CharacterAttribute& SetAttribute(const fig::handle& attributeId, fig::string_view name, fig::string_view content, CharacterAttribute::ValueType format = CharacterAttribute::ValueType::ShortText, CharacterAttribute::Visibility visibility = CharacterAttribute::Visibility::Public, CharacterAttribute::HintFlags flags = {});
		const CharacterAttribute& AddAttribute(const CharacterAttribute& attribute);
		bool RemoveAttribute(const fig::handle& attributeId);
		void ClearAttributes();

		bool HasTrait(const fig::handle& traitId) const noexcept;
		std::optional<CharacterTrait> FindTrait(const fig::handle& traitId) const noexcept;
		const std::vector<CharacterTrait>& GetTraits() const noexcept { return _traits; }
		const CharacterTrait& SetTrait(const fig::handle& traitId, fig::string_view name, fig::string_view content, CharacterTrait::Visibility visibility = CharacterTrait::Visibility::Public);
		bool RemoveTrait(const fig::handle& traitId);
		void ClearTraits();

		void SetTags(const fig::string_list& tags) noexcept;
		void AppendTags(const fig::string_list& tags);
		const fig::string_list& GetTags() const noexcept { return _tags; }

		void SetRules(const std::vector<CharacterRule>& rules) noexcept;
		void AppendRules(const std::vector<CharacterRule>& rules) noexcept;
		void ClearRules() noexcept;
		const std::vector<CharacterRule>& GetRules() const noexcept { return _rules; }

		void SetExampleDialogue(const std::vector<ExampleDialogue>& exampleDialogue) noexcept;
		void AppendExampleDialogue(const std::vector<ExampleDialogue>& exampleDialogue) noexcept;
		void ClearExampleDialogue() noexcept;
		const std::vector<ExampleDialogue>& GetExampleDialogue() const noexcept { return _exampleDialogue; }

		void AddSearchTerm(const fig::string& term);
		const SearchIndex& GetSearchIndex() const noexcept { return _searchIndex; }

		[[nodiscard]] const Context& GetContext() noexcept;
		[[nodiscard]] Context GetContext() const noexcept;

		fig::string GetSpokenName() const noexcept { return name.GetSpokenName(); }
		fig::string GetFullName() const noexcept { return name.GetFullName(); }
		fig::string GetAboutDescription() const noexcept;

		void RebuildSearchIndex();

	public:
		fig::string chatId;	//! @remove?
		CharacterName name;
		Gender gender {};
		Pronouns pronouns { Pronouns::Undefined };
		fig::string brief;
		
		fig::color bgColor {}; //! @todo
		fig::color borderColor {}; //! @todo

		// Meta data
		fig::string creator;
		fig::string about; // User-facing only
		fig::string version;
	
	private:
		void UpdateContext(Context& context) const;

		std::vector<CharacterAttribute> _attributes;
		std::vector<CharacterTrait> _traits;
		std::vector<ExampleDialogue> _exampleDialogue;
		std::vector<CharacterRule> _rules;
		fig::string_list _tags;
		SearchIndex _searchIndex;
		Context _context;
		bool _bDirtyContext {};

	public:
		static auto XmlFields() noexcept;
	};

	class UserPersona : public Character 
	{
	public:
		static UserPersona CreateDefaultUser();
	};
}
