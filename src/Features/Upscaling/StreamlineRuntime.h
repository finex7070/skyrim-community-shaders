#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Inventory of the NVIDIA runtime files Streamline and DLSS Frame Generation need.
 *
 * The mod ships no NVIDIA binaries. Users place a complete Streamline release (all sl.*.dll
 * from one SDK version) plus nvngx_dlssg.dll in UserPluginDir; when that folder holds a
 * complete, version-consistent set it is used, otherwise the Streamline files that Community
 * Shaders installs in DefaultPluginDir are used unchanged. Streamline rejects plugins whose API
 * is newer than sl.interposer.dll, so a mixed set is reported instead of being loaded.
 */
class StreamlineRuntime
{
public:
	/** @brief Folder the user fills with a self-provided Streamline + DLSS Frame Generation set. */
	static constexpr const wchar_t* UserPluginDir = L"Data\\Shaders\\Upscaling\\Streamline-DLSSG";
	/** @brief Folder Community Shaders installs its own Streamline files in. */
	static constexpr const wchar_t* DefaultPluginDir = L"Data\\Shaders\\Upscaling\\Streamline";

	/** @brief Lowest Streamline version that offers Dynamic Multi Frame Generation and up to 6x. */
	static constexpr uint16_t kExtendedMfgMajor = 2;
	static constexpr uint16_t kExtendedMfgMinor = 11;

	/** @brief What a runtime file is used for. */
	enum class FileRole : uint8_t
	{
		kStreamlineCore,      ///< sl.interposer.dll / sl.common.dll
		kStreamlinePlugin,    ///< sl.dlss.dll / sl.reflex.dll / sl.pcl.dll
		kStreamlineFrameGen,  ///< sl.dlss_g.dll
		kNgxSuperResolution,  ///< nvngx_dlss.dll
		kNgxFrameGeneration   ///< nvngx_dlssg.dll
	};

	/** @brief Problems found in the user folder, reported in the log and the Upscaling menu. */
	enum Issue : uint32_t
	{
		kIssueNone = 0,
		kIssueUserDirIncomplete = 1u << 0,        ///< User folder has Streamline files but misses core or plugin files
		kIssueUserDirMixedVersions = 1u << 1,     ///< sl.*.dll in the user folder come from different releases
		kIssueFrameGenPluginMissing = 1u << 2,    ///< Active folder has no sl.dlss_g.dll
		kIssueFrameGenProviderMissing = 1u << 3,  ///< Active folder has no nvngx_dlssg.dll
		kIssueNoExtendedMfg = 1u << 4             ///< Active Streamline is older than 2.11 (no Dynamic MFG / 6x)
	};

	/** @brief One expected runtime file and what was found on disk. */
	struct FileStatus
	{
		const char* name = "";
		FileRole role = FileRole::kStreamlineCore;
		bool found = false;
		std::optional<REL::Version> version;
	};

	/** @brief Result of scanning one folder. */
	struct DirectoryScan
	{
		std::wstring dir;
		bool exists = false;
		std::vector<FileStatus> files;
		/** All Streamline core and plugin files (everything but DLSS-G and NGX) are present. */
		bool streamlineComplete = false;
		/** Every sl.*.dll present shares the same major.minor.patch version. */
		bool streamlineConsistent = false;
		/** Version of sl.interposer.dll, when present. */
		std::optional<REL::Version> streamlineVersion;
		/** sl.dlss_g.dll and nvngx_dlssg.dll are both present. */
		bool frameGenerationFilesPresent = false;
	};

	/** @brief Scans both folders and picks the active one; safe to call more than once. */
	void Scan();

	/** @brief Writes the scan result to the log. */
	void Log() const;

	/** @brief The folder Streamline loads from (relative to the game directory). */
	const std::wstring& ActiveDir() const { return active.dir; }

	/** @brief Scan of the folder Streamline loads from. */
	const DirectoryScan& Active() const { return active; }

	/** @brief Scan of the user folder, even when it is not used. */
	const DirectoryScan& User() const { return user; }

	/** @brief True when the user folder is the active one. */
	bool UsingUserDir() const { return usingUserDir; }

	/** @brief The active folder holds everything DLSS Frame Generation needs from disk. */
	bool FrameGenerationFilesAvailable() const { return active.frameGenerationFilesPresent && active.streamlineConsistent; }

	/** @brief The active Streamline is recent enough for Dynamic MFG and multipliers above 4x. */
	bool ExtendedMfgAvailable() const;

	/** @brief Bit set of Issue values found by the last Scan(). */
	uint32_t Issues() const { return issues; }

	/** @brief True after Scan() ran at least once. */
	bool Scanned() const { return scanned; }

private:
	static DirectoryScan ScanDirectory(const wchar_t* a_dir);

	DirectoryScan user;
	DirectoryScan fallback;
	DirectoryScan active;
	bool usingUserDir = false;
	uint32_t issues = kIssueNone;
	bool scanned = false;
};
