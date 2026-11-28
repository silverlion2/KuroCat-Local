#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <string>

// Reject URLs, UNC/device paths and mapped network drives before file I/O.
// This intentionally accepts only ordinary absolute paths on a local volume.
inline bool isLocalFilesystemPath(const std::wstring& path) {
    if (path.size() < 3 || !((path[0] >= L'A' && path[0] <= L'Z') ||
        (path[0] >= L'a' && path[0] <= L'z')) || path[1] != L':' ||
        (path[2] != L'\\' && path[2] != L'/') || path.find(L':', 2) != std::wstring::npos) return false;
    const std::wstring drive = path.substr(0, 2) + L"\\";
    const UINT type = GetDriveTypeW(drive.c_str());
    if (!(type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_RAMDISK || type == DRIVE_CDROM)) return false;
    wchar_t resolved[32768] = {};
    const DWORD length = GetFullPathNameW(path.c_str(),32768,resolved,nullptr);
    if (!length || length >= 32768) return false;
    std::wstring normalized(resolved,length);
    // Reject junctions/symlinks before following them, including parents of new files.
    for (size_t end=3; end<=normalized.size(); ++end) {
        if (end<normalized.size() && normalized[end]!=L'\\' && normalized[end]!=L'/') continue;
        DWORD attrs=GetFileAttributesW(normalized.substr(0,end).c_str());
        if (attrs!=INVALID_FILE_ATTRIBUTES && (attrs&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    }
    return true;
}

inline bool localHandlePath(HANDLE handle) {
    wchar_t finalPath[32768] = {};
    DWORD n = GetFinalPathNameByHandleW(handle, finalPath, 32768, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!n || n >= 32768) return false;
    std::wstring path(finalPath, n);
    if (path.rfind(L"\\\\?\\", 0) == 0) path.erase(0, 4);
    return isLocalFilesystemPath(path);
}

inline void openLocalDirectory(const std::wstring& path) {
    if (isLocalFilesystemPath(path))
        ShellExecuteW(nullptr,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
}
