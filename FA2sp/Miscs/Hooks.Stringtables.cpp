#include <CMixFile.h>
#include <CLoading.h>
#include <CINI.h>
#include <FAMemory.h>
#include <CFinalSunApp.h>
#include <CFinalSunDlg.h>

#include "../Helpers/STDHelpers.h"
#include "../FA2sp.h"
#include "StringtableLoader.h"
#include "CsfText.h"
#include "Hooks.INI.h"

#include <map>
#include <fstream>
#include "../Helpers/TheaterHelpers.h"
#include "../Ext/CFinalSunApp/Body.h"
#include "../Ext/CFinalSunDlg/Body.h"
#include "../Ext/CLoading/Body.h"
#include "../Ext/CLoading/AssetLookup.h"
#include "../ExtraWindow/CCsfEditor/CCsfEditor.h"
#include "../ExtraWindow/CNewINIEditor/CNewINIEditor.h"
#include "../ExtraWindow/CNewTrigger/CNewTrigger.h"

wchar_t StringtableLoader::pStringBuffer[0x400] = {};
FMap<FString> StringtableLoader::CSFFiles_Stringtable;
FMap<FString> StringtableLoader::CSFBase_Stringtable;
FMap<FString> StringtableLoader::MapStringTables;
FMap<FString> StringtableLoader::MapStringTableRawKeys;
FMap<FString> StringtableLoader::RulesStringTables;

FString StringtableLoader::QueryUIName(const char* pRegName, bool bOnlyOneLine)
{
    auto uiname = Variables::RulesMap.GetString(pRegName, "UIName", "");
    uiname.MakeLower();
    FString ccstring = "";
    if (uiname != "" && StringtableLoader::CSFFiles_Stringtable.find(uiname) != StringtableLoader::CSFFiles_Stringtable.end())
        ccstring = StringtableLoader::CSFFiles_Stringtable[uiname];
    if (ccstring == "")
        ccstring = Variables::RulesMap.GetString(pRegName, "Name", "");
    if (ccstring == "")
        ccstring = "MISSING";

    if (uiname.Find("nostr:") == 0) {
        ccstring = Variables::RulesMap.GetString(pRegName, "UIName", "").Mid(6);
    }

    auto lang = FinalAlertConfig::Language + "-";
    auto theater = TheaterHelpers::GetCurrentSuffix();
    theater.MakeUpper();
    theater = "RenameID" + theater;
    if (auto pString = CINI::FALanguage().TryGetString(lang + theater, pRegName))
    {
        ccstring = *pString;
    }
    else
    {
        if (auto pString = CINI::FALanguage().TryGetString(lang + "RenameID", pRegName))
        {
            ccstring = *pString;
        }
    }

    if (bOnlyOneLine)
    {
        ccstring.Replace("\r", "");
        int idx = ccstring.Find('\n');
        return idx == -1 ? ccstring : ccstring.Mid(0, idx);
    }

    return ccstring;
}

DEFINE_HOOK(4B2610, QueryUIName, 7)
{
    GET_STACK(char*, pRegName, 0x4);

    FString ccstring = StringtableLoader::QueryUIName(pRegName);

    memset(StringtableLoader::pStringBuffer, 0, sizeof(StringtableLoader::pStringBuffer));

    int len = MultiByteToWideChar(
        CP_ACP, 0,
        ccstring.c_str(), -1,
        StringtableLoader::pStringBuffer,
        0x400
    );

    if (len == 0) {
        StringtableLoader::pStringBuffer[0] = L'\0';
    }

    R->EAX(StringtableLoader::pStringBuffer);
    return 0x4B33EB;
}

DEFINE_HOOK(492C40, CSFFiles_Stringtables_Support, 7)
{
    CFinalSunDlg::LastSucceededOperation = 9;
    StringtableLoader::CSFFiles_Stringtable.clear();
    StringtableLoader::LoadCSFFiles();
    Logger::Debug("Successfully loaded %d csf labels.\n", StringtableLoader::CSFFiles_Stringtable.size());

    return 0x494341;
}

void StringtableLoader::LoadCSFFiles()
{
    AssetLookup::Batch batch("Stringtables");
    Files.clear();
    CSFBase_Stringtable.clear();
    CSFFiles_Stringtable.clear();
    ++Revision;
    char nameBuffer[0x400];
    if (CLoading::HasMdFile())
        strcpy_s(nameBuffer, CINI::FAData->GetString("Filenames", "CSFYR", "RA2MD.CSF"));
    else
        strcpy_s(nameBuffer, CINI::FAData->GetString("Filenames", "CSF", "RA2.CSF"));
    LoadCSFFile(nameBuffer);
    char stringtable[20];
    for (int i = 0; i <= 99; ++i)
    {
        sprintf_s(stringtable, "stringtable%02d.csf", i);
        LoadCSFFile(stringtable);
    }
    for (int i = 0; i <= 99; ++i)
    {
        sprintf_s(stringtable, "stringtable%02d.llf", i);
        LoadCSFFile(stringtable);
    }
    for (int i = 0; i <= 99; ++i)
    {
        sprintf_s(stringtable, "lcstring%02d.ecs", i);
        LoadCSFFile(stringtable);
    }

    auto loadTranslatedCsf = [](const char* name)
    {
        auto fullName = FinalAlertConfig::Language + "-" + name;
        if (LoadCSFFile(fullName))
            return;
        LoadCSFFile(name);
    };

    loadTranslatedCsf("fa2extra.csf");
    loadTranslatedCsf("fa2extra.llf");
    loadTranslatedCsf("fa2extra.ecs");
    if (ExtConfigs::LoadCivilianStringtable)
    {
        loadTranslatedCsf("fa2civilian.csf");
        loadTranslatedCsf("fa2civilian.llf");
        loadTranslatedCsf("fa2civilian.ecs");
    }

    if (auto pSection = CINI::FAData->GetSection("ExtraStringtables"))
    {
        std::map<int, FString> collector;

        for (const auto& [key, index] : pSection->GetIndices())
            collector[index] = key;

        for (const auto& [_, key] : collector)
        {
            LoadCSFFile(key, CINI::FAData->GetBool("ExtraStringtables", key));
        }
    }

    LoadCustomStringTables();
}

static FString DecodeStringTableValue(const char* raw)
{
    FString result;
    if (!raw)
        return result;

    for (const char* p = raw; *p; ++p)
    {
        if (*p == '\r' && p[1] == '\n')
            continue;
        if (*p == '\\' && p[1])
        {
            switch (p[1])
            {
            case 'n': result.push_back('\n'); ++p; continue;
            case 't': result.push_back('\t'); ++p; continue;
            case '\\': result.push_back('\\'); ++p; continue;
            case ';': result.push_back(';'); ++p; continue;
            default: break;
            }
        }
        result.push_back(*p);
    }
    return result;
}

void StringtableLoader::LoadCustomStringTables()
{
    auto load = [](CINI* ini, FMap<FString>& target, FMap<FString>* rawKeys)
    {
        target.clear();
        if (rawKeys)
            rawKeys->clear();
        if (!ini)
            return;
        auto pSection = ini->GetSection("StringTables");
        if (!pSection)
            return;
        for (const auto& [rawKey, rawValue] : pSection->GetEntities())
        {
            const auto key = Csf::Key(rawKey.GetString());
            if (key.empty())
                continue;
            target[key.c_str()] = DecodeStringTableValue(rawValue.GetString());
            if (rawKeys)
                (*rawKeys)[key.c_str()] = rawKey.GetString();
        }
    };

    load(&CINI::Rules(), RulesStringTables, nullptr);
    load(&CINIExt::CurrentDocument, MapStringTables, &MapStringTableRawKeys);

    CSFFiles_Stringtable = CSFBase_Stringtable;
    for (const auto& [key, value] : RulesStringTables)
        CSFFiles_Stringtable[key] = value;
    for (const auto& [key, value] : MapStringTables)
        CSFFiles_Stringtable[key] = value;
    ++Revision;
}

void StringtableLoader::RefreshEditors(bool refreshIniEditor, bool refreshCsfEditor)
{
    if (CFinalSunDlg::Instance)
    {
        if (auto view = (CViewObjectsExt*)CFinalSunDlg::Instance->MyViewFrame.pViewObjects)
            view->Redraw();
    }
    for (auto& trigger : CNewTrigger::Instance)
    {
        if (IsWindowVisible(trigger.GetHandle()))
        {
            trigger.OnSelchangeEventListbox(false);
            trigger.OnSelchangeActionListbox(false);
        }
    }
    if (refreshIniEditor && CNewINIEditor::GetHandle() && IsWindowVisible(CNewINIEditor::GetHandle()))
        ::SendMessage(CNewINIEditor::GetHandle(), 114514, 0, 0);
    if (refreshCsfEditor && CCsfEditor::GetHandle() && IsWindowVisible(CCsfEditor::GetHandle()))
        ::SendMessage(CCsfEditor::GetHandle(), 114516, 0, 0);
}

static std::wstring NormalizeStringTableText(const std::wstring& text)
{
    std::wstring normalized;
    normalized.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == L'\r')
        {
            if (i + 1 < text.size() && text[i + 1] == L'\n')
                ++i;
            normalized.push_back(L'\n');
        }
        else
        {
            normalized.push_back(text[i]);
        }
    }
    return normalized;
}

static FString EscapeStringTableText(const std::wstring& normalized)
{
    const std::string bytes = Csf::EncodeString(normalized, CP_ACP);
    FString result;
    result.reserve(bytes.size());
    for (char ch : bytes)
    {
        switch (ch)
        {
        case '\\': result += "\\\\"; break;
        case ';': result += "\\;"; break;
        case '\n': result += "\\n"; break;
        case '\t': result += "\\t"; break;
        default: result.push_back(ch); break;
        }
    }
    return result;
}

FString StringtableLoader::EncodeStringTableValue(const std::wstring& text)
{
    return EscapeStringTableText(NormalizeStringTableText(text));
}

void StringtableLoader::SetMapStringTable(const std::string& label, const std::wstring& text)
{
    const std::string key = Csf::Key(label);
    if (key.empty())
        return;

    auto* document = &CINIExt::CurrentDocument;
    FString writtenKey = label.c_str();
    if (auto it = MapStringTableRawKeys.find(key.c_str()); it != MapStringTableRawKeys.end())
        writtenKey = it->second;
    else
        MapStringTableRawKeys[key.c_str()] = writtenKey;

    const std::wstring normalized = NormalizeStringTableText(text);
    const FString encoded = EscapeStringTableText(normalized);
    document->WriteString("StringTables", writtenKey.c_str(), encoded.c_str());
    const FString decoded = Csf::EncodeString(normalized, CP_ACP).c_str();
    MapStringTables[key.c_str()] = decoded;
    CSFFiles_Stringtable[key.c_str()] = decoded;
}

void StringtableLoader::EraseMapStringTable(const std::string& label)
{
    const std::string key = Csf::Key(label);
    if (key.empty())
        return;

    auto* document = &CINIExt::CurrentDocument;
    FString writtenKey = key.c_str();
    if (auto it = MapStringTableRawKeys.find(key.c_str()); it != MapStringTableRawKeys.end())
        writtenKey = it->second;
    document->DeleteKey("StringTables", writtenKey.c_str());
    MapStringTableRawKeys.erase(key.c_str());
    MapStringTables.erase(key.c_str());

    CSFFiles_Stringtable.erase(key.c_str());
    if (auto it = RulesStringTables.find(key.c_str()); it != RulesStringTables.end())
        CSFFiles_Stringtable[key.c_str()] = it->second;
    else if (auto it = CSFBase_Stringtable.find(key.c_str()); it != CSFBase_Stringtable.end())
        CSFFiles_Stringtable[key.c_str()] = it->second;

    if (MapStringTables.empty())
    {
        if (auto pSection = document->GetSection("StringTables"); pSection && !pSection->GetEntities().size())
            document->DeleteSection("StringTables");
    }
}

bool StringtableLoader::LoadCSFFile(const char* pName, bool fa2path)
{
    File file;
    file.name = AssetLookup::BaseName(pName);
    if (!AssetLookup::ReadLocated(pName, fa2path, file.original, file.path, file.archive))
        return false;
    if (!Csf::TextTable::Parse(Csf::FileFormat(file.name), file.original, file.data))
    {
        Logger::Error("Invalid string table: %s\n", pName);
        return false;
    }
    // The host hook and all editor queries use the merged in-memory table.
    for (const auto& entry : file.data.entries)
        CSFBase_Stringtable[Csf::Key(entry.label).c_str()] = Csf::EncodeString(entry.Text(), CP_ACP).c_str();
    Files.emplace_back(std::move(file));
    return true;
}
