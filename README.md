# Simple Graphics Suite

All-in-one SKSE graphics plugin for Skyrim SE/AE/VR.

One plugin DLL, one shader compiler DLL, one ini. The plugin runs on its own and compiles HLSL through the compiler DLL into `Data/SKSE/Plugins/SimpleGraphicsSuite/ShaderCache`; the game receives the resulting bytecode directly. If [NativeSystemMenuFramework](https://github.com/RoseEden30/NativeSystemMenuFramework) is installed, every setting also shows up as real vanilla rows under System > Settings - optional, never required.

## Modules

- **Anti-aliasing** - TAA, FXAA, or NVIDIA DLAA through Streamline (not in VR), with texture deblur. Mutually exclusive; picking one turns the others off.
- **Post-processing** - doodlum's Vanilla HDR tonemap with six selectable curves and an exposure offset, FidelityFX RCAS sharpening, exposure/contrast/saturation/bloom intensity, `.cube` LUT color grading, screen-space global illumination, motion blur off the engine's own motion vector buffer, film grain, lens flare, distance haze, highlight glow, a vignette that can be limited to sneaking, underwater ripples with drips on the lens after surfacing, and rain drops on the lens when out in the rain.
- **Render scale** - renders the 3D scene below native resolution through the engine's dynamic resolution, then reconstructs with FidelityFX FSR1 (EASU). Ignored under FXAA and DLAA, which both take the resolution back.
- **Soft shadows** - scales the engine's own shadow softness with scene lighting: soft in dim/overcast light, sharp in direct sun, fixed indoors.
- **Accessibility** - protanopia, deuteranopia and tritanopia daltonization and a high contrast edge sharpening pass, both applied over the finished frame so they correct the UI too.
- **NVIDIA Reflex** - low-latency mode and an optional frame cap through NVAPI. No effect on AMD or Intel.

Anything switched off costs nothing at runtime.

## Compatibility

Modules another installed mod already owns are left off entirely, hooks included, and their rows are hidden from the menu. Community Shaders (and Open Shaders) takes over anti-aliasing, post-processing, Reflex and soft shadows that way, leaving accessibility - ENB is treated the same way. The ini keeps its values throughout, so removing that mod brings everything back. `[General] IgnoreModConflicts=1` runs them anyway.

## Building

Visual Studio 2022, CMake 3.21+, vcpkg with `VCPKG_ROOT` set.

```
git clone https://github.com/RoseEden30/SimpleGraphicsSuite
cd SimpleGraphicsSuite
cmake --preset release
cmake --build build/release
```

`extern/CommonLibSSE-NG` is a submodule pinned to a tested release. Fetch it
with the repository:

```
git submodule update --init --recursive
```

The NVIDIA SDKs under `extern/` are not stored in this repository. Fetch them
before configuring:

- `extern/nvapi` - the NVIDIA NVAPI SDK (`nvapi.h`, headers, `amd64/nvapi64.lib`)
- `extern/Streamline` - an NVIDIA Streamline SDK release, keeping its `include/`
  and `bin/x64/` layout

Run the two cmake commands from an **x64 Native Tools Command Prompt for
VS 2022**, so the MSVC environment is set up.

Set `SKYRIM_MODS_FOLDER` or `SKYRIM_FOLDER` to deploy on every build.

## Credits

- [doodlum](https://github.com/doodlum) - [skyrim-vanilla-hdr](https://github.com/doodlum/skyrim-vanilla-hdr) (tonemap shaders), [skyrim-lod-bias](https://github.com/doodlum/skyrim-lod-bias) (mip LOD bias), [skyrim-nvidia-reflex](https://github.com/doodlum/skyrim-nvidia-reflex), and SSEShaderTools (the shader-load entry patch).
- [Community Shaders](https://github.com/doodlum/skyrim-community-shaders) - the shader-replace hook, and the Streamline DLSS integration it is modeled on: frame buffer capture, camera constants, motion vector dilation, resource tagging.
- [alandtse](https://github.com/alandtse) - [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG), and [open-shaders](https://github.com/alandtse/open-shaders), which the jitter and post-processing hook sites were checked against.
- AMD - [FidelityFX FSR1](https://github.com/GPUOpen-Effects/FidelityFX-FSR), EASU and RCAS.
- NVIDIA - [Streamline](https://github.com/NVIDIA-RTX/Streamline) (DLAA goes through it, not the raw NGX SDK) and [NVAPI](https://github.com/NVIDIA/nvapi).
- Krzysztof Narkowicz - the [ACES fitted curve](https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/).
- Daltonization follows [Machado, Oliveira and Fernandes (2009)](https://www.inf.ufrgs.br/~oliveira/pubs_files/CVD_Simulation/CVD_Simulation.html) for the deficiency simulation and [Fidaner, Lin and Ozguven (2005)](http://scien.stanford.edu/class/psych221/projects/05/ofidaner/project_report.pdf) for the correction.

## License

GPL-3.0 with a modding exception, see [LICENSE](LICENSE) and [EXCEPTIONS.md](EXCEPTIONS.md).
