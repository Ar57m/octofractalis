#pragma once
#include <filesystem>
#include <string>
#include <stdexcept>
#include <cstdlib>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace octo_paths {
namespace fs=std::filesystem;
inline fs::path executableDir(const char* argv0){
    std::error_code ec;
#ifdef _WIN32
    std::wstring path(32768,L'\0');
    DWORD n=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
    if(n&&n<path.size()){path.resize(n);return fs::path(path).parent_path();}
#elif defined(__linux__) || defined(__ANDROID__)
    auto path=fs::read_symlink("/proc/self/exe",ec);
    if(!ec&&!path.empty())return path.parent_path();
#endif
    if(argv0&&*argv0){
        fs::path p(argv0);
        if(p.has_parent_path()){
            auto absolute=fs::absolute(p,ec);
            if(!ec)return absolute.parent_path();
        }
    }
    return fs::current_path(ec);
}
inline fs::path resourceRoot(fs::path executable){
    std::error_code ec;
    auto hasPresets=[&](const fs::path& p){
        ec.clear();return !p.empty()&&fs::is_regular_file(p/"presets"/"mandelbrot.json",ec);
    };
    if(hasPresets(executable))return executable;
    auto cwd=fs::current_path(ec);
    if(hasPresets(cwd))return cwd;
    for(auto p=executable.parent_path();!p.empty();){
        if(hasPresets(p))return p;
        auto parent=p.parent_path();if(parent==p)break;p=parent;
    }
    return cwd.empty()?executable:cwd;
}
inline fs::path presetPath(const fs::path& root,const std::string& name){
    fs::path p(name);
    if(p.empty()||p.has_parent_path()||p.has_root_path()||p=="."||p=="..")
        throw std::invalid_argument("Invalid preset name");
    return root/"presets"/(name+".json");
}
}
