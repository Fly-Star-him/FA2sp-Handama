#pragma once

#include <FA2PP.h>
#include <map>
#include <vector>
#include <string>
#include <regex>
#include "../../Ext/CFinalSunDlg/Body.h"

// A static window class
class CCsfEditor
{
public:
    enum Controls {
        SelectedCSF = 1001, 
        NewFile = 1002,
        Search = 1004, 
        Add = 1005, 
        Clone = 1006,
        Delete = 1007, 
        CSFViewer = 1008, 
        CSFEditor = 1009, 
        Save = 1011, 
        SetLabel = 1013, 
        Reload = 1015,
        Apply = 1016,
        Edit = 1017
    };
    static void Create(CFinalSunDlg* pWnd);

    static HWND GetHandle()
    {
        return CCsfEditor::m_hwnd;
    }
    static bool OnEnterKeyDown(HWND& hWnd);

protected:
    static void Initialize(HWND& hWnd);
    static void Close(HWND& hWnd);
    static void Update(HWND& hWnd);
    static void BuildDisplayData();  
    static void RefreshListView();
    static void OnEditchangeSearch();
    static void OnViewerSelectedChange(NMHDR* pNMHDR);
    static void OnClickApply();
    static void OnClickAddCustom();
    static void OnClickEditCustom();
    static void OnClickDeleteCustom();
    static void OnEditCustomEntry(int index);
    static void DeleteSelectedCustomEntry();
    static int GetSelectedDisplayIndex();
    static void UpdateCustomButtonState();
    static bool ShowCustomEntryDialog(FString& label, FString& text, bool labelReadOnly);
    static void RefreshCustomList(const FString& selectLabel);

    static LRESULT CALLBACK ListViewSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static BOOL CALLBACK DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

private:
    static HWND m_hwnd;
    static CFinalSunDlg* m_parent;

    static HWND hSelectedCSF;
    static HWND hNewFile;
    static HWND hSearch;
    static HWND hAdd;
    static HWND hClone;
    static HWND hDelete;
    static HWND hCSFViewer;
    static HWND hCSFEditor;
    static HWND hSave;
    static HWND hSetLabel;
    static HWND hReload;
    static HWND hApply;
    static HWND hEdit;

public:
    static FMap<FString>& CurrentCSFMap;
    static FString CurrentSelectedCSF;
    static FString CurrentSelectedCSFApply;
    static bool NeedUpdate;
    static int TriggerCaller;
    static int TriggerParamIndex;
    static WNDPROC g_pOriginalListViewProc;

    struct DisplayEntry
    {
        FString Label;
        FString Text;
        bool IsCustom = false; // 地图 [StringTables]，可编辑
        bool IsRules = false;  // rules [StringTables]，只读
    };
    static std::vector<DisplayEntry> m_DisplayData;
    static FString m_SearchText; 

    static TransparencyHelper m_transparency;
};