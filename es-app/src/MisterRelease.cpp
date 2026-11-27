#ifdef MISTER

#include "MisterRelease.h"

#include "utils/StringUtil.h"

#include <rapidjson/document.h>

#include <cctype>
#include <cstring>

namespace MisterRelease
{
	namespace
	{
		const char* const ZIP_PREFIX = "Mistercera_FE-";

		// 0.10 beta 7 -> {0, 10, 0, 1, 7}: major, minor, patch, stage (alpha 0, beta 1, rc 2, a final release 3), its
		// number. Tags as well (v0.10-beta7).
		std::vector<long> partsOf(const std::string& version)
		{
			const std::string s = Utils::String::toLower(version);
			std::vector<long> parts;
			size_t i = 0;
			while (i < s.size() && !isdigit((unsigned char)s[i]))
				i++;
			while (i < s.size() && parts.size() < 3 && isdigit((unsigned char)s[i]))
			{
				long n = 0;
				while (i < s.size() && isdigit((unsigned char)s[i]))
					n = n * 10 + (s[i++] - '0');
				parts.push_back(n);
				if (i < s.size() && s[i] == '.')
					i++;
				else
					break;
			}
			parts.resize(3, 0);
			long stage = 3, number = 0;
			const char* const stages[] = { "alpha", "beta", "rc" };
			for (int k = 0; k < 3; k++)
			{
				const size_t at = s.find(stages[k], i);
				if (at == std::string::npos)
					continue;
				stage = k;
				size_t j = at + strlen(stages[k]);
				while (j < s.size() && !isdigit((unsigned char)s[j]))
					j++;
				while (j < s.size() && isdigit((unsigned char)s[j]))
					number = number * 10 + (s[j++] - '0');
				break;
			}
			parts.push_back(stage);
			parts.push_back(number);
			return parts;
		}

		// the first 64 hexadecimal digits after the ZIP's name in the release notes ("`NAME.zip`: SHA-256 `...`")
		std::string sha256InNotes(const std::string& notes, const std::string& zip)
		{
			const size_t at = notes.find(zip);
			if (at == std::string::npos)
				return "";
			const std::string after = Utils::String::toLower(notes.substr(at + zip.size(), 400));
			size_t run = 0;
			for (size_t i = 0; i < after.size(); i++)
			{
				if (isxdigit((unsigned char)after[i]))
				{
					if (++run == 64 && (i + 1 == after.size() || !isxdigit((unsigned char)after[i + 1])))
						return after.substr(i - 63, 64);
				}
				else
					run = 0;
			}
			return "";
		}
	}

	int compareVersions(const std::string& a, const std::string& b)
	{
		const std::vector<long> pa = partsOf(a), pb = partsOf(b);
		for (size_t i = 0; i < pa.size(); i++)
			if (pa[i] != pb[i])
				return pa[i] < pb[i] ? -1 : 1;
		return 0;
	}

	std::string displayVersion(const std::string& version)
	{
		const std::vector<long> p = partsOf(version);
		std::string text = std::to_string(p[0]) + "." + std::to_string(p[1]);
		if (p[2] != 0)
			text += "." + std::to_string(p[2]);
		const char* const stages[] = { " alpha ", " beta ", " rc " };
		if (p[3] < 3)
			text += stages[p[3]] + std::to_string(p[4]);
		return text;
	}

	bool isHex64(const std::string& s)
	{
		if (s.size() != 64)
			return false;
		for (char c : s)
			if (!isdigit((unsigned char)c) && (c < 'a' || c > 'f'))
				return false;
		return true;
	}

	bool isPlainUrl(const std::string& url)
	{
		if (!Utils::String::startsWith(url, "https://github.com/MisterTemaki/es-mister/releases/download/") || !Utils::String::endsWith(url, ".zip"))
			return false;
		for (char c : url)
			if (!isalnum((unsigned char)c) && std::string(":/._-%+~").find(c) == std::string::npos)
				return false;
		return true;
	}

	Release parse(const std::string& json)
	{
		Release release;
		rapidjson::Document doc;
		doc.Parse(json.c_str());
		if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("tag_name") || !doc["tag_name"].IsString())
		{
			release.error = "GitHub's answer could not be read";
			return release;
		}
		// a version's tag (v0.10-beta8, 0.11): the others (es-mister-720p-20261116, mister-1080p-20261115) are
		// other builds, never offered
		const std::string tag = doc["tag_name"].GetString();
		size_t i = tag.size() > 0 && (tag[0] == 'v' || tag[0] == 'V') ? 1 : 0;
		size_t digits = 0;
		while (i < tag.size() && isdigit((unsigned char)tag[i]))
			i++, digits++;
		if (digits == 0 || i >= tag.size() || tag[i] != '.' || i + 1 >= tag.size() || !isdigit((unsigned char)tag[i + 1]))
		{
			release.error = "the latest release is not a Mistercera FE version (" + tag + ")";
			return release;
		}
		release.version = displayVersion(tag);
		const std::string notes = doc.HasMember("body") && doc["body"].IsString() ? doc["body"].GetString() : "";

		if (doc.HasMember("assets") && doc["assets"].IsArray())
		{
			for (const auto& asset : doc["assets"].GetArray())
			{
				if (!asset.IsObject() || !asset.HasMember("name") || !asset["name"].IsString())
					continue;
				const std::string name = asset["name"].GetString();
				if (!Utils::String::startsWith(name, ZIP_PREFIX) || !Utils::String::endsWith(name, ".zip"))
					continue;
				if (asset.HasMember("browser_download_url") && asset["browser_download_url"].IsString())
					release.url = asset["browser_download_url"].GetString();
				if (asset.HasMember("size") && asset["size"].IsInt64())
					release.bytes = asset["size"].GetInt64();
				// GitHub's own SHA-256 of the file ("sha256:..."), else the one the notes give
				if (asset.HasMember("digest") && asset["digest"].IsString())
				{
					const std::string digest = asset["digest"].GetString();
					if (Utils::String::startsWith(digest, "sha256:"))
						release.sha256 = Utils::String::toLower(digest.substr(7));
				}
				if (!isHex64(release.sha256))
					release.sha256 = sha256InNotes(notes, name);
				break;
			}
		}
		return release;
	}
}

#endif
