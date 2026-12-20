#pragma once
#include <commdlg.h>

// Use a native edit control so IME composition, paste, selection and undo work.
inline INT_PTR CALLBACK nameProc(HWND dlg,UINT msg,WPARAM w,LPARAM l) {
    if (msg==WM_INITDIALOG) {
        auto &value=*reinterpret_cast<std::wstring*>(l);
        SetWindowLongPtrW(dlg,DWLP_USER,l);
        SetWindowTextW(dlg,L"参数方案名称");
        auto child=[&](const wchar_t *cls,const wchar_t *text,int id,RECT r,DWORD style) {
            MapDialogRect(dlg,&r);
            auto h=CreateWindowExW(id==100?WS_EX_CLIENTEDGE:0,cls,text,WS_CHILD|WS_VISIBLE|style,
                r.left,r.top,r.right-r.left,r.bottom-r.top,dlg,HMENU(INT_PTR(id)),nullptr,nullptr);
            SendMessageW(h,WM_SETFONT,WPARAM(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            return h;
        };
        auto edit=child(L"EDIT",value.c_str(),100,{10,10,210,27},WS_TABSTOP|ES_AUTOHSCROLL);
        SendMessageW(edit,EM_SETLIMITTEXT,32,0);
        SendMessageW(edit,EM_SETSEL,0,-1);
        child(L"BUTTON",L"确定",IDOK,{105,37,155,55},WS_TABSTOP|BS_DEFPUSHBUTTON);
        child(L"BUTTON",L"取消",IDCANCEL,{160,37,210,55},WS_TABSTOP);
        SetFocus(edit);
        return FALSE;
    }
    if (msg==WM_COMMAND && LOWORD(w)==IDOK) {
        wchar_t name[33]{};
        GetDlgItemTextW(dlg,100,name,33);
        if (!name[0]) {SetFocus(GetDlgItem(dlg,100));return TRUE;}
        *reinterpret_cast<std::wstring*>(GetWindowLongPtrW(dlg,DWLP_USER))=name;
        EndDialog(dlg,IDOK);return TRUE;
    }
    if (msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)) {
        EndDialog(dlg,IDCANCEL);return TRUE;
    }
    return FALSE;
}

inline bool askName(HWND hwnd,std::wstring &value) {
    struct alignas(4) {DLGTEMPLATE t; WORD menu,cls,title;} form{};
    form.t.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    form.t.cx=220;form.t.cy=65;
    return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&form.t,hwnd,nameProc,LPARAM(&value))==IDOK;
}

inline fs::path cfgPath(HWND hwnd,bool save,std::wstring name=L"") {
    wchar_t path[4096]{};
    if (save) lstrcpynW(path,(name+L".cfg").c_str(),4096);
    OPENFILENAMEW dlg{};
    dlg.lStructSize=sizeof dlg;
    dlg.hwndOwner=hwnd;
    dlg.lpstrFilter=L"循迹参数方案 (*.cfg)\0*.cfg\0";
    dlg.lpstrDefExt=L"cfg";
    dlg.lpstrFile=path;
    dlg.nMaxFile=4096;
    dlg.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_EXPLORER|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if (save?GetSaveFileNameW(&dlg):GetOpenFileNameW(&dlg)) return fs::path(path);
    return {};
}

inline void manageProfile(HWND hwnd,App &app,Action a) {
    using A=Action;
    if (!app.editor.commit()) return;
    auto &lib=app.profiles;
    auto p=lib.current();
    auto confirm=[&](const std::wstring &prompt) {
        return MessageBoxW(hwnd,prompt.c_str(),L"仿真参数方案",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES;
    };
    if (a==A::profileNew || a==A::profileImport) {
        if (app.page!=Page::profiles) app.act(A::profiles);
        std::wstring name;
        Editor source;
        source.draft=app.editor.draft;
        if (a==A::profileImport) {
            auto path=cfgPath(hwnd,false);
            if (path.empty()) return;
            source.profile(path,false);
            if (source.warning) {lib.note(source.message,true);return;}
            name=path.stem().wstring();
        }
        auto err=validate(source.draft);
        if (!err.empty()) {lib.note(err,true);return;}
        if (askName(hwnd,name)) lib.save(name,source.draft);
    } else if (p) {
        auto name=p->name;
        if (a==A::profileRename && askName(hwnd,name)) lib.rename(name);
        if (a==A::profileRemove && confirm(L"将「"+name+L"」移入归档？可从 archive 文件夹导入恢复。")) lib.archive();
        if (a==A::profileUpdate && confirm(L"用当前草稿覆盖「"+name+L"」的全部参数？")) lib.update(app.editor.draft);
        if (a==A::profileLoad && (!app.pending() || same(app.editor.draft,p->values.draft) ||
            confirm(L"载入「"+name+L"」将替换当前未应用的草稿，继续吗？"))) app.act(a);
        if (a==A::profileExport && !p->values.warning) {
            auto path=cfgPath(hwnd,true,name);
            if (path.empty()) return;
            if (_wcsicmp(path.extension().c_str(),L".cfg")!=0) {lib.note(L"请选择 .cfg 文件",true);return;}
            for (const auto &entry:lib.items)
                if (!entry.path.empty() && fs::exists(path) && fs::equivalent(entry.path,path)) {lib.note(L"请导出到方案库之外",true);return;}
            if (lib.store(path,p->values.draft,true)) lib.note(L"已导出「"+name+L"」");
        }
    }
}
