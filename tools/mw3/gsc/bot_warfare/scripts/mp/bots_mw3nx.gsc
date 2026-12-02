// Bot Warfare's start for mw3nx. PlutoniumIW5 loads scripts/mp/*.gsc and the current map's scripts/mp/<map>/*.gsc
// by itself; on the console every gametype script calls this from its main() (tools/mw3/gsc/patch_gametype.py).
// No bot chat (bots_chat.gsc): left out to keep the mod inside the script memory it gets.

init()
{
	if ( isdefined( level.mw3nx_bots_started ) )
		return;

	level.mw3nx_bots_started = true;
	scripts\mp\bots_adapter_mw3nx::init();
	load_map_waypoints();
	scripts\mp\bots::init();
	scripts\mp\bots_menu::init();
}

// The current map's waypoints: mw3nx's runtime answers scripts/mp/bots_waypoints with mods/<mod>/waypoints/<map>.gscbin
// (Bot Warfare's scripts/mp/<map>/wps_*.gsc, compiled by tools/mw3/gsc/build_bot_warfare.py), else with
// scripts/mp/bots_waypoints.gscbin below (none: Bot Warfare then plays without them).
load_map_waypoints()
{
	scripts\mp\bots_waypoints::main();
}
