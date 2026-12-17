#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vector>
#include "core.hpp"

namespace pulse {
struct Process {
    std::wstring name;
    DWORD id;
    SIZE_T bytes;
    DWORD threads{},parent{};
    ProcessTime time{};
    double cpu=-1;
};
struct Frame {
    Sample sample;
    std::vector<Process> tasks;
    std::wstring hardware;
};
constexpr UINT update=WM_APP+1;
void monitor(HWND window,HANDLE stop);
}
