#pragma once
#include "controller.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>
#include <sstream>

struct Param {
    const char *key;
    const wchar_t *title;
    float low, high, step;
};
inline constexpr Param params[]={
    {"kp",L"Kp  比例",0,10,.05f},
    {"ki",L"Ki  积分",0,1,.001f},
    {"kd",L"Kd  微分",0,20,.05f},
    {"low_pass",L"微分滤波",0,1,.05f},
    {"limit",L"舵角限幅  °",1,25,.5f},
    {"i_max",L"积分限幅  °",0,20,.5f},
    {"row",L"常规起扫行",10,116,1},
    {"ring_row",L"环内起扫行",10,116,1},
    {"begin_x",L"起扫偏移  px",1,80,1},
    {"window",L"自适应窗口",3,15,2},
    {"clip",L"均值减量",-30,50,1},
    {"aim_m",L"常规预瞄  m",.1f,1.8f,.01f},
    {"cross_m",L"十字预瞄  m",.1f,1.8f,.01f}
};
static_assert(std::size(params)==T_COUNT);

inline std::wstring decimal(float v) {
    std::wostringstream s;
    s<<std::setprecision(6)<<v;
    return s.str();
}
inline bool allowed(int id,float v) {
    auto p=params[id];
    return std::isfinite(v) && v>=p.low && v<=p.high &&
        (p.step<1 || (v==std::floor(v) && (id!=T_WINDOW || int(v)%2)));
}
inline bool same(const Tuning &a,const Tuning &b) {
    return std::equal(std::begin(a.v),std::end(a.v),std::begin(b.v));
}
inline std::wstring validate(const Tuning &t) {
    for (int i=0;i<T_COUNT;++i)
        if (!allowed(i,t.v[i])) return std::wstring(params[i].title)+L" 超出范围";
    int margin=int(t.v[T_WINDOW])/2+1;
    for (int i:{T_ROW,T_RING_ROW})
        if (t.v[i]<margin || t.v[i]>=MT9V03X_H-margin)
            return L"窗口离图像边缘过近，请将起扫行调至 "+std::to_wstring(MT9V03X_H-margin-1)+L" 或更小";
    return {};
}

struct Editor {
    Tuning draft=controller_defaults();
    int focus=-1;
    std::wstring input, message;
    bool warning=false;
    void note(std::wstring msg,bool bad=false) { message=std::move(msg); warning=bad; }
    void select(int i) { focus=i; input.clear(); note(L""); }
    void type(wchar_t c) {
        if (focus<0) return;
        if (c==8) {
            if (input.empty()) input=decimal(draft.v[focus]);
            input.pop_back();
        } else if (input.size()<10 && ((c>=L'0' && c<=L'9') || c==L'.' || c==L'-'))
            input+=c;
    }
    bool commit() {
        if (focus<0) return true;
        if (!input.empty()) {
            wchar_t *end=nullptr;
            float v=std::wcstof(input.c_str(),&end);
            if (*end || !allowed(focus,v)) {
                const auto &p=params[focus];
                note(std::wstring(p.title)+L"  "+decimal(p.low)+L" ～ "+decimal(p.high)+
                     (p.step==2?L"（奇数）":p.step==1?L"（整数）":L""),true);
                return false;
            }
            draft.v[focus]=v;
        }
        select(-1);
        return true;
    }
    void adjust(int i,int direction) {
        auto p=params[i];
        float x=std::round((draft.v[i]+direction*p.step)*100000)/100000;
        draft.v[i]=std::clamp(x,p.low,p.high);
        note(L"");
    }
    // Read old A/B and named .cfg files with the same strict parameter schema.
    void profile(const std::filesystem::path &file,bool save) {
        if (save) {
            auto error=validate(draft);
            if (!error.empty()) {note(error,true); return;}
            std::ofstream out(file);
            out<<std::setprecision(9);
            for (int i=0;i<T_COUNT;i++) out<<params[i].key<<' '<<draft.v[i]<<'\n';
            out.close();
            if (!out) {note(L"保存失败，请检查文件权限",true); return;}
            note(L"已保存草稿");
        } else {
            std::ifstream in(file);
            if (!in) {note(L"无法读取方案文件",true); return;}
            Tuning t{};
            std::string key;
            for (int i=0;i<T_COUNT;i++) {
                if (!(in>>key>>t.v[i]) || key!=params[i].key) {note(L"方案格式不符",true); return;}
            }
            in>>std::ws;
            if (!in.eof() || in.bad()) {note(L"方案中有多余数据",true); return;}
            auto error=validate(t);
            if (!error.empty()) {note(error,true); return;}
            draft=t;
            note(L"已载入草稿，点应用后生效");
        }
    }
};
