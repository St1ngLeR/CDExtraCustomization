#include <atomic>

#include "injector/injector.hpp"

#include "cdmain.h"

#include "XGlobal.h"

#include "XCustom/XNumPlate.h"
#include "XCustom/XTuneGroups.h"
#include "XCustom/XPushTex.h"
#include "XCustom/XWheels.h"
#include "XCustom/XDynParts.h"
#include "XCustom/XCarinfo.h"
#include "XCustom/XEntitiesList.h"
#include "XCustom/XFlipFlop.h"


namespace
{
	std::atomic<bool> g_running{ true };
}

void Init()
{

	injector::WriteMemory<int>(0x536386, 0x9D0, true);
	injector::WriteMemory<int>(0x537BB0, 0x9D0, true);

	WriteString<uint32_t>(0x6C94D6, gui_garage2.c_str(), true);
	WriteString<uint32_t>(0x6C94E2, gui_garage2.c_str(), true);
	WriteString<uint32_t>(0x6D6956, gui_garage2.c_str(), true);
	WriteString<uint32_t>(0x6D6A7E, gui_garage2.c_str(), true);
	WriteString<uint32_t>(0x6DDD1F, gui_garage2.c_str(), true);
	WriteString<uint32_t>(0x6DDD34, gui_garage2.c_str(), true);
	WriteString<uint32_t>(0x6DE653, gui_garage2.c_str(), true);
	WriteString<uint32_t>(0x6DE739, gui_garage2.c_str(), true);

	page_name.reserve(128);
	numplate_filename.reserve(128);

	NitroColor_InstallHooks();

	XTuneGroups_InstallDataHooks();

	XFlipFlop();
	XWheels();
	XCarinfo();
	XEntriesList();
	XNumPlate();

	while (g_running.load(std::memory_order_relaxed))
	{
		XDynParts();
	}
}