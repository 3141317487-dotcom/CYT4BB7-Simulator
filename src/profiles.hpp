#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "tuning.hpp"
#include <chrono>
#include <ctime>
#include <vector>

struct Profiles {
    static constexpr int rows=6;
    struct Entry {
        fs::path path;
        std::wstring name, date;
        fs::file_time_type modified;
        bool legacy=false;
        Editor values;
    };
    fs::path folder=fs::path("profiles")/(RING_TRIAL?"ring":"project");
    std::vector<Entry> items;
    int selected=-1;
    std::wstring message;
    bool warning=false;

    const Entry *current() const {
        return selected>=0 && selected<int(items.size())?&items[selected]:nullptr;
    }
    int first() const { return std::max(0,selected)/rows*rows; }
    int pages() const { return std::max(1,(int(items.size())+rows-1)/rows); }
    void select(int row) {
        if (row>=0 && row<rows && first()+row<int(items.size())) {
            selected=first()+row;
            note(L"");
        }
    }
    void turn(int d) {
        int i=first()+d*rows;
        if (i>=0 && i<int(items.size())) {selected=i; note(L"");}
    }
    void note(std::wstring text,bool failed=false) {message=std::move(text); warning=failed;}
    void refresh(fs::path prefer={}) {
        if (prefer.empty() && current()) prefer=current()->path;
        items.clear();
        note(L"");
        auto add=[&](const fs::path &p,bool legacy) {
            if (!fs::is_regular_file(p) || fs::is_symlink(p)) return;
            Entry item;
            item.path=p;
            item.legacy=legacy;
            item.name=legacy?L"原方案 "+p.stem().wstring().substr(p.stem().wstring().size()-1):p.stem().wstring();
            item.modified=fs::last_write_time(p);
            using namespace std::chrono;
            auto stamp=system_clock::to_time_t(system_clock::now()+duration_cast<system_clock::duration>(
                item.modified-fs::file_time_type::clock::now()));
            wchar_t date[32]{};
            if (auto time=std::localtime(&stamp)) std::wcsftime(date,32,L"%Y-%m-%d  %H:%M",time);
            item.date=date;
            item.values.profile(p,false);
            items.push_back(std::move(item));
        };
        if (fs::is_directory(folder))
            for (const auto &file:fs::directory_iterator(folder))
                if (file.path().extension()==".cfg") add(file.path(),false);
        for (auto slot:{"A.cfg","B.cfg"})
            add(folder.parent_path().parent_path()/(std::string(RING_TRIAL?"ring-":"project-")+slot),true);
        std::sort(items.begin(),items.end(),[](const Entry &a,const Entry &b){
            if (a.legacy!=b.legacy) return !a.legacy;
            return a.modified!=b.modified?a.modified>b.modified:a.name<b.name;
        });
        Entry defaults;
        defaults.name=L"编译默认";
        defaults.legacy=true;
        defaults.date=L"随当前程序提供";
        items.push_back(std::move(defaults));
        selected=0;
        for (int i=0;i<int(items.size());++i) if (!prefer.empty() && items[i].path==prefer) selected=i;
    }
    fs::path destination(const std::wstring &name) {
        if (name.empty() || name.size()>32 || name.back()=='.' || name.back()==' ' ||
            name.front()==' ' || name.find_first_of(L"<>:\"/\\|?*")!=std::wstring::npos ||
            std::any_of(name.begin(),name.end(),[](auto ch){return ch<32;})) {
            note(L"请输入 1～32 个字符的有效方案名，不能包含路径或特殊符号",true);
            return {};
        }
        auto path=folder/(name+L".cfg");
        if (fs::exists(path)) {note(L"方案名已存在，请换个名称或选择更新方案",true);return {};}
        return path;
    }
    bool store(const fs::path &p,const Tuning &t,bool replace=false) {
        if (p.empty()) return false;
        if (auto err=validate(t);!err.empty()) {note(err,true);return false;}
        fs::create_directories(p.parent_path());
        auto tmp=p;
        tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        Editor e;
        e.draft=t;
        e.profile(tmp,true);
        if (e.warning || !MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0))) {
            std::error_code ignored;
            fs::remove(tmp,ignored);
            note(L"保存失败，请检查文件名、权限或文件占用",true);
            return false;
        }
        return true;
    }
    void save(const std::wstring &name,const Tuning &t) {
        auto p=destination(name);
        if (store(p,t)) {refresh(p);note(L"已保存「"+name+L"」，仿真参数未改变");}
    }
    void update(const Tuning &t) {
        if (!current() || current()->legacy) return;
        auto p=current()->path;
        if (store(p,t,true)) {refresh(p);note(L"已用当前草稿更新方案");}
    }
    void rename(const std::wstring &name) {
        if (!current() || current()->legacy || current()->name==name) return;
        auto p=destination(name);
        if (p.empty()) return;
        if (!MoveFileW(current()->path.c_str(),p.c_str())) {note(L"无法重命名，请检查文件名",true);return;}
        refresh(p);note(L"已重命名");
    }
    void archive() {
        if (!current() || current()->legacy) return;
        auto dest=folder/"archive";
        fs::create_directories(dest);
        dest/=std::to_wstring(std::time(nullptr))+L"-"+current()->path.filename().wstring();
        if (!MoveFileW(current()->path.c_str(),dest.c_str())) {note(L"移除失败，请重试",true);return;}
        refresh();note(L"已移至 archive 文件夹，可通过导入恢复");
    }
};
