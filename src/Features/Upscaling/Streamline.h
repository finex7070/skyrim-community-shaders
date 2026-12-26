#pragma once

#include "../../Buffer.h"
#include "../../State.h"

#include <chrono>
#include <cstdint>
#include <d3d11_4.h>
#include <d3d12.h>

#define NV_WINDOWS

#pragma warning(push)
#pragma warning(disable: 4471)
#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>
#include <sl_dlss_g.h>
#include <sl_matrix_helpers.h>
#include <sl_pcl.h>
#include <sl_reflex.h>
#include <sl_version.h>
#pragma warning(pop)

#include "StreamlineRuntime.h"

class WrappedResource;

/** @brief Manages NVIDIA Streamline integration for DLSS upscaling and Reflex latency reduction. */
class Streamline
{
public:
	Streamline() = default;

	/** @brief Inventory of the user-provided NVIDIA runtime files; decides which folder Streamline loads from. */
	StreamlineRuntime runtime;

	/** @brief Folder sl.interposer.dll and the Streamline plugins are loaded from. */
	const wchar_t* PluginDir() const { return runtime.ActiveDir().empty() ? StreamlineRuntime::DefaultPluginDir : runtime.ActiveDir().c_str(); }

	/** @brief Returns the short identifier used for logging. */
	inline std::string GetShortName() { return "Streamline"; }

	bool enabledAtBoot = false;
	bool initialized = false;
	bool triedInitialization = false;

	/** Streamline runs on the D3D12 proxy device with DLSS Frame Generation instead of on the D3D11 device. */
	bool d3d12Mode = false;

	bool featureDLSS = false;
	bool featureDLSSG = false;
	bool featureReflex = false;
	bool featurePCL = false;
	bool reflexSupportedOnCurrentAdapter = false;

	sl::ViewportHandle viewport{ 0 };
	static constexpr uint32_t MAX_RESOLUTION = 8192;
	HMODULE interposer = NULL;

	// SL Interposer Functions
	PFun_slInit* slInit{};
	PFun_slShutdown* slShutdown{};
	PFun_slIsFeatureSupported* slIsFeatureSupported{};
	PFun_slIsFeatureLoaded* slIsFeatureLoaded{};
	PFun_slSetFeatureLoaded* slSetFeatureLoaded{};
	PFun_slEvaluateFeature* slEvaluateFeature{};
	PFun_slAllocateResources* slAllocateResources{};
	PFun_slFreeResources* slFreeResources{};
	PFun_slSetTagForFrame* slSetTagForFrame{};
	PFun_slGetFeatureRequirements* slGetFeatureRequirements{};
	PFun_slGetFeatureVersion* slGetFeatureVersion{};
	PFun_slUpgradeInterface* slUpgradeInterface{};
	PFun_slSetConstants* slSetConstants{};
	PFun_slGetNativeInterface* slGetNativeInterface{};
	PFun_slGetFeatureFunction* slGetFeatureFunction{};
	PFun_slGetNewFrameToken* slGetNewFrameToken{};
	PFun_slSetD3DDevice* slSetD3DDevice{};

	// DLSS specific functions
	PFun_slDLSSGetOptimalSettings* slDLSSGetOptimalSettings{};
	PFun_slDLSSGetState* slDLSSGetState{};
	PFun_slDLSSSetOptions* slDLSSSetOptions{};

	// DLSS Frame Generation specific functions
	PFun_slDLSSGGetState* slDLSSGGetState{};
	PFun_slDLSSGSetOptions* slDLSSGSetOptions{};

	/** @brief What Streamline reported for DLSS Frame Generation on the last presented frame. */
	struct DLSSGStatus
	{
		uint32_t framesToGenerateMax = 0;  ///< 1 = 2x; raised by RTX 50 or a frame-generation unlocker
		uint32_t framesToGenerate = 0;     ///< Generated frames requested for the last frame (0 = off)
		uint32_t framesPresented = 0;      ///< Frames actually presented for the last rendered frame
		bool dynamicSupported = false;     ///< Dynamic Multi Frame Generation is available
		bool active = false;               ///< DLSS Frame Generation was on for the last frame
		uint32_t status = 0;               ///< sl::DLSSGStatus bits
	};
	DLSSGStatus dlssgStatus{};

	/** @brief D3D12 inputs DLSS Frame Generation reads; all are shared with the D3D11 renderer. */
	struct DLSSGInputs
	{
		ID3D12Resource* depth = nullptr;
		ID3D12Resource* motionVectors = nullptr;
		ID3D12Resource* hudless = nullptr;
		ID3D12Resource* ui = nullptr;
		sl::Extent renderExtent{};   ///< Area of depth and motion vectors holding this frame's render resolution
		sl::Extent displayExtent{};  ///< Back buffer area
	};

	// Reflex specific functions
	PFun_slReflexGetState* slReflexGetState{};
	PFun_slReflexSleep* slReflexSleep{};
	PFun_slReflexSetOptions* slReflexSetOptions{};
	PFun_slPCLSetMarker* slPCLSetMarker{};

	Util::FrameChecker frameChecker;
	sl::FrameToken* frameToken = nullptr;

	bool isRTXBelow40series = false;

	struct ReflexOptionsCache
	{
		bool valid = false;
		sl::ReflexMode mode = sl::ReflexMode::eOff;
		uint32_t frameLimitUs = 0;
		bool useMarkersToOptimize = false;
	};
	ReflexOptionsCache reflexOptionsCache{};
	sl::DLSSGOptions dlssgOptionsApplied{};
	bool dlssgOptionsValid = false;
	bool dlssgTagsSet = false;
	uint32_t lastReflexSleepFrame = UINT32_MAX;

	/**
	 * @brief Executes DLSS evaluation for a single viewport with the given resources.
	 * @param vp The viewport handle identifying the DLSS instance.
	 * @param colorIn Input color texture to upscale.
	 * @param colorOut Output texture receiving the upscaled result.
	 * @param depth Depth buffer for temporal reprojection.
	 * @param mvec Per-pixel motion vectors.
	 * @param reactiveMask Reactive mask for temporal stability hints.
	 * @param transparencyMask Mask for transparency and composition handling.
	 * @param extentIn Input resolution extent.
	 * @param extentOut Output resolution extent.
	 * @param outputWidth Target output width for DLSS options.
	 * @param a_commandBuffer D3D11 immediate context or open D3D12 command list, matching Streamline's render API.
	 * @return True when DLSS wrote colorOut; otherwise colorOut holds no valid image for this frame.
	 */
	bool EvaluateDLSS(sl::ViewportHandle vp,
		sl::Resource& colorIn, sl::Resource& colorOut, sl::Resource& depth,
		sl::Resource& mvec, sl::Resource& reactiveMask, sl::Resource& transparencyMask,
		const sl::Extent& extentIn, const sl::Extent& extentOut, uint32_t outputWidth, void* a_commandBuffer);

	/** Consecutive failed DLSS frames after which DLSS is given up for TAA; rides out single-frame hiccups. */
	static constexpr uint32_t kMaxDLSSFailures = 10;
	/** Delays of the automatic retries after DLSS fell back to TAA, e.g. after a short VRAM shortage (eWarnOutOfVRAM). */
	static constexpr float kDLSSRetryDelaysSeconds[] = { 5.0f, 10.0f, 20.0f, 30.0f, 60.0f };
	static constexpr uint32_t kMaxDLSSRetries = static_cast<uint32_t>(std::size(kDLSSRetryDelaysSeconds));
	/** DLSS has to run this long after a successful retry before the retry budget is refilled. */
	static constexpr float kDLSSStableSeconds = 60.0f;

	uint32_t dlssFailureStreak = 0;
	bool dlssFailed = false;  ///< DLSS kept failing at runtime; Upscaling::GetUpscaleMethod uses TAA instead
	uint32_t dlssRetryCount = 0;
	bool dlssRetrying = false;  ///< DLSS runs again on a retry and has not produced a frame yet
	std::chrono::steady_clock::time_point dlssRetryAt{};
	std::chrono::steady_clock::time_point dlssRecoveredAt{};

	/** @brief Counts a frame DLSS could not upscale and sets dlssFailed once the streak reaches kMaxDLSSFailures. */
	void ReportDLSSFailure(std::string_view a_reason);

	/** @brief Lets DLSS run again after a failure, e.g. when the user picks an upscaling method. */
	void ResetDLSSFailure();

	/** @brief Called once per frame: re-enables DLSS when a retry is due and refills the retry budget once DLSS is stable. */
	void UpdateDLSSRetry();

	/** @brief True while DLSS is on TAA and an automatic retry is still pending. */
	bool IsDLSSRetryPending() const { return dlssFailed && dlssRetryCount < kMaxDLSSRetries; }

	// Shared D3D11<->D3D12 textures for DLSS Super Resolution while Streamline runs on the D3D12 device
	WrappedResource* dlssColorShared12 = nullptr;
	WrappedResource* dlssOutputShared12 = nullptr;
	WrappedResource* dlssDepthShared12 = nullptr;
	WrappedResource* dlssMotionVectorsShared12 = nullptr;
	WrappedResource* dlssReactiveShared12 = nullptr;
	WrappedResource* dlssTransparencyShared12 = nullptr;

	/** @brief Creates the D3D12 interop textures for DLSS Super Resolution, or recreates them after a size or format change. */
	bool EnsureD3D12UpscaleResources();

	/** @brief Waits for pending D3D12 upscale work and releases the DLSS interop textures. */
	void DestroyD3D12UpscaleResources();

	/**
	 * @brief Copies the DLSS inputs to D3D12, evaluates DLSS there and copies the result back to a_colorOut.
	 * @return True when a_colorOut holds the upscaled image; it is left untouched otherwise.
	 */
	bool UpscaleD3D12(ID3D11Resource* a_upscalingTexture, ID3D11Resource* a_colorOut, ID3D11Resource* a_reactiveMask,
		ID3D11Resource* a_transparencyCompositionMask, ID3D11Resource* a_motionVectors,
		const sl::Extent& a_extentIn, const sl::Extent& a_extentOut, uint32_t a_outputWidth);

	// Frame whose constants were already sent; DLSS and DLSS-G share one set per frame
	uint32_t constantsFrame = UINT32_MAX;

	// Cached DLL version info for Streamline plugin directory
	static std::vector<std::pair<std::string, std::string>> dllVersions;

	/**
	 * @brief Loads the Streamline interposer DLL and initializes the SDK with feature preferences.
	 * @param a_requestDLSSG Initialize for D3D12 with DLSS Frame Generation when the runtime files allow it.
	 */
	void LoadInterposer(bool a_requestDLSSG);

	/** @brief Shuts Streamline down after DLSS Frame Generation turned out to be unusable on the D3D12 device. */
	void ShutdownAfterFailedDLSSG();

	/**
	 * @brief Upgrades a native D3D12 device or DXGI factory to its Streamline proxy.
	 * @param a_interface In: an owned native interface. Out: the proxy, which owns the native interface.
	 * @return False when Streamline refused the upgrade; the native interface is left untouched then.
	 */
	bool UpgradeInterface(void** a_interface);

	/**
	 * @brief Tags DLSS Frame Generation inputs, sets frame constants and options for the frame about to present.
	 * @param a_commandList Open command list executed before the swap chain Present.
	 * @param a_useFrameGeneration Generate frames for this frame; false switches DLSS-G off (menus, loading).
	 * @param a_inputs Shared D3D12 resources and extents for this frame.
	 */
	void PrepareDLSSGPresent(ID3D12GraphicsCommandList* a_commandList, bool a_useFrameGeneration, const DLSSGInputs& a_inputs);

	/** @brief Switches DLSS Frame Generation off and clears its input tags, e.g. before a swap chain resize. */
	void DisableDLSSG();

	/** @brief Sends a PCL latency marker for the current frame when PCL is available. */
	void SetPCLMarker(sl::PCLMarker a_marker);

	/**
	 * @brief Queries available Streamline features (DLSS, Reflex, PCL) on the given adapter.
	 * @param a_adapter The DXGI adapter to check feature support against.
	 */
	void CheckFeatures(IDXGIAdapter* a_adapter);

	/** @brief Binds DLSS and Reflex feature functions after the D3D device is created. */
	void PostDevice();

	/** @brief Acquires a new frame token from Streamline for the current frame. */
	bool EnsureFrameToken();
	/**
	 * @brief Sets camera and jitter constants on the Streamline viewport for the current frame.
	 * @param p_viewport The viewport handle to configure.
	 * @return True if constants were set successfully.
	 */
	bool CheckFrameConstants(sl::ViewportHandle p_viewport);

	/**
	 * @brief Detects whether the GPU is an NVIDIA RTX card below the 40-series generation.
	 * @param a_adapter The DXGI adapter to inspect.
	 * @return True if the adapter is RTX 20xx or 30xx series.
	 */
	bool IsRTXAndBelow40Series(IDXGIAdapter* a_adapter);

	/**
	 * @brief Configures DLSS quality mode and resolution options for a viewport.
	 * @param p_viewport The viewport handle to configure.
	 * @param width The target output width.
	 */
	void SetDLSSOptions(sl::ViewportHandle p_viewport, uint32_t width);

	/**
	 * @brief Dispatches DLSS upscaling for the current frame.
	 * @param a_upscalingTexture The input color texture to upscale.
	 * @param a_reactiveMask Reactive mask for temporal stability hints.
	 * @param a_transparencyCompositionMask Mask for transparency handling.
	 * @param a_motionVectors Per-pixel motion vectors for temporal reprojection.
	 */
	void Upscale(ID3D11Resource* a_upscalingTexture, ID3D11Resource* a_reactiveMask, ID3D11Resource* a_transparencyCompositionMask, ID3D11Resource* a_motionVectors);

	/** @brief Returns whether DLSS Super Resolution runs on the D3D12 device, next to DLSS Frame Generation. */
	bool UsesD3D12Upscale() const { return d3d12Mode && featureDLSS; }

	/**
	 * @brief Returns the shared R32_FLOAT depth UAV EncodeTexturesCS fills when DLSS runs on D3D12.
	 * @return Null when DLSS runs on D3D11 or the interop textures could not be created.
	 */
	ID3D11UnorderedAccessView* GetD3D12DepthUAV();

	/** @brief Updates Reflex latency reduction state and performs the Reflex sleep call. */
	void UpdateReflex();

	/** @brief Frees DLSS viewport resources through the Streamline SDK. */
	void DestroyDLSSResources();
};
