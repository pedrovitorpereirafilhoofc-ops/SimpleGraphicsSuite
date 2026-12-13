#pragma once

#include <cstddef>
#include <cstdint>
#include <d3dcompiler.h>

#if defined(SIMPLEGRAPHICSSUITE_SHADERCOMPILER_DLL)
#define SGS_SHADERCOMPILER_EXPORT extern "C" __declspec(dllexport)
#else
#define SGS_SHADERCOMPILER_EXPORT extern "C"
#endif

SGS_SHADERCOMPILER_EXPORT bool __stdcall CompileHlslToCache(const wchar_t* a_sourcePath,
    const wchar_t* a_cacheDirectory, const char* a_entryPoint, const char* a_target,
    const D3D_SHADER_MACRO* a_macros, std::uint8_t** a_bytecode, std::size_t* a_bytecodeSize,
    char* a_errorBuffer, std::size_t a_errorBufferSize);

SGS_SHADERCOMPILER_EXPORT void __stdcall FreeCompiledShader(std::uint8_t* a_bytecode);

using CompileHlslToCache_t = bool(__stdcall*)(const wchar_t* a_sourcePath, const wchar_t* a_cacheDirectory,
    const char* a_entryPoint, const char* a_target, const D3D_SHADER_MACRO* a_macros,
    std::uint8_t** a_bytecode, std::size_t* a_bytecodeSize, char* a_errorBuffer,
    std::size_t a_errorBufferSize);

using FreeCompiledShader_t = void(__stdcall*)(std::uint8_t* a_bytecode);
