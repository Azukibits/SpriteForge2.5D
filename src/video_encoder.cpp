#include "video_encoder.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace forge {

namespace {

#ifdef _WIN32
std::wstring quote_warg(const std::wstring& s) {
    std::wstring out = L"\"";
    for (wchar_t c : s) {
        if (c == L'"') out += L"\\\"";
        else out += c;
    }
    out += L"\"";
    return out;
}
#endif

#ifndef _WIN32
std::string quote_arg(const fs::path& path) {
    std::string s = path.string();
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else out += c;
    }
    out += "\"";
    return out;
}

std::string quote_text(const std::string& text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"') out += "\\\"";
        else out += c;
    }
    out += "\"";
    return out;
}
#endif

fs::path find_ffmpeg() {
    if (const char* env = std::getenv("SPRITEMOTION_FFMPEG"); env && *env) {
        fs::path p(env);
        if (fs::exists(p)) return p;
    }
    if (const char* env = std::getenv("SPRITEFORGE_FFMPEG"); env && *env) {
        fs::path p(env);
        if (fs::exists(p)) return p;
    }

    if (const char* path_env = std::getenv("PATH"); path_env && *path_env) {
        std::string path_value(path_env);
#ifdef _WIN32
        const char sep = ';';
#else
        const char sep = ':';
#endif
        std::size_t start = 0;
        while (start <= path_value.size()) {
            const std::size_t end = path_value.find(sep, start);
            const std::string part = path_value.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (!part.empty()) {
#ifdef _WIN32
                const fs::path candidate = fs::path(part) / "ffmpeg.exe";
#else
                const fs::path candidate = fs::path(part) / "ffmpeg";
#endif
                if (fs::exists(candidate)) return candidate;
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }

    const std::vector<fs::path> candidates = {
        "D:/QT/ffmpeg/ffmpeg/bin/ffmpeg.exe",
        "C:/ffmpeg/bin/ffmpeg.exe"
    };
    for (const auto& p : candidates) {
        if (fs::exists(p)) return p;
    }
    throw std::runtime_error("ffmpeg.exe not found. Set SPRITEMOTION_FFMPEG to ffmpeg.exe");
}

#ifdef _WIN32
void run_ffmpeg(const fs::path& ffmpeg, const fs::path& list_path, const fs::path& video_path) {
    std::wstring cmd =
        quote_warg(ffmpeg.wstring()) +
        L" -y -hide_banner -loglevel error"
        L" -f concat -safe 0 -i " + quote_warg(list_path.wstring()) +
        L" -vf \"pad=ceil(iw/2)*2:ceil(ih/2)*2:0:0:color=black,format=yuv420p\""
        L" -movflags +faststart " +
        quote_warg(video_path.wstring());

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr,
                        cmd.data(),
                        nullptr,
                        nullptr,
                        FALSE,
                        0,
                        nullptr,
                        nullptr,
                        &si,
                        &pi)) {
        throw std::runtime_error("failed to start ffmpeg");
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (exit_code != 0) {
        throw std::runtime_error("ffmpeg failed to encode video");
    }
}
#else
void run_ffmpeg(const fs::path& ffmpeg, const fs::path& list_path, const fs::path& video_path) {
    const std::string cmd =
        quote_arg(ffmpeg) +
        " -y -hide_banner -loglevel error"
        " -f concat -safe 0 -i " + quote_arg(list_path) +
        " -vf " + quote_text("pad=ceil(iw/2)*2:ceil(ih/2)*2:0:0:color=black,format=yuv420p") +
        " -movflags +faststart " +
        quote_arg(video_path);

    const int rc = std::system(cmd.c_str());
    if (rc != 0) {
        throw std::runtime_error("ffmpeg failed to encode video");
    }
}
#endif

std::vector<ManifestEntry> select_entries(const std::vector<ManifestEntry>& entries,
                                          const VideoEncodeOptions& options) {
    std::vector<ManifestEntry> selected;
    for (const auto& e : entries) {
        if (options.all_rows || e.row == options.first_row) {
            selected.push_back(e);
        }
    }
    std::sort(selected.begin(), selected.end(), [](const ManifestEntry& a, const ManifestEntry& b) {
        if (a.row != b.row) return a.row < b.row;
        return a.col < b.col;
    });
    return selected;
}

} // namespace

void encode_video_mp4(const fs::path& outdir,
                      const std::vector<ManifestEntry>& entries,
                      const fs::path& video_path,
                      const VideoEncodeOptions& options) {
    const auto selected = select_entries(entries, options);
    if (selected.empty()) {
        throw std::runtime_error("no frames available for video encoding");
    }

    const fs::path ffmpeg = find_ffmpeg();
    const fs::path list_path = outdir / "video_frames.txt";
    fs::create_directories(video_path.parent_path());

    {
        std::ofstream list(list_path);
        if (!list) throw std::runtime_error("cannot write ffmpeg list: " + list_path.string());
        const double duration = 1.0 / static_cast<double>(std::max(1, options.fps));
        for (const auto& e : selected) {
            const fs::path frame_path = fs::absolute(outdir / e.filename);
            std::string normalized = frame_path.string();
            std::replace(normalized.begin(), normalized.end(), '\\', '/');
            list << "file '" << normalized << "'\n";
            list << "duration " << duration << "\n";
        }
        std::string last = fs::absolute(outdir / selected.back().filename).string();
        std::replace(last.begin(), last.end(), '\\', '/');
        list << "file '" << last << "'\n";
    }

    run_ffmpeg(ffmpeg, list_path, video_path);
    if (!fs::exists(video_path)) {
        throw std::runtime_error("ffmpeg failed to encode video");
    }
}

} // namespace forge
