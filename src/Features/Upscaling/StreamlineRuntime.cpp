#include "StreamlineRuntime.h"

#include <algorithm>
#include <array>
#include <filesystem>

#include "../../Utils/WinApi.h"

namespace
{
	struct ExpectedFile
	{
		const char* name;
		const wchar_t* wname;
		StreamlineRuntime::FileRole role;
	};

	constexpr std::array kExpectedFiles{
		ExpectedFile{ "sl.interposer.dll", L"sl.interposer.dll", StreamlineRuntime::FileRole::kStreamlineCore },
		ExpectedFile{ "sl.common.dll", L"sl.common.dll", StreamlineRuntime::FileRole::kStreamlineCore },
		ExpectedFile{ "sl.dlss.dll", L"sl.dlss.dll", StreamlineRuntime::FileRole::kStreamlinePlugin },
		ExpectedFile{ "sl.reflex.dll", L"sl.reflex.dll", StreamlineRuntime::FileRole::kStreamlinePlugin },
		ExpectedFile{ "sl.pcl.dll", L"sl.pcl.dll", StreamlineRuntime::FileRole::kStreamlinePlugin },
		ExpectedFile{ "sl.dlss_g.dll", L"sl.dlss_g.dll", StreamlineRuntime::FileRole::kStreamlineFrameGen },
		ExpectedFile{ "nvngx_dlss.dll", L"nvngx_dlss.dll", StreamlineRuntime::FileRole::kNgxSuperResolution },
		ExpectedFile{ "nvngx_dlssg.dll", L"nvngx_dlssg.dll", StreamlineRuntime::FileRole::kNgxFrameGeneration }
	};

	bool IsStreamlineModule(StreamlineRuntime::FileRole a_role)
	{
		return a_role == StreamlineRuntime::FileRole::kStreamlineCore ||
		       a_role == StreamlineRuntime::FileRole::kStreamlinePlugin ||
		       a_role == StreamlineRuntime::FileRole::kStreamlineFrameGen;
	}

	bool SameRelease(const REL::Version& a_lhs, const REL::Version& a_rhs)
	{
		return a_lhs.major() == a_rhs.major() && a_lhs.minor() == a_rhs.minor() && a_lhs.patch() == a_rhs.patch();
	}

	std::string Narrow(const std::wstring& a_text)
	{
		return stl::utf16_to_utf8(a_text).value_or(std::string{});
	}
}

StreamlineRuntime::DirectoryScan StreamlineRuntime::ScanDirectory(const wchar_t* a_dir)
{
	DirectoryScan scan;
	scan.dir = a_dir;

	std::error_code ec;
	const std::filesystem::path dir(a_dir);
	scan.exists = std::filesystem::is_directory(dir, ec);

	bool streamlineComplete = true;
	bool streamlineConsistent = true;
	std::optional<REL::Version> releaseVersion;
	bool frameGenPlugin = false;
	bool frameGenProvider = false;

	for (const auto& expected : kExpectedFiles) {
		FileStatus status;
		status.name = expected.name;
		status.role = expected.role;

		if (scan.exists) {
			const auto path = dir / expected.wname;
			status.found = std::filesystem::is_regular_file(path, ec);
			if (status.found)
				status.version = Util::GetDllVersion(path.wstring());
		}

		const bool requiredStreamlineFile = expected.role == FileRole::kStreamlineCore || expected.role == FileRole::kStreamlinePlugin;
		if (requiredStreamlineFile && !status.found)
			streamlineComplete = false;

		if (IsStreamlineModule(expected.role) && status.found) {
			if (!status.version) {
				streamlineConsistent = false;
			} else if (!releaseVersion) {
				releaseVersion = status.version;
			} else if (!SameRelease(*releaseVersion, *status.version)) {
				streamlineConsistent = false;
			}
		}

		if (expected.role == FileRole::kStreamlineCore && std::string_view(expected.name) == "sl.interposer.dll")
			scan.streamlineVersion = status.version;
		if (expected.role == FileRole::kStreamlineFrameGen)
			frameGenPlugin = status.found;
		if (expected.role == FileRole::kNgxFrameGeneration)
			frameGenProvider = status.found;

		scan.files.push_back(status);
	}

	scan.streamlineComplete = scan.exists && streamlineComplete;
	scan.streamlineConsistent = scan.exists && streamlineConsistent && releaseVersion.has_value();
	scan.frameGenerationFilesPresent = frameGenPlugin && frameGenProvider;
	return scan;
}

void StreamlineRuntime::Scan()
{
	user = ScanDirectory(UserPluginDir);
	fallback = ScanDirectory(DefaultPluginDir);
	issues = kIssueNone;

	// The mod ships this folder with only README.txt in it; it counts as configured once the user
	// has copied at least one Streamline module into it.
	const bool userProvidedFiles = std::ranges::any_of(user.files, [](const FileStatus& a_file) {
		return a_file.found && IsStreamlineModule(a_file.role);
	});
	if (userProvidedFiles) {
		if (!user.streamlineComplete)
			issues |= kIssueUserDirIncomplete;
		if (!user.streamlineConsistent)
			issues |= kIssueUserDirMixedVersions;
	}

	usingUserDir = userProvidedFiles && user.streamlineComplete && user.streamlineConsistent;
	active = usingUserDir ? user : fallback;

	const auto findActive = [&](FileRole a_role) {
		for (const auto& file : active.files)
			if (file.role == a_role)
				return file.found;
		return false;
	};
	if (!findActive(FileRole::kStreamlineFrameGen))
		issues |= kIssueFrameGenPluginMissing;
	if (!findActive(FileRole::kNgxFrameGeneration))
		issues |= kIssueFrameGenProviderMissing;
	if (!ExtendedMfgAvailable())
		issues |= kIssueNoExtendedMfg;

	scanned = true;
}

bool StreamlineRuntime::ExtendedMfgAvailable() const
{
	if (!active.streamlineVersion)
		return false;
	const auto& version = *active.streamlineVersion;
	return version.major() > kExtendedMfgMajor ||
	       (version.major() == kExtendedMfgMajor && version.minor() >= kExtendedMfgMinor);
}

void StreamlineRuntime::Log() const
{
	logger::info("[StreamlineRuntime] Active Streamline folder: {} ({})", Narrow(active.dir),
		usingUserDir ? "user-provided" : "Community Shaders default");
	if (issues & (kIssueUserDirIncomplete | kIssueUserDirMixedVersions)) {
		logger::warn("[StreamlineRuntime] {} exists but is not used: {}{}", Narrow(user.dir),
			(issues & kIssueUserDirIncomplete) ? "incomplete Streamline set " : "",
			(issues & kIssueUserDirMixedVersions) ? "sl.*.dll from different Streamline releases" : "");
	}
	for (const auto& file : active.files) {
		if (file.found)
			logger::info("[StreamlineRuntime]   {} {}", file.name, file.version ? file.version->string(".") : "unknown version");
		else
			logger::info("[StreamlineRuntime]   {} missing", file.name);
	}
	logger::info("[StreamlineRuntime] DLSS Frame Generation files: {}; Dynamic MFG / 6x capable Streamline: {}",
		FrameGenerationFilesAvailable() ? "present" : "missing",
		ExtendedMfgAvailable() ? "yes" : "no");
}
