#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define UNICODE
#include <windows.h>
#include <windowsx.h>
#include <gdiplus.h>
#include "app.hpp"
#include <cstdint>

struct Box {
    float x,y,w,h;
    bool contains(V v) const { return v.x>=x && v.y>=y && v.x<x+w && v.y<y+h; }
};

struct Layout {
    static constexpr int designW=1280, designH=830;
    static constexpr Box ipmBox{43,150,736,460};
    float scale=1, dx=0, dy=0;
    Box viewport{};
    V corner;
    double ppm=1;
    std::vector<std::pair<Box,Action>> targets;
    V logical(int x,int y) const { return {(x-dx)/scale,(y-dy)/scale}; }
    V world(V p) const { return (p-corner)*(1./ppm); }
    Action hit(V p) const {
        for (auto &t:targets) if (t.first.contains(p)) return t.second;
        return Action::none;
    }
};

struct Screen {
    Layout layout;
    int w=0,h=0;
    std::vector<uint32_t> pixels;
    void render(const App &app,int width,int height);
    void show(HDC hdc) const;
    void save(const fs::path &path);
    static void savePair(const fs::path &folder,const Simulation &sim);
};

std::wstring wide(const std::string &text);
