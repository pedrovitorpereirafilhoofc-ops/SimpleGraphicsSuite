// Continuous sliders (sharpening, grading, bloom, motion blur) read this
// cbuffer every frame instead of being baked in as compile-time macros -
// PostProcessing.cpp updates it directly, no shader recompile needed, so
// dragging a slider in the menu is instant.
#ifndef SIMPLEGRAPHICSSUITE_SETTINGS_HLSLI
#define SIMPLEGRAPHICSSUITE_SETTINGS_HLSLI

cbuffer SimpleGraphicsSuiteSettings : register(b13)
{
	float SGS_Sharpening;
	float SGS_Exposure;
	float SGS_Contrast;
	float SGS_Saturation;
	float SGS_BloomIntensity;
	float SGS_MotionBlurAmount;
	float SGS_UpscalingEnabled;
	float SGS_LUTStrength;
	float SGS_LUTSize;
	float SGS_TonemapMethod;  // 1=channel, 2=peak, 3=average luma, 4=Frostbyte, 5=ACES, 6=AgX
	float SGS_Vignette;       // 0.0-1.0, 0=off
	float SGS_PostProcessingEnabled;  // gates only the ENB grading, see main()'s Vanilla() fallback
	float SGS_FilmGrain;       // 0.0-1.0, 0=off
	float SGS_GrainTime;       // seconds, wraps
	float SGS_LensFlare;       // 0.0-1.0, 0=off
	float SGS_DistanceHaze;  // 0.0-1.0, 0=off
	float SGS_CameraNear;
	float SGS_CameraFar;
	float SGS_HighlightGlow;  // 0.0-1.0, 0=off
	float SGS_TonemapExposureOffset;  // stops, -2.0 to 2.0
	float SGS_LoadingScreen;  // 1 while the loading menu is open, else 0
	float SGS_UnderwaterWarp;  // 0.0-1.0, fades in and out when diving
	float SGS_LensDrops;       // 0.0-1.0, fades to 0 as the lens dries
	float SGS_LensDropsTime;   // seconds, random origin per wetting
	float SGS_DiveSplash;      // 1 on diving in, fades to 0
	float SGS_LensFilm;        // 1 on surfacing, fades to 0
	float SGS_SSGIIntensity;   // 0.0-1.0, 0=off
};

#define SHARPENING_AMOUNT SGS_Sharpening
#define SETTING_UIHCG_Exposure SGS_Exposure
#define SETTING_UIHCG_Contrast SGS_Contrast
#define SETTING_UIHCG_Saturation SGS_Saturation
// The slider is 0-1; doubling keeps its midpoint on the original's own 1.0.
#define SETTING_UIB_BloomIntensity (SGS_BloomIntensity * 2.0)
#define MOTION_BLUR_AMOUNT SGS_MotionBlurAmount

#endif
