#include "RenderPass.h"

#include "ShaderCompilerDll.h"

#include <windows.h>

#include <d3dcompiler.h>
#include <mutex>
#include <vector>

namespace RenderPass
{
    namespace
    {
        std::mutex g_compileFailuresMutex;
        std::unordered_map<std::string, bool> g_compileFailures;

        std::string CompileFailureKey(const std::filesystem::path& a_path, const char* a_entryPoint,
            const char* a_target, const D3D_SHADER_MACRO* a_macros)
        {
            std::string key = a_path.string();
            key += '\n';
            key += a_entryPoint ? a_entryPoint : "";
            key += '\n';
            key += a_target ? a_target : "";
            for (; a_macros && a_macros->Name; ++a_macros) {
                key += '\n';
                key += a_macros->Name;
                key += '=';
                if (a_macros->Definition)
                    key += a_macros->Definition;
            }
            return key;
        }

        void RecordCompileFailure(const std::string& a_key)
        {
            std::lock_guard lock(g_compileFailuresMutex);
            g_compileFailures.emplace(a_key, true);
        }

        HMODULE GetCompilerDll()
        {
            static const HMODULE module = [] {
                const auto* plugin = SKSE::PluginDeclaration::GetSingleton();
                const auto pluginName = std::string(plugin->GetName());
                std::wstring moduleName(pluginName.begin(), pluginName.end());
                moduleName += L".dll";

                if (const auto pluginModule = GetModuleHandleW(moduleName.c_str())) {
                    std::vector<wchar_t> path(32768);
                    const auto length = GetModuleFileNameW(pluginModule, path.data(), static_cast<DWORD>(path.size()));
                    if (length > 0 && length < path.size()) {
                        const auto compilerPath =
                            std::filesystem::path(path.data()).parent_path() / L"SimpleGraphicsSuiteShaderCompiler.dll";
                        if (const auto loaded = LoadLibraryW(compilerPath.c_str()))
                            return loaded;
                    }
                }
                return LoadLibraryW(L"SimpleGraphicsSuiteShaderCompiler.dll");
            }();

            if (!module)
                logger::error("RenderPass: couldn't load SimpleGraphicsSuiteShaderCompiler.dll");
            return module;
        }

        template <class T>
        T GetCompilerFunction(const char* a_name)
        {
            static T cache = nullptr;
            if (!cache) {
                if (const auto module = GetCompilerDll())
                    cache = reinterpret_cast<T>(GetProcAddress(module, a_name));
            }
            return cache;
        }

        bool CompileHlslBytecode(const std::filesystem::path& a_path, const char* a_entryPoint,
            const char* a_target, const D3D_SHADER_MACRO* a_macros, std::uint8_t** a_bytecode,
            std::size_t* a_bytecodeSize)
        {
            const auto failureKey = CompileFailureKey(a_path, a_entryPoint, a_target, a_macros);
            {
                std::lock_guard lock(g_compileFailuresMutex);
                if (g_compileFailures.contains(failureKey))
                    return false;
            }

            const auto compile = GetCompilerFunction<CompileHlslToCache_t>("CompileHlslToCache");
            if (!compile) {
                logger::error("RenderPass: SimpleGraphicsSuiteShaderCompiler.dll has no CompileHlslToCache export");
                RecordCompileFailure(failureKey);
                return false;
            }

            const auto* plugin = SKSE::PluginDeclaration::GetSingleton();
            const auto cacheDirectory =
                std::filesystem::path("Data/SKSE/Plugins") / std::string(plugin->GetName()) / "ShaderCache";

            char errors[4096] = {};
            if (!compile(a_path.c_str(), cacheDirectory.c_str(), a_entryPoint, a_target, a_macros,
                    a_bytecode, a_bytecodeSize, errors, sizeof(errors))) {
                logger::warn("RenderPass: shader compile failed for {} [{}]: {}", a_path.string(), a_target,
                    errors[0] ? errors : "unknown error");
                RecordCompileFailure(failureKey);
                return false;
            }
            return true;
        }

        void FreeCompiledShader(std::uint8_t* a_bytecode)
        {
            if (!a_bytecode)
                return;
            if (const auto freeBytecode = GetCompilerFunction<FreeCompiledShader_t>("FreeCompiledShader"))
                freeBytecode(a_bytecode);
        }

        constexpr const char* kFullScreenTriangleVS = R"(
            void main(uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0)
            {
                uv = float2((id << 1) & 2, id & 2);
                pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
            }
        )";

        REX::W32::ID3D11VertexShader* g_fullScreenTriangleVS = nullptr;

        REX::W32::ID3D11VertexShader* GetFullScreenTriangleVS()
        {
            if (g_fullScreenTriangleVS)
                return g_fullScreenTriangleVS;

            auto* device = RE::BSGraphics::Renderer::GetSingleton()->GetRuntimeData().forwarder;

            ID3DBlob* shaderBlob = nullptr;
            ID3DBlob* errors = nullptr;
            const auto compiled = D3DCompile(kFullScreenTriangleVS, strlen(kFullScreenTriangleVS), "RenderPass_VS",
                nullptr, nullptr, "main", "vs_5_0",
                D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &shaderBlob, &errors);

            if (FAILED(compiled)) {
                logger::error("RenderPass: full-screen triangle VS failed to compile: {}",
                    errors ? static_cast<const char*>(errors->GetBufferPointer()) : "unknown error");
                if (errors)
                    errors->Release();
                if (shaderBlob)
                    shaderBlob->Release();
                return nullptr;
            }
            if (errors)
                errors->Release();

            device->CreateVertexShader(
                shaderBlob->GetBufferPointer(), shaderBlob->GetBufferSize(), nullptr, &g_fullScreenTriangleVS);
            shaderBlob->Release();

            return g_fullScreenTriangleVS;
        }
    }

    REX::W32::ID3D11PixelShader* CompilePixelShader(
        const std::filesystem::path& a_path, const D3D_SHADER_MACRO* a_macros)
    {
        auto* device = RE::BSGraphics::Renderer::GetSingleton()->GetRuntimeData().forwarder;
        std::uint8_t* bytecode = nullptr;
        std::size_t bytecodeSize = 0;
        if (!CompileHlslBytecode(a_path, "main", "ps_5_0", a_macros, &bytecode, &bytecodeSize))
            return nullptr;

        REX::W32::ID3D11PixelShader* shader = nullptr;
        const auto created = device->CreatePixelShader(bytecode, bytecodeSize, nullptr, &shader);
        FreeCompiledShader(bytecode);

        if (FAILED(created)) {
            logger::warn("RenderPass: pixel shader creation failed for {}", a_path.string());
            return nullptr;
        }
        return shader;
    }

    ID3D11ComputeShader* CompileComputeShader(
        const std::filesystem::path& a_path, const D3D_SHADER_MACRO* a_macros)
    {
        auto* device = RE::BSGraphics::Renderer::GetSingleton()->GetRuntimeData().forwarder;
        std::uint8_t* bytecode = nullptr;
        std::size_t bytecodeSize = 0;
        if (!CompileHlslBytecode(a_path, "main", "cs_5_0", a_macros, &bytecode, &bytecodeSize))
            return nullptr;

        ID3D11ComputeShader* shader = nullptr;
        const auto created = device->CreateComputeShader(bytecode, bytecodeSize, nullptr, &shader);
        FreeCompiledShader(bytecode);

        if (FAILED(created)) {
            logger::warn("RenderPass: compute shader creation failed for {}", a_path.string());
            return nullptr;
        }
        return shader;
    }

    void ClearCompileFailureCache()
    {
        std::lock_guard lock(g_compileFailuresMutex);
        g_compileFailures.clear();
    }

    void Draw(REX::W32::ID3D11RenderTargetView* a_rtv, std::uint32_t a_width, std::uint32_t a_height,
        REX::W32::ID3D11PixelShader* a_pixelShader,
        std::initializer_list<REX::W32::ID3D11ShaderResourceView*> a_srvs,
        std::initializer_list<REX::W32::ID3D11SamplerState*>      a_samplers)
    {
        auto* vs = GetFullScreenTriangleVS();
        if (!vs || !a_pixelShader || !a_rtv)
            return;

        auto* context = RE::BSGraphics::Renderer::GetSingleton()->GetRuntimeData().context;

        REX::W32::D3D11_VIEWPORT viewport{};
        viewport.width = static_cast<float>(a_width);
        viewport.height = static_cast<float>(a_height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        context->RSSetViewports(1, &viewport);

        context->OMSetRenderTargets(1, &a_rtv, nullptr);

        // Whatever the engine left bound would otherwise blend, scissor or
        // depth-test this pass, and any live GS/HS/DS would run on it.
        context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
        context->OMSetDepthStencilState(nullptr, 0);
        context->RSSetState(nullptr);
        context->GSSetShader(nullptr, nullptr, 0);
        context->HSSetShader(nullptr, nullptr, 0);
        context->DSSetShader(nullptr, nullptr, 0);

        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(REX::W32::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs, nullptr, 0);
        context->PSSetShader(a_pixelShader, nullptr, 0);

        if (a_srvs.size() > 0)
            context->PSSetShaderResources(0, static_cast<std::uint32_t>(a_srvs.size()), a_srvs.begin());
        if (a_samplers.size() > 0)
            context->PSSetSamplers(0, static_cast<std::uint32_t>(a_samplers.size()), a_samplers.begin());

        context->Draw(3, 0);
    }

    namespace
    {
        template <class T>
        void SafeRelease(T*& a_object)
        {
            if (a_object) {
                a_object->Release();
                a_object = nullptr;
            }
        }
    }

    StateBackup::StateBackup() :
        _context(reinterpret_cast<ID3D11DeviceContext*>(RE::BSGraphics::Renderer::GetSingleton()->GetRuntimeData().context))
    {
        _context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, _rtvs, &_dsv);
        _context->RSGetViewports(&_viewportCount, _viewports);
        _context->OMGetBlendState(&_blend, _blendFactor, &_sampleMask);
        _context->OMGetDepthStencilState(&_depthStencil, &_stencilRef);
        _context->RSGetState(&_rasterizer);
        _context->VSGetShader(&_vs, nullptr, nullptr);
        _context->PSGetShader(&_ps, nullptr, nullptr);
        _context->GSGetShader(&_gs, nullptr, nullptr);
        _context->HSGetShader(&_hs, nullptr, nullptr);
        _context->DSGetShader(&_ds, nullptr, nullptr);
        _context->IAGetInputLayout(&_inputLayout);
        _context->IAGetPrimitiveTopology(&_topology);
        _context->PSGetShaderResources(0, 1, &_psSRV);
        _context->PSGetSamplers(0, 1, &_psSampler);
        _context->PSGetConstantBuffers(0, 1, &_psCB);
    }

    StateBackup::~StateBackup()
    {
        _context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, _rtvs, _dsv);
        _context->RSSetViewports(_viewportCount, _viewports);
        _context->OMSetBlendState(_blend, _blendFactor, _sampleMask);
        _context->OMSetDepthStencilState(_depthStencil, _stencilRef);
        _context->RSSetState(_rasterizer);
        _context->VSSetShader(_vs, nullptr, 0);
        _context->PSSetShader(_ps, nullptr, 0);
        _context->GSSetShader(_gs, nullptr, 0);
        _context->HSSetShader(_hs, nullptr, 0);
        _context->DSSetShader(_ds, nullptr, 0);
        _context->IASetInputLayout(_inputLayout);
        _context->IASetPrimitiveTopology(_topology);
        _context->PSSetShaderResources(0, 1, &_psSRV);
        _context->PSSetSamplers(0, 1, &_psSampler);
        _context->PSSetConstantBuffers(0, 1, &_psCB);

        for (auto*& rtv : _rtvs)
            SafeRelease(rtv);
        SafeRelease(_dsv);
        SafeRelease(_blend);
        SafeRelease(_depthStencil);
        SafeRelease(_rasterizer);
        SafeRelease(_vs);
        SafeRelease(_ps);
        SafeRelease(_gs);
        SafeRelease(_hs);
        SafeRelease(_ds);
        SafeRelease(_inputLayout);
        SafeRelease(_psSRV);
        SafeRelease(_psSampler);
        SafeRelease(_psCB);
    }
}
