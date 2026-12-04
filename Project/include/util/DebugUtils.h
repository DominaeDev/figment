#pragma once

#include "Figment.h"

namespace fig
{
	class DebugUtility
	{
	public:
		static void Initialize();

		static void CreateNewProfile(const fig::string& name = "New profile", const fig::string& password = "");
		static void ResetProfile(const fig::uuid& profileId);
		static void ChangePassword(fig::string_view oldPassword, fig::string_view newPassword);
		static void ImportTestCharacters(const fig::path& path, size_t max_count = 0uz);
		static void ImportTestScenario();
		static void ShuffleCards();
		static void CreateModelSettings();
		static void EraseChats();
		static void GenerateUUIDs(size_t count);
		static void CreateFolders();
		static void DebugCharacter(const fig::uuid& characterId);
		static void DebugChat(const fig::uuid& chatLogId);
		static void DeleteOrphanedFiles();
	};
}