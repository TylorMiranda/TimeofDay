#pragma once

// The Time of Day menu: a full-screen dial over the game's own Sleep/Wait menu, which still does the waiting.
namespace TOD::Menu
{
	/** @brief Registers the menu and starts watching for the Sleep/Wait menu. Call once data has loaded. */
	void Register();
}
