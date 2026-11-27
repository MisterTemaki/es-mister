// MisterRelease (Menu > Updates & downloads > Update Mistercera FE): versions compared as the frontend and its tags
// write them, and GitHub's answer for the latest release read: its version, the ZIP's address, size and SHA-256
// (GitHub's digest, else the notes').
#include "TestMain.h"
#include "MisterRelease.h"

TEST(release_versions)
{
	using MisterRelease::compareVersions;
	CHECK_EQ(compareVersions("0.10 beta 7", "v0.10-beta7"), 0);
	CHECK_EQ(compareVersions("v0.10-beta8", "0.10 beta 7"), 1);
	CHECK_EQ(compareVersions("0.10 beta 7", "v0.10-beta8"), -1);
	CHECK_EQ(compareVersions("v0.10-beta10", "0.10 beta 9"), 1);
	CHECK_EQ(compareVersions("v0.10", "0.10 beta 9"), 1);    // the final release after its betas
	CHECK_EQ(compareVersions("v0.11-beta1", "0.10"), 1);
	CHECK_EQ(compareVersions("v0.10-rc1", "0.10 beta 9"), 1);
	CHECK_EQ(compareVersions("v1.0", "0.10 beta 9"), 1);
	CHECK_EQ(compareVersions("v0.10.1", "0.10"), 1);
	CHECK_EQ(MisterRelease::displayVersion("v0.10-beta8"), std::string("0.10 beta 8"));
	CHECK_EQ(MisterRelease::displayVersion("v0.11"), std::string("0.11"));
	CHECK_EQ(MisterRelease::displayVersion("v1.2.3-rc2"), std::string("1.2.3 rc 2"));
}

TEST(release_parse)
{
	const std::string sha = "ca8334fd9bedd4caa895f6e4cbce36f1ac6fa64cd088c2c9511773805420c43d";
	const std::string url = "https://github.com/MisterTemaki/es-mister/releases/download/v0.10-beta8/Mistercera_FE-0.10-beta8.zip";

	// GitHub's digest of the asset
	MisterRelease::Release r = MisterRelease::parse(
		"{\"tag_name\":\"v0.10-beta8\",\"name\":\"Mistercera FE 0.10 beta 8\",\"body\":\"notes\",\"assets\":["
		"{\"name\":\"notes.txt\",\"size\":5,\"browser_download_url\":\"https://github.com/x/y/releases/download/t/notes.txt\"},"
		"{\"name\":\"Mistercera_FE-0.10-beta8.zip\",\"size\":59862155,\"digest\":\"sha256:" + sha + "\",\"browser_download_url\":\"" + url + "\"}]}");
	CHECK_EQ(r.error, std::string(""));
	CHECK_EQ(r.version, std::string("0.10 beta 8"));
	CHECK_EQ(r.url, url);
	CHECK_EQ(r.bytes, 59862155LL);
	CHECK_EQ(r.sha256, sha);
	CHECK(MisterRelease::isPlainUrl(r.url));
	CHECK(MisterRelease::isHex64(r.sha256));

	// no digest: the SHA-256 the notes give after the ZIP's name
	r = MisterRelease::parse(
		"{\"tag_name\":\"v0.10-beta8\",\"body\":\"## Files\\n\\n`Mistercera_FE-0.10-beta8.zip`: SHA-256 `" + sha + "`\\n\\nBuilt from 2175abe07\","
		"\"assets\":[{\"name\":\"Mistercera_FE-0.10-beta8.zip\",\"size\":59862155,\"browser_download_url\":\"" + url + "\"}]}");
	CHECK_EQ(r.sha256, sha);

	// no SHA-256 anywhere, or no ZIP: nothing to install
	r = MisterRelease::parse("{\"tag_name\":\"v0.10-beta8\",\"assets\":[{\"name\":\"Mistercera_FE-0.10-beta8.zip\",\"size\":1,\"browser_download_url\":\"" + url + "\"}]}");
	CHECK(!MisterRelease::isHex64(r.sha256));
	r = MisterRelease::parse("{\"tag_name\":\"v0.10-beta8\",\"assets\":[{\"name\":\"es-mister-1080p-update-final-20261115.zip\",\"size\":1}]}");
	CHECK(r.url.empty());

	// another build's release (not a version's tag): never offered
	CHECK(!MisterRelease::parse("{\"tag_name\":\"mister-1080p-20261115\",\"assets\":[]}").error.empty());
	CHECK(!MisterRelease::parse("{\"tag_name\":\"es-mister-720p-20261116\",\"assets\":[]}").error.empty());

	// not GitHub's answer
	CHECK(!MisterRelease::parse("{\"message\":\"Not Found\"}").error.empty());
	CHECK(!MisterRelease::parse("<html>").error.empty());

	// addresses the shell would read are refused
	CHECK(!MisterRelease::isPlainUrl("https://github.com/a/b/releases/download/t/x'; rm -rf x '.zip"));
	CHECK(!MisterRelease::isPlainUrl("https://example.com/Mistercera_FE-0.10-beta8.zip"));
	CHECK(!MisterRelease::isPlainUrl("https://github.com/someone/else/releases/download/v1/Mistercera_FE-0.10-beta8.zip"));
	CHECK(!MisterRelease::isPlainUrl("https://github.com/a/b/releases/download/t/x$(id).zip"));
	CHECK(!MisterRelease::isHex64("CA8334FD9BEDD4CAA895F6E4CBCE36F1AC6FA64CD088C2C9511773805420C43D"));
}
