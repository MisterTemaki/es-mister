#pragma once
#ifdef MISTER

#include <string>

class Window;

// Menu > Updates & downloads > Update Mistercera FE: the latest release on GitHub against this one, and on
// yes, its ZIP downloaded, checked and installed over this frontend (mistercera-update.sh), which then
// starts again (QuitMode::RESTART: es-mister.sh starts it afresh once the MiSTer menu has loaded).
namespace MisterUpdate
{
	void check(Window* window);
}

#endif
