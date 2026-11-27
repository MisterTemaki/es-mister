#pragma once
#ifdef MISTER

#include <string>
#include <vector>

// Mistercera FE's releases on GitHub, as Menu > Updates & downloads > Update Mistercera FE reads them
// (GuiMisterUpdate): the version, the ZIP's address, size and SHA-256 of the latest one. Without the GUI or the
// network, so that it can be tested (mister/tests/release-test.cpp).
namespace MisterRelease
{
	struct Release
	{
		std::string error;   // empty when the release was read
		std::string version; // "0.10 beta 8"
		std::string url;     // its ZIP's address
		std::string sha256;  // its ZIP's SHA-256 (GitHub's digest of it, or the notes')
		long long bytes = 0;
	};

	// GitHub's answer for a release (api.github.com/repos/OWNER/REPO/releases/latest): its tag as the
	// frontend writes versions, and its ZIP named Mistercera_FE-*.zip
	Release parse(const std::string& json);

	// "0.10 beta 7", "v0.10-beta7", "0.11": <0 older than, 0 the same as, >0 newer than
	int compareVersions(const std::string& a, const std::string& b);

	// as version.info writes it: "v0.10-beta8" -> "0.10 beta 8"
	std::string displayVersion(const std::string& version);

	// 64 hexadecimal digits, lower case
	bool isHex64(const std::string& s);

	// a download address of this project's releases on GitHub with nothing the shell would read (it goes to
	// mistercera-update.sh quoted)
	bool isPlainUrl(const std::string& url);
}

#endif
