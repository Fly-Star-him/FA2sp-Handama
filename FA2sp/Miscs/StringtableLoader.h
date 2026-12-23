#pragma once
#include "../FA2sp.h"

#include <map>
#include <fstream>

class StringtableLoader
{
public:
    static void LoadCSFFiles();
    static bool LoadCSFFile(const char* pName, bool fa2path = false);
    static std::vector<FString> GetLinesFromBuffer(char* buffer, DWORD size);
    static bool ParseCSFFile(char* buffer, DWORD size);
    static bool ParseLLFFile(std::vector<FString>& ret);
    static bool ParseECSFile(std::vector<FString>& ret);
    static bool ParseINIFile(CINI* ini);
    static void WriteCSFFile();
    static bool LoadToBuffer();
    static FString QueryUIName(const char* pRegName, bool bOnlyOneLine = false);

    // 地图 [StringTables] 段的自定义 CSF（高优先级，覆盖 CSF 文件条目）。
    // 仅地图里写的这些条目可在编辑器中修改/添加；其他 CSF 文件条目保持只读。
    static void LoadMapStringtables();
    static bool IsMapCustomLabel(const FString& label);
    static bool SetMapCustomStringtable(const FString& label, const FString& text);
    static bool DeleteMapCustomStringtable(const FString& label);
    static FString GetMapCustomOriginalKey(const FString& label);

    static FMap<FString> CSFFiles_Stringtable;
    static FMap<FString> MapCustomStringtable;      // 小写标签 -> 文本
    static FMap<FString> MapCustomOriginalKeys;     // 小写标签 -> 地图原始 key（保留大小写）
    static char* pEDIBuffer;
    static wchar_t pStringBuffer[0x400];
    static bool bLoadRes;
};