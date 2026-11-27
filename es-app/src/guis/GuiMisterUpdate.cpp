#ifdef MISTER

#include "guis/GuiMisterUpdate.h"

#include "MisterRelease.h"

#include "ApiSystem.h"
#include "LocaleES.h"
#include "Log.h"
#include "Window.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "utils/FileSystemUtil.h"
#include "utils/Platform.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <sys/wait.h>
#include <vector>

namespace MisterUpdate
{
	namespace
	{
		using MisterRelease::Release;

		// mistercera-update.sh, beside es-mister.sh (empty when not there)
		std::string installerPath()
		{
			std::string dir = getenv("ES_MISTER_DIR") ? getenv("ES_MISTER_DIR") : "";
			if (dir.empty() && getenv("ES_MISTER_HELPER"))
				dir = Utils::FileSystem::getParent(getenv("ES_MISTER_HELPER"));
			const std::string script = dir + "/mistercera-update.sh";
			return !dir.empty() && Utils::FileSystem::exists(script) ? script : "";
		}

		// GitHub's answer for the latest release, as mistercera-update.sh gets it (curl with HTTPS checked
		// against the MiSTer's certificates; ES's own requests do not check them)
		Release fetchLatest()
		{
			Release release;
			const std::string script = installerPath();
			FILE* pipe = script.empty() ? nullptr : popen(("bash " + Utils::FileSystem::getEscapedPath(script) + " latest").c_str(), "r");
			if (pipe == nullptr)
			{
				release.error = "mistercera-update.sh";
				return release;
			}
			std::string json;
			char buffer[4096];
			size_t got;
			while ((got = fread(buffer, 1, sizeof(buffer), pipe)) > 0 && json.size() < 4 * 1024 * 1024)
				json.append(buffer, got);
			const int status = pclose(pipe);
			if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
			{
				release.error = _("GITHUB COULD NOT BE REACHED") + " (logs/update.log)";
				return release;
			}
			release = MisterRelease::parse(json);
			LOG(LogInfo) << "MisterUpdate: latest " << release.version << " " << release.url << " " << release.bytes << " " << release.sha256;
			return release;
		}

		// mistercera-update.sh, beside es-mister.sh: its steps shown as it goes; its exit code
		int runInstaller(IGuiLoadingHandler* loading, const Release& release)
		{
			const std::string script = installerPath();
			if (script.empty())
				return 2;

			const std::string command = "bash " + Utils::FileSystem::getEscapedPath(script) + " '" + release.url + "' " +
				release.sha256 + " " + std::to_string(release.bytes);
			FILE* pipe = popen(command.c_str(), "r");
			if (pipe == nullptr)
				return 2;
			char line[256];
			while (fgets(line, sizeof(line), pipe) != nullptr)
			{
				const std::string text = Utils::String::trim(line);
				if (Utils::String::startsWith(text, "PROGRESS ") && release.bytes > 0)
				{
					const long long got = atoll(text.c_str() + 9);
					const int percent = (int)std::min(100LL, got * 100 / release.bytes);
					loading->setText(_("DOWNLOADING") + " " + release.version + "... " + std::to_string(percent) + "%");
				}
				else if (text == "STEP INSTALLING")
					loading->setText(_("INSTALLING") + " " + release.version + "... 0%");
				else if (Utils::String::startsWith(text, "INSTALL "))
				{
					const int percent = std::max(0, std::min(100, atoi(text.c_str() + 8)));
					loading->setText(_("INSTALLING") + " " + release.version + "... " + std::to_string(percent) + "%");
				}
			}
			const int status = pclose(pipe);
			return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
		}

		void install(Window* window, const Release& release)
		{
			window->pushGui(new GuiLoading<int>(window, _("DOWNLOADING") + " " + release.version + "...",
				[release](IGuiLoadingHandler* loading) { return runInstaller(loading, release); },
				[window, release](int code)
				{
					if (code == 0)
					{
						window->pushGui(new GuiMsgBox(window,
							Utils::String::format(_("MISTERCERA FE %s IS INSTALLED. IT STARTS AGAIN NOW.").c_str(), release.version.c_str()),
							_("OK"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::RESTART); }, GuiMsgBoxIcon::ICON_INFORMATION));
						return;
					}
					std::string why;
					switch (code)
					{
					case 3: why = _("NOT ENOUGH ROOM ON THE SD CARD. NOTHING WAS CHANGED."); break;
					case 4: why = _("THE DOWNLOAD FAILED. NOTHING WAS CHANGED."); break;
					case 5: why = _("THE DOWNLOADED FILE IS NOT THE RELEASE'S. NOTHING WAS CHANGED."); break;
					case 6: why = _("THE DOWNLOADED FILE COULD NOT BE READ. NOTHING WAS CHANGED."); break;
					case 7: why = _("NOT EVERY FILE COULD BE REPLACED: EXTRACT THE RELEASE'S ZIP AT THE ROOT OF THE SD CARD."); break;
					default: why = _("THE UPDATE COULD NOT START. NOTHING WAS CHANGED."); break;
					}
					window->pushGui(new GuiMsgBox(window, _("THE UPDATE FAILED") + ":\r\n" + why + "\r\n(logs/update.log)",
						_("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
				}));
		}
	}

	void check(Window* window)
	{
		window->pushGui(new GuiLoading<Release>(window, _("CHECKING FOR UPDATES") + "...",
			[](IGuiLoadingHandler*) { return fetchLatest(); },
			[window](Release release)
			{
				const std::string current = ApiSystem::getInstance()->getVersion();
				if (!release.error.empty())
				{
					window->pushGui(new GuiMsgBox(window, _("COULD NOT CHECK FOR UPDATES") + ":\r\n" + release.error,
						_("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
					return;
				}
				if (MisterRelease::compareVersions(release.version, current) <= 0)
				{
					window->pushGui(new GuiMsgBox(window,
						Utils::String::format(_("MISTERCERA FE %s IS THE LATEST VERSION.").c_str(), current.c_str()),
						_("OK"), nullptr, GuiMsgBoxIcon::ICON_INFORMATION));
					return;
				}
				if (!MisterRelease::isPlainUrl(release.url) || !MisterRelease::isHex64(release.sha256) || release.bytes <= 0)
				{
					window->pushGui(new GuiMsgBox(window,
						Utils::String::format(_("MISTERCERA FE %s IS AVAILABLE, BUT ITS FILE COULD NOT BE FOUND OR CHECKED: DOWNLOAD IT FROM THE PROJECT'S RELEASES ON GITHUB.").c_str(), release.version.c_str()),
						_("OK"), nullptr, GuiMsgBoxIcon::ICON_WARNING));
					return;
				}
				const std::string megabytes = std::to_string((release.bytes + 512 * 1024) / (1024 * 1024));
				window->pushGui(new GuiMsgBox(window,
					Utils::String::format(_("MISTERCERA FE %s IS AVAILABLE (YOU HAVE %s). DOWNLOAD AND INSTALL IT NOW (%s MB)? MISTERCERA FE STARTS AGAIN AFTERWARDS.").c_str(),
						release.version.c_str(), current.c_str(), megabytes.c_str()),
					_("YES"), [window, release] { install(window, release); },
					_("NO"), nullptr, GuiMsgBoxIcon::ICON_QUESTION));
			}));
	}
}

#endif
