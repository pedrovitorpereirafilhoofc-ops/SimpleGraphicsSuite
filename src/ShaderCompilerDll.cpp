#include "ShaderCompilerDll.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace
{
    constexpr std::uint64_t kHashOffset = 14695981039346656037ULL;
    constexpr std::uint64_t kHashPrime = 1099511628211ULL;

    void SetError(char* a_buffer, std::size_t a_bufferSize, const char* a_message)
    {
        if (!a_buffer || a_bufferSize == 0)
            return;
        std::snprintf(a_buffer, a_bufferSize, "%s", a_message ? a_message : "unknown shader compiler error");
    }

    void SetErrorFormat(char* a_buffer, std::size_t a_bufferSize, const char* a_format, ...)
    {
        if (!a_buffer || a_bufferSize == 0)
            return;

        va_list args;
        va_start(args, a_format);
        std::vsnprintf(a_buffer, a_bufferSize, a_format, args);
        va_end(args);
    }

    void HashBytes(std::uint64_t& a_hash, const void* a_data, std::size_t a_size)
    {
        const auto* bytes = static_cast<const std::uint8_t*>(a_data);
        for (std::size_t i = 0; i < a_size; ++i) {
            a_hash ^= bytes[i];
            a_hash *= kHashPrime;
        }
    }

    void HashString(std::uint64_t& a_hash, std::string_view a_text)
    {
        HashBytes(a_hash, a_text.data(), a_text.size());
        HashBytes(a_hash, "\0", 1);
    }

    std::filesystem::path ResolveInclude(
        const std::filesystem::path& a_source, std::string_view a_include)
    {
        const auto include = std::filesystem::path(a_include);
        std::error_code ec;
        const auto current = std::filesystem::current_path(ec);
        std::vector<std::filesystem::path> candidates = {
            a_source.parent_path() / include,
        };
        if (!ec) {
            candidates.push_back(current / include);
            candidates.push_back(current / "Data" / "Shaders" / include);
        }

        for (const auto& candidate : candidates) {
            std::error_code ec;
            if (std::filesystem::is_regular_file(candidate, ec))
                return candidate;
        }
        return {};
    }

    bool HashSourceFile(const std::filesystem::path& a_source, std::uint64_t& a_hash,
        std::unordered_set<std::string>& a_visited, std::string& a_error)
    {
        std::error_code ec;
        auto normalized = std::filesystem::weakly_canonical(a_source, ec);
        if (ec)
            normalized = a_source.lexically_normal();

        const auto normalizedString = normalized.string();
        if (!a_visited.emplace(normalizedString).second)
            return true;

        std::ifstream source(a_source, std::ios::binary);
        if (!source) {
            a_error = "Couldn't read shader source: " + a_source.string();
            return false;
        }

        std::ostringstream contents;
        contents << source.rdbuf();
        const auto text = contents.str();
        HashString(a_hash, text);

        static const std::regex includeRegex(R"(#\s*include\s*[<"]([^">]+)[">])");
        for (std::sregex_iterator it(text.begin(), text.end(), includeRegex), end; it != end; ++it) {
            const auto include = (*it)[1].str();
            const auto includePath = ResolveInclude(a_source, include);
            if (includePath.empty()) {
                HashString(a_hash, include);
                HashString(a_hash, "missing");
                continue;
            }

            HashString(a_hash, include);
            if (!HashSourceFile(includePath, a_hash, a_visited, a_error))
                return false;
        }
        return true;
    }

    std::string ComputeCacheKey(const std::filesystem::path& a_source, const char* a_entryPoint,
        const char* a_target, const D3D_SHADER_MACRO* a_macros, std::string& a_error)
    {
        std::uint64_t hash = kHashOffset;
        HashString(hash, a_source.generic_string());

        std::unordered_set<std::string> visited;
        if (!HashSourceFile(a_source, hash, visited, a_error))
            return {};

        HashString(hash, a_entryPoint ? a_entryPoint : "");
        HashString(hash, a_target ? a_target : "");
        for (; a_macros && a_macros->Name; ++a_macros) {
            HashString(hash, a_macros->Name);
            HashString(hash, a_macros->Definition ? a_macros->Definition : "");
        }

        std::ostringstream output;
        output << std::hex << std::setw(16) << std::setfill('0') << hash;
        return output.str();
    }

    bool ReadCacheFile(const std::filesystem::path& a_path, std::uint8_t** a_bytecode,
        std::size_t* a_bytecodeSize)
    {
        std::ifstream cache(a_path, std::ios::binary | std::ios::ate);
        if (!cache)
            return false;

        const auto size = cache.tellg();
        if (size <= 0)
            return false;

        auto* data = static_cast<std::uint8_t*>(HeapAlloc(GetProcessHeap(), 0, static_cast<std::size_t>(size)));
        if (!data)
            return false;

        cache.seekg(0);
        cache.read(reinterpret_cast<char*>(data), static_cast<std::streamsize>(size));
        if (!cache) {
            HeapFree(GetProcessHeap(), 0, data);
            return false;
        }

        *a_bytecode = data;
        *a_bytecodeSize = static_cast<std::size_t>(size);
        return true;
    }

    bool WriteCacheFile(const std::filesystem::path& a_path, const void* a_data, std::size_t a_size)
    {
        const auto temporary = a_path.wstring() + L".tmp";
        std::ofstream cache(temporary, std::ios::binary | std::ios::trunc);
        if (!cache)
            return false;

        cache.write(static_cast<const char*>(a_data), static_cast<std::streamsize>(a_size));
        cache.close();
        if (!cache)
            return false;

        if (!MoveFileExW(temporary.c_str(), a_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temporary.c_str());
            return false;
        }
        return true;
    }

    bool CopyBlob(ID3DBlob* a_blob, std::uint8_t** a_bytecode, std::size_t* a_bytecodeSize)
    {
        const auto size = a_blob->GetBufferSize();
        auto* data = static_cast<std::uint8_t*>(HeapAlloc(GetProcessHeap(), 0, size));
        if (!data)
            return false;

        std::memcpy(data, a_blob->GetBufferPointer(), size);
        *a_bytecode = data;
        *a_bytecodeSize = size;
        return true;
    }
}

SGS_SHADERCOMPILER_EXPORT bool __stdcall CompileHlslToCache(const wchar_t* a_sourcePath,
    const wchar_t* a_cacheDirectory, const char* a_entryPoint, const char* a_target,
    const D3D_SHADER_MACRO* a_macros, std::uint8_t** a_bytecode, std::size_t* a_bytecodeSize,
    char* a_errorBuffer, std::size_t a_errorBufferSize)
{
    if (!a_sourcePath || !a_cacheDirectory || !a_entryPoint || !a_target || !a_bytecode || !a_bytecodeSize) {
        SetError(a_errorBuffer, a_errorBufferSize, "Missing HLSL compiler argument");
        return false;
    }

    *a_bytecode = nullptr;
    *a_bytecodeSize = 0;

    const std::filesystem::path source(a_sourcePath);
    const std::filesystem::path cacheDirectory(a_cacheDirectory);
    std::error_code ec;
    std::filesystem::create_directories(cacheDirectory, ec);
    if (ec) {
        SetErrorFormat(a_errorBuffer, a_errorBufferSize, "Couldn't create shader cache: %s", ec.message().c_str());
        return false;
    }

    std::string hashError;
    const auto key = ComputeCacheKey(source, a_entryPoint, a_target, a_macros, hashError);
    if (key.empty()) {
        SetError(a_errorBuffer, a_errorBufferSize, hashError.c_str());
        return false;
    }

    const auto cachePath = cacheDirectory / (key + ".cso");
    if (ReadCacheFile(cachePath, a_bytecode, a_bytecodeSize))
        return true;

    ID3DBlob* blob = nullptr;
    ID3DBlob* errors = nullptr;
    const auto flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
    const auto compiled = D3DCompileFromFile(source.c_str(), a_macros, D3D_COMPILE_STANDARD_FILE_INCLUDE,
        a_entryPoint, a_target, flags, 0, &blob, &errors);

    if (FAILED(compiled)) {
        SetError(a_errorBuffer, a_errorBufferSize,
            errors ? static_cast<const char*>(errors->GetBufferPointer()) : "D3DCompileFromFile failed");
        if (errors)
            errors->Release();
        if (blob)
            blob->Release();
        return false;
    }
    if (errors)
        errors->Release();

    if (!WriteCacheFile(cachePath, blob->GetBufferPointer(), blob->GetBufferSize())) {
        SetError(a_errorBuffer, a_errorBufferSize, "Couldn't write compiled shader cache");
        blob->Release();
        return false;
    }

    const bool copied = CopyBlob(blob, a_bytecode, a_bytecodeSize);
    blob->Release();
    if (!copied) {
        SetError(a_errorBuffer, a_errorBufferSize, "Couldn't allocate compiled shader bytecode");
        return false;
    }
    return true;
}

SGS_SHADERCOMPILER_EXPORT void __stdcall FreeCompiledShader(std::uint8_t* a_bytecode)
{
    if (a_bytecode)
        HeapFree(GetProcessHeap(), 0, a_bytecode);
}
