#pragma once
#include "../FA2sp.h"

#include "CsfDocument.h"
#include <map>
#include <fstream>

class StringtableLoader
{
public:
    static void LoadCSFFiles();
    static bool LoadCSFFile(const char* pName, bool fa2path = false);
    static void LoadCustomStringTables();
    static void RefreshEditors(bool refreshIniEditor = true, bool refreshCsfEditor = true);
    static FString EncodeStringTableValue(const std::wstring& text);
    static void SetMapStringTable(const std::string& label, const std::wstring& text);
    static void EraseMapStringTable(const std::string& label);
    struct File
    {
        std::string name, path, archive, original;
        Csf::Document data;
    };
    static inline std::vector<File> Files;
    static inline unsigned Revision = 0;
    static FString QueryUIName(const char* pRegName, bool bOnlyOneLine = false);

    static FMap<FString> CSFFiles_Stringtable;
    static FMap<FString> CSFBase_Stringtable;
    static FMap<FString> MapStringTables;
    static FMap<FString> MapStringTableRawKeys;
    static FMap<FString> RulesStringTables;
    static wchar_t pStringBuffer[0x400];
};