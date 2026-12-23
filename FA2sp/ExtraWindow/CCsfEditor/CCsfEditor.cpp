#include "CCsfEditor.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/MultimapHelper.h"
#include "../Common.h"

#include <cstdio>
#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CMapData/Body.h"
#include "../CObjectSearch/CObjectSearch.h"
#include "../CNewINIEditor/CNewINIEditor.h"
#include "../CNewTrigger/CNewTrigger.h"
#include "../../Miscs/StringtableLoader.h"
#include "../../Miscs/DialogStyle.h"
#include "../../Ext/CFinalSunApp/Body.h"

HWND CCsfEditor::m_hwnd;
CFinalSunDlg* CCsfEditor::m_parent;

HWND CCsfEditor::hSelectedCSF;
HWND CCsfEditor::hNewFile;
HWND CCsfEditor::hSearch;
HWND CCsfEditor::hAdd;
HWND CCsfEditor::hClone;
HWND CCsfEditor::hDelete;
HWND CCsfEditor::hCSFViewer;
HWND CCsfEditor::hCSFEditor;
HWND CCsfEditor::hSave;
HWND CCsfEditor::hSetLabel;
HWND CCsfEditor::hReload;
HWND CCsfEditor::hApply;
HWND CCsfEditor::hEdit;
FMap<FString>& CCsfEditor::CurrentCSFMap = StringtableLoader::CSFFiles_Stringtable;
FString CCsfEditor::CurrentSelectedCSF;
FString CCsfEditor::CurrentSelectedCSFApply;
bool CCsfEditor::NeedUpdate = false;
int CCsfEditor::TriggerCaller = 0;
int CCsfEditor::TriggerParamIndex = -1;
WNDPROC CCsfEditor::g_pOriginalListViewProc = nullptr;

std::vector<CCsfEditor::DisplayEntry> CCsfEditor::m_DisplayData;
FString CCsfEditor::m_SearchText;
TransparencyHelper CCsfEditor::m_transparency;

namespace
{
    struct CustomEntryDialogData
    {
        FString Label;
        FString Text;
        bool LabelReadOnly = false;
    };

    WNDPROC g_origCustomTextEditProc = nullptr;

    // SysListView32 的子项是单行，换行/制表符直接传入会被吞掉，显示为空格
    FString ToSingleLineDisplay(const FString& text)
    {
        FString ret = text;
        ret.Replace("\r\n", " ");
        ret.Replace("\n", " ");
        ret.Replace("\r", " ");
        ret.Replace("\t", " ");
        return ret;
    }

    // 普通 EDIT 控件需要 CRLF 才会显示换行，统一行尾格式
    FString NormalizeDialogLineEndings(const FString& text)
    {
        FString ret = text;
        ret.Replace("\r\n", "\n");
        ret.Replace("\r", "\n");
        ret.Replace("\n", "\r\n");
        return ret;
    }

    // 回车交给 ES_WANTRETURN 产生唯一一个真实换行；Tab 只插入一个真实制表符，
    // 不拦截 WM_CHAR，避免重复插入。转义统一由 StringtableLoader 在 INI 边界完成。
    LRESULT CALLBACK CustomTextEditProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
    {
        if (Msg == WM_KEYDOWN && wParam == VK_TAB)
        {
            SendMessageA(hWnd, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>("\t"));
            return 0;
        }
        return CallWindowProc(g_origCustomTextEditProc, hWnd, Msg, wParam, lParam);
    }

    INT_PTR CALLBACK CustomEntryDlgProc(HWND hDlg, UINT Msg, WPARAM wParam, LPARAM lParam)
    {
        switch (Msg)
        {
        case WM_INITDIALOG:
        {
            auto* data = reinterpret_cast<CustomEntryDialogData*>(lParam);
            SetWindowLongPtr(hDlg, DWLP_USER, reinterpret_cast<LONG_PTR>(data));
            SetWindowTextA(hDlg, Translations::TranslateOrDefault("CsfEditorCustomTitle", "Custom CSF").c_str());
            SetDlgItemTextA(hDlg, 1200, Translations::TranslateOrDefault("CsfEditorSetLabelName", "Label:").c_str());
            SetDlgItemTextA(hDlg, 1202, Translations::TranslateOrDefault("CsfEditorColumnText", "Text:").c_str());
            SetDlgItemTextA(hDlg, IDOK, Translations::TranslateOrDefault("OK", "OK").c_str());
            SetDlgItemTextA(hDlg, IDCANCEL, Translations::TranslateOrDefault("Cancel", "Cancel").c_str());
            SetDlgItemTextA(hDlg, 1201, data->Label.c_str());
            FString displayText = NormalizeDialogLineEndings(data->Text);
            SetDlgItemTextA(hDlg, 1203, displayText.c_str());

            HWND hTextEdit = GetDlgItem(hDlg, 1203);
            g_origCustomTextEditProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtr(hTextEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CustomTextEditProc)));

            if (data->LabelReadOnly)
                SendDlgItemMessageA(hDlg, 1201, EM_SETREADONLY, TRUE, 0);
            else
                SetFocus(GetDlgItem(hDlg, 1201));
            return FALSE;
        }
        case WM_COMMAND:
        {
            const WORD id = LOWORD(wParam);
            if (id == IDOK)
            {
                auto* data = reinterpret_cast<CustomEntryDialogData*>(GetWindowLongPtr(hDlg, DWLP_USER));
                auto getText = [hDlg](int id) -> FString
                {
                    const int len = GetWindowTextLengthA(GetDlgItem(hDlg, id));
                    std::string s(static_cast<size_t>(len) + 1, '\0');
                    GetWindowTextA(GetDlgItem(hDlg, id), s.data(), len + 1);
                    s.resize(static_cast<size_t>(len));
                    return FString(s);
                };
                data->Label = getText(1201);
                data->Label.Replace("\r\n", " ");
                data->Label.Replace("\n", " ");
                data->Label.Replace("\r", " ");
                data->Label.Replace("\t", " ");
                data->Label.Replace("=", " "); // INI key=value 分隔符不能出现在标签中
                data->Text = getText(1203);
                EndDialog(hDlg, IDOK);
                return TRUE;
            }
            if (id == IDCANCEL)
            {
                EndDialog(hDlg, IDCANCEL);
                return TRUE;
            }
            break;
        }
        case WM_DESTROY:
            if (g_origCustomTextEditProc)
            {
                SetWindowLongPtr(GetDlgItem(hDlg, 1203), GWLP_WNDPROC,
                    reinterpret_cast<LONG_PTR>(g_origCustomTextEditProc));
                g_origCustomTextEditProc = nullptr;
            }
            break;
        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        default:
            break;
        }
        return FALSE;
    }
}

void CCsfEditor::Create(CFinalSunDlg* pWnd)
{
    HMODULE hModule = LoadLibrary(TEXT("Riched32.dll"));
    if (!hModule)
        MessageBox(NULL, Translations::TranslateOrDefault("FailedLoadRiched32DLL", "Could not Load Riched32.dll!"), 
            Translations::TranslateOrDefault("Error", "Error"), MB_ICONERROR);

    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(311),
        pWnd->GetSafeHwnd(),
        CCsfEditor::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CCsfEditor.\n");
        m_parent = NULL;
        return;
    }
}

void CCsfEditor::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("CsfEditorTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
    {
        HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
        if (Translations::GetTranslationItem(pLabelName, buffer))
            SetWindowText(hTarget, buffer);
    };

    Translate(1000, "CsfEditorSelectedCsfFile");
    Translate(1002, "CsfEditorNewFile");
    Translate(1003, "CsfEditorSearchLabelText");
    Translate(1005, "CsfEditorAdd");
    Translate(1006, "CsfEditorClone");
    Translate(1007, "CsfEditorDelete");
    Translate(1017, "CsfEditorEdit");
    Translate(1010, "CsfEditorDescription1");
    Translate(1014, "CsfEditorDescription2");
    Translate(1011, "CsfEditorSave");
    Translate(1012, "CsfEditorSetLabelName");
    Translate(1015, "CsfEditorReload");
    Translate(1016, "CsfEditorApply");

    hSelectedCSF = GetDlgItem(hWnd, Controls::SelectedCSF);
    hNewFile = GetDlgItem(hWnd, Controls::NewFile);
    hSearch = GetDlgItem(hWnd, Controls::Search);
    hAdd = GetDlgItem(hWnd, Controls::Add);
    hClone = GetDlgItem(hWnd, Controls::Clone);
    hDelete = GetDlgItem(hWnd, Controls::Delete);
    hCSFViewer = GetDlgItem(hWnd, Controls::CSFViewer);
    hCSFEditor = GetDlgItem(hWnd, Controls::CSFEditor);
    hSave = GetDlgItem(hWnd, Controls::Save);
    hSetLabel = GetDlgItem(hWnd, Controls::SetLabel);
    hReload = GetDlgItem(hWnd, Controls::Reload);
    hApply = GetDlgItem(hWnd, Controls::Apply);
    hEdit = GetDlgItem(hWnd, Controls::Edit);

    SetWindowLongPtr(hCSFViewer, GWL_STYLE, GetWindowLongPtr(hCSFViewer, GWL_STYLE) | LVS_OWNERDATA);
    SendMessage(hCSFViewer, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT);

    LVCOLUMN lvColumn = { 0 };
    lvColumn.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    auto textA = Translations::TranslateOrDefault("CsfEditorColumnLabel", "Label");
    lvColumn.pszText = const_cast<LPSTR>(textA.c_str());
    lvColumn.cx = 100 * CFinalSunAppExt::ProgramScaleFactor;
    SendMessage(hCSFViewer, LVM_INSERTCOLUMN, 0, (LPARAM)&lvColumn);

    lvColumn.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    auto textB = Translations::TranslateOrDefault("CsfEditorColumnText", "Text");
    lvColumn.pszText = const_cast<LPSTR>(textB.c_str());
    lvColumn.cx = 400 * CFinalSunAppExt::ProgramScaleFactor;
    SendMessage(hCSFViewer, LVM_INSERTCOLUMN, 1, (LPARAM)&lvColumn);

    SendMessage(hCSFEditor, EM_SETREADONLY, (WPARAM)TRUE, 0);
    ExtraWindow::SetEditControlFontSize(hCSFEditor, 1.4f, true);

    g_pOriginalListViewProc = (WNDPROC)GetWindowLongPtr(hCSFViewer, GWLP_WNDPROC);
    if (g_pOriginalListViewProc)
        SetWindowLongPtr(hCSFViewer, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ListViewSubclassProc));

    if (ExtConfigs::EnableDarkMode)
    {
        ::SendMessage(hCSFEditor, EM_SETBKGNDCOLOR, (WPARAM)FALSE, (LPARAM)RGB(32, 32, 32));
        CHARFORMAT cf = { 0 };
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_COLOR;
        cf.crTextColor = RGB(220, 220, 220);
        ::SendMessage(hCSFEditor, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
        ::SendMessage(hCSFViewer, LVM_SETTEXTBKCOLOR, 0, RGB(32, 32, 32));
        ::SendMessage(hCSFViewer, LVM_SETTEXTCOLOR, 0, RGB(220, 220, 220));

        DarkTheme::SubclassListViewHeader(hCSFViewer);
        InvalidateRect(hCSFViewer, NULL, TRUE);
    }

    Update(hWnd);
}

void CCsfEditor::Close(HWND& hWnd)
{
    ShowWindow(hWnd, SW_HIDE);
}

void CCsfEditor::BuildDisplayData()
{
    m_DisplayData.clear();
    const bool hasSearch = !m_SearchText.IsEmpty();
    LabelMatcher matcher(m_SearchText);
    auto addIfMatch = [&](const FString& label, const FString& text, bool isCustom, bool isRules)
    {
        if (hasSearch && !(matcher.Match(label) || matcher.Match(text)))
            return;
        m_DisplayData.push_back({ label, text, isCustom, isRules });
    };

    // [StringTables] 优先级与顺序：地图自定义 > rules > CSF 文件
    for (auto& custom : StringtableLoader::MapCustomStringtable)
        addIfMatch(custom.first, custom.second, true, false);

    for (auto& rules : StringtableLoader::RulesStringtable)
    {
        if (StringtableLoader::IsMapCustomLabel(rules.first))
            continue;
        addIfMatch(rules.first, rules.second, false, true);
    }

    for (auto& csf : CurrentCSFMap)
    {
        if (StringtableLoader::IsMapCustomLabel(csf.first) ||
            StringtableLoader::IsRulesStringLabel(csf.first))
            continue;
        addIfMatch(csf.first, csf.second, false, false);
    }
}

void CCsfEditor::RefreshListView()
{
    SendMessage(hCSFViewer, WM_SETREDRAW, FALSE, 0);
    ListView_SetItemCountEx(hCSFViewer, m_DisplayData.size(), LVSICF_NOINVALIDATEALL);
    InvalidateRect(hCSFViewer, NULL, TRUE);
    SendMessage(hCSFViewer, WM_SETREDRAW, TRUE, 0);
    SendMessage(hCSFEditor, WM_SETTEXT, 0, (LPARAM)(LPCSTR)"");
    SendMessage(hSetLabel, WM_SETTEXT, 0, (LPARAM)(LPCSTR)"");
    CurrentSelectedCSFApply = "";
    UpdateCustomButtonState();
}

LRESULT CALLBACK CCsfEditor::ListViewSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_KEYDOWN && wParam == VK_DELETE)
    {
        DeleteSelectedCustomEntry();
        return 0;
    }
    return DarkTheme::MyCallWindowProcA(g_pOriginalListViewProc, hWnd, uMsg, wParam, lParam);
}

void CCsfEditor::Update(HWND& hWnd)
{
    StringtableLoader::LoadMapStringtables();
    BuildDisplayData();
    RefreshListView();

    char buffer[512]{ 0 };
    GetWindowText(hSearch, buffer, 511);
    if (strlen(buffer) != 0)
        OnEditchangeSearch(); 

    NeedUpdate = false;
}

BOOL CALLBACK CCsfEditor::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        CCsfEditor::Initialize(hWnd);
        m_transparency.Init(hWnd, "CsfEditorOpacity");
        return TRUE;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "CsfEditorOpacity"))
            return TRUE;
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::Search:
            if (CODE == EN_CHANGE)
                OnEditchangeSearch();
            break;
        case Controls::Reload:
            if (CODE == BN_CLICKED)
            {
                CFinalSunDlg::LastSucceededOperation = 9;
                StringtableLoader::CSFFiles_Stringtable.clear();
                StringtableLoader::LoadCSFFiles();
                Logger::Debug("Successfully loaded %d csf labels.\n", StringtableLoader::CSFFiles_Stringtable.size());

                char tmpCsfFile[0x400];
                strcpy_s(tmpCsfFile, CFinalSunAppExt::ExePathExt);
                strcat_s(tmpCsfFile, "\\RA2Tmp.csf");
                DeleteFile(tmpCsfFile);

                Update(hWnd);
                ((CViewObjectsExt*)(CFinalSunDlg::Instance->MyViewFrame.pViewObjects))->Redraw();
            }
            break;
        case Controls::Add:
            if (CODE == BN_CLICKED)
                OnClickAddCustom();
            break;
        case Controls::Edit:
            if (CODE == BN_CLICKED)
                OnClickEditCustom();
            break;
        case Controls::Delete:
            if (CODE == BN_CLICKED)
                OnClickDeleteCustom();
            break;
        case Controls::Apply:
            if (CODE == BN_CLICKED)
                OnClickApply();
            break;
        default:
            break;
        }
        break;
    }
    case WM_KEYDOWN:
        if (wParam == VK_DELETE)
            DeleteSelectedCustomEntry();
        break;
    case WM_NOTIFY:
    {
        LPNMHDR pNMHDR = (LPNMHDR)lParam;

        if (pNMHDR->idFrom == Controls::CSFViewer)
        {
            if (pNMHDR->code == NM_CUSTOMDRAW)
            {
                LPNMLVCUSTOMDRAW lvcd = (LPNMLVCUSTOMDRAW)lParam;
                if (lvcd->nmcd.dwDrawStage == CDDS_PREPAINT)
                {
                    SetWindowLongPtr(hWnd, DWLP_MSGRESULT, CDRF_NOTIFYITEMDRAW);
                    return TRUE;
                }
                if (lvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
                {
                    SetWindowLongPtr(hWnd, DWLP_MSGRESULT, CDRF_NOTIFYITEMDRAW);
                    return TRUE;
                }
                if (lvcd->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM))
                {
                    const int row = static_cast<int>(lvcd->nmcd.dwItemSpec);
                    if (row >= 0 && row < (int)m_DisplayData.size())
                    {
                        const auto& entry = m_DisplayData[row];
                        if (entry.IsCustom)
                        {
                            lvcd->clrText = ExtConfigs::EnableDarkMode ? RGB(255, 200, 80) : RGB(180, 90, 0);
                            SetWindowLongPtr(hWnd, DWLP_MSGRESULT, CDRF_NEWFONT);
                        }
                        else if (entry.IsRules)
                        {
                            lvcd->clrText = ExtConfigs::EnableDarkMode ? RGB(120, 210, 255) : RGB(0, 100, 180);
                            SetWindowLongPtr(hWnd, DWLP_MSGRESULT, CDRF_NEWFONT);
                        }
                        else
                        {
                            SetWindowLongPtr(hWnd, DWLP_MSGRESULT, CDRF_DODEFAULT);
                        }
                    }
                    else
                    {
                        SetWindowLongPtr(hWnd, DWLP_MSGRESULT, CDRF_DODEFAULT);
                    }
                    return TRUE;
                }
                SetWindowLongPtr(hWnd, DWLP_MSGRESULT, CDRF_DODEFAULT);
                return TRUE;
            }

            if (pNMHDR->code == LVN_GETDISPINFO)
            {
                NMLVDISPINFO* plvdi = (NMLVDISPINFO*)lParam;
                int index = plvdi->item.iItem;

                if (index >= 0 && index < (int)m_DisplayData.size())
                {
                    if (plvdi->item.mask & LVIF_TEXT)
                    {
                        const auto& entry = m_DisplayData[index];
                        if (plvdi->item.iSubItem == 0)
                        {
                            if (entry.IsCustom || entry.IsRules)
                            {
                                char buffer[256];
                                _snprintf_s(buffer, sizeof(buffer), _TRUNCATE,
                                    entry.IsCustom ? "* %s" : "+ %s", entry.Label.c_str());
                                lstrcpynA(plvdi->item.pszText, buffer, plvdi->item.cchTextMax);
                            }
                            else
                            {
                                lstrcpynA(plvdi->item.pszText, entry.Label.c_str(), plvdi->item.cchTextMax);
                            }
                        }
                        else if (plvdi->item.iSubItem == 1)
                        {
                            FString displayText = ToSingleLineDisplay(entry.Text);
                            lstrcpynA(plvdi->item.pszText, displayText.c_str(), plvdi->item.cchTextMax);
                        }
                    }
                }
                return TRUE;
            }

            if (pNMHDR->code == LVN_ITEMCHANGED)
                OnViewerSelectedChange(pNMHDR);
            else if (pNMHDR->code == NM_DBLCLK)
            {
                const int index = static_cast<int>(((LPNMITEMACTIVATE)lParam)->iItem);
                if (index >= 0 && index < (int)m_DisplayData.size() && m_DisplayData[index].IsCustom)
                    OnEditCustomEntry(index);
                else
                    OnClickApply();
            }
        }
        break;
    }
    case WM_CLOSE:
    {
        CCsfEditor::Close(hWnd);
        return TRUE;
    }
    case 114514: // used for update
    {
        if (NeedUpdate)
            Update(hWnd);
        SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        return TRUE;
    }
    case 114515: // used for update
    {
        if (CurrentSelectedCSF != "")
        {
            SetWindowText(hSearch, "");
            for (size_t i = 0; i < m_DisplayData.size(); ++i)
            {
                if (m_DisplayData[i].Label == CurrentSelectedCSF)
                {
                    LVITEM lvItem = { 0 };
                    lvItem.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
                    lvItem.state = LVIS_SELECTED | LVIS_FOCUSED;
                    SendMessage(hCSFViewer, LVM_SETITEMSTATE, (WPARAM)i, (LPARAM)&lvItem);
                    SendMessage(hCSFViewer, LVM_ENSUREVISIBLE, (WPARAM)i, TRUE);
                    SetFocus(hCSFViewer);
                    break;
                }
            }
        }
        CurrentSelectedCSF = "";
        return TRUE;
    }
    case 114516: // used for update
    {
        Update(hWnd);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "CsfEditorOpacity"))
            return TRUE;
        break;
    }

    return FALSE;
}

void CCsfEditor::OnViewerSelectedChange(NMHDR* pNMHDR)
{
    LPNMLISTVIEW pNMListView = (LPNMLISTVIEW)pNMHDR;
    if ((pNMListView->uChanged & LVIF_STATE) &&
        (pNMListView->uNewState & LVIS_SELECTED))
    {
        int selectedRow = pNMListView->iItem;
        if (selectedRow >= 0 && selectedRow < (int)m_DisplayData.size())
        {
            const auto& entry = m_DisplayData[selectedRow];
            SendMessage(hCSFEditor, WM_SETTEXT, 0, (LPARAM)entry.Text.c_str());
            SendMessage(hSetLabel, WM_SETTEXT, 0, (LPARAM)entry.Label.c_str());
            CurrentSelectedCSFApply = entry.Label;
        }
        else
        {
            SendMessage(hCSFEditor, WM_SETTEXT, 0, (LPARAM)(LPCSTR)"");
            SendMessage(hSetLabel, WM_SETTEXT, 0, (LPARAM)(LPCSTR)"");
            CurrentSelectedCSFApply = "";
        }
        UpdateCustomButtonState();
    }
}

void CCsfEditor::OnClickApply()
{
    if (CurrentSelectedCSFApply.IsEmpty())
        return;

    auto applyToInstance = [&](CNewTrigger& instance) {
        if (TriggerParamIndex >= 0 && TriggerParamIndex < ACTION_PARAM_COUNT
            && instance.ActionParamType[TriggerParamIndex] == ParamType::CSF)
        {
            FString text;
            if (auto customIt = StringtableLoader::MapCustomStringtable.find(CurrentSelectedCSFApply);
                customIt != StringtableLoader::MapCustomStringtable.end())
            {
                text.Format("%s - %s", CurrentSelectedCSFApply, customIt->second);
            }
            else if (auto rulesIt = StringtableLoader::RulesStringtable.find(CurrentSelectedCSFApply);
                rulesIt != StringtableLoader::RulesStringtable.end())
            {
                text.Format("%s - %s", CurrentSelectedCSFApply, rulesIt->second);
            }
            else
            {
                auto it = CurrentCSFMap.find(CurrentSelectedCSFApply);
                if (it != CurrentCSFMap.end())
                    text.Format("%s - %s", CurrentSelectedCSFApply, CurrentCSFMap[CurrentSelectedCSFApply]);
            }
            SendMessage(instance.hActionParameter[TriggerParamIndex], WM_SETTEXT, 0, (LPARAM)(LPCSTR)text);
            instance.OnSelchangeActionParam(TriggerParamIndex, true);
        }
    };

    if (IsWindowVisible(CNewTrigger::Instance[TriggerCaller].GetHandle()))
        applyToInstance(CNewTrigger::Instance[TriggerCaller]);
    else if (IsWindowVisible(CNewTrigger::Instance[0].GetHandle()))
        applyToInstance(CNewTrigger::Instance[0]);
}

void CCsfEditor::RefreshCustomList(const FString& selectLabel)
{
    m_SearchText = "";
    SetWindowText(hSearch, "");
    StringtableLoader::LoadMapStringtables();
    BuildDisplayData();
    RefreshListView();
    CurrentSelectedCSF = selectLabel;
    ::SendMessage(m_hwnd, 114515, 0, 0);
}

bool CCsfEditor::ShowCustomEntryDialog(FString& label, FString& text, bool labelReadOnly)
{
    CustomEntryDialogData data;
    data.Label = label;
    data.Text = text;
    data.LabelReadOnly = labelReadOnly;

    const INT_PTR ret = DialogBoxParam(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(351),
        m_hwnd,
        CustomEntryDlgProc,
        reinterpret_cast<LPARAM>(&data));

    if (ret != IDOK)
        return false;

    label = data.Label;
    text = data.Text;
    return true;
}

void CCsfEditor::OnClickAddCustom()
{
    FString label;
    FString text;
    if (!ShowCustomEntryDialog(label, text, false))
        return;

    label.Trim();
    if (label.empty())
    {
        MessageBox(m_hwnd,
            Translations::TranslateOrDefault("CsfEditorCustomLabelEmpty", "Label cannot be empty.").c_str(),
            Translations::TranslateOrDefault("Error", "Error").c_str(),
            MB_ICONWARNING);
        return;
    }

    if (!StringtableLoader::SetMapCustomStringtable(label, text))
        return;

    FString lower = label;
    lower.MakeLower();
    RefreshCustomList(lower);
}

int CCsfEditor::GetSelectedDisplayIndex()
{
    return static_cast<int>(SendMessage(hCSFViewer, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED));
}

void CCsfEditor::UpdateCustomButtonState()
{
    const int index = GetSelectedDisplayIndex();
    const bool custom = index >= 0 && index < (int)m_DisplayData.size()
        && m_DisplayData[index].IsCustom;
    EnableWindow(hEdit, custom ? TRUE : FALSE);
    EnableWindow(hDelete, custom ? TRUE : FALSE);
}

void CCsfEditor::OnClickEditCustom()
{
    OnEditCustomEntry(GetSelectedDisplayIndex());
    if (IsWindow(hCSFViewer))
        SetFocus(hCSFViewer);
}

void CCsfEditor::OnClickDeleteCustom()
{
    DeleteSelectedCustomEntry();
    if (IsWindow(hCSFViewer))
        SetFocus(hCSFViewer);
}

void CCsfEditor::DeleteSelectedCustomEntry()
{
    const int index = GetSelectedDisplayIndex();
    if (index < 0 || index >= (int)m_DisplayData.size())
        return;

    const auto& entry = m_DisplayData[index];
    if (!entry.IsCustom)
        return;

    const FString label = entry.Label;
    FString format = Translations::TranslateOrDefault(
        "CsfEditorCustomDeleteConfirm", "Delete custom CSF entry '%s'?");
    FString message;
    message.Format(format.c_str(), label.c_str());
    if (MessageBox(m_hwnd, message.c_str(),
        Translations::TranslateOrDefault("CsfEditorCustomDeleteTitle", "Delete Custom CSF").c_str(),
        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return;

    FString lower = label;
    lower.MakeLower();
    if (!StringtableLoader::DeleteMapCustomStringtable(lower))
        return;

    StringtableLoader::LoadMapStringtables();
    BuildDisplayData();
    RefreshListView();
}

void CCsfEditor::OnEditCustomEntry(int index)
{
    if (index < 0 || index >= (int)m_DisplayData.size())
        return;

    const auto& entry = m_DisplayData[index];
    if (!entry.IsCustom)
        return;

    FString label = entry.Label;
    FString displayLabel = StringtableLoader::GetMapCustomOriginalKey(label);
    FString text = entry.Text;
    if (auto it = StringtableLoader::MapCustomStringtable.find(label);
        it != StringtableLoader::MapCustomStringtable.end())
        text = it->second;

    if (!ShowCustomEntryDialog(displayLabel, text, false))
        return;

    displayLabel.Trim();
    if (displayLabel.empty())
    {
        MessageBox(m_hwnd,
            Translations::TranslateOrDefault("CsfEditorCustomLabelEmpty", "Label cannot be empty.").c_str(),
            Translations::TranslateOrDefault("Error", "Error").c_str(),
            MB_ICONWARNING);
        return;
    }

    FString newLower = displayLabel;
    newLower.MakeLower();
    if (newLower != label && StringtableLoader::IsMapCustomLabel(newLower))
    {
        MessageBox(m_hwnd,
            Translations::TranslateOrDefault("CsfEditorCustomLabelExists", "A custom CSF entry with this label already exists.").c_str(),
            Translations::TranslateOrDefault("Error", "Error").c_str(),
            MB_ICONWARNING);
        return;
    }

    // 标签可改名：仅当标签变化时才删旧键重建，避免普通改文本打乱 INI 键顺序
    if (newLower != label || displayLabel != StringtableLoader::GetMapCustomOriginalKey(label))
    {
        if (!StringtableLoader::DeleteMapCustomStringtable(label))
            return;
    }
    if (!StringtableLoader::SetMapCustomStringtable(displayLabel, text))
        return;

    RefreshCustomList(newLower);
}

void CCsfEditor::OnEditchangeSearch()
{
    char buffer[512]{ 0 };
    GetWindowText(hSearch, buffer, 511);
    m_SearchText = buffer;

    BuildDisplayData();
    RefreshListView();
    NeedUpdate = false;
}

bool CCsfEditor::OnEnterKeyDown(HWND& hWnd)
{
    if (hWnd == hSearch)
        OnEditchangeSearch();
    else
        return false;
    return true;
}