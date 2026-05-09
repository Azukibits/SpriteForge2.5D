#include "native_gui.h"

#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

namespace fs = std::filesystem;

namespace forge {

bool pick_folder(fs::path& out_path) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    IFileDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(hr) || !dialog) {
        CoUninitialize();
        throw std::runtime_error("failed to create folder picker");
    }

    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dialog->SetTitle(L"Select frame folder");

    hr = dialog->Show(nullptr);
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        dialog->Release();
        CoUninitialize();
        return false;
    }
    if (FAILED(hr)) {
        dialog->Release();
        CoUninitialize();
        throw std::runtime_error("folder picker failed");
    }

    IShellItem* item = nullptr;
    hr = dialog->GetResult(&item);
    if (FAILED(hr) || !item) {
        dialog->Release();
        CoUninitialize();
        throw std::runtime_error("folder picker returned no folder");
    }

    PWSTR path = nullptr;
    hr = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
    if (SUCCEEDED(hr) && path) {
        out_path = fs::path(path);
        CoTaskMemFree(path);
    }

    item->Release();
    dialog->Release();
    CoUninitialize();
    return !out_path.empty();
}

void open_file_with_default_app(const fs::path& path) {
    const auto result = ShellExecuteW(nullptr,
                                      L"open",
                                      path.wstring().c_str(),
                                      nullptr,
                                      nullptr,
                                      SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        throw std::runtime_error("failed to open video file: " + path.string());
    }
}

} // namespace forge

#else

namespace forge {

bool pick_folder(std::filesystem::path&) {
    throw std::runtime_error("native folder picker is only implemented on Windows");
}

void open_file_with_default_app(const std::filesystem::path&) {
    throw std::runtime_error("opening files is only implemented on Windows");
}

} // namespace forge

#endif
