// Bot Warfare's start for mw3nx. PlutoniumIW5 loads scripts/mp/*.gsc and the current map's scripts/mp/<map>/*.gsc
// by itself; on the console every gametype script calls this from its main() (tools/mw3/gsc/patch_gametype.py).

init()
{
	if ( isdefined( level.mw3nx_bots_started ) )
		return;

	level.mw3nx_bots_started = true;
	scripts\mp\bots_adapter_mw3nx::init();
	load_map_waypoints();
	scripts\mp\bots::init();
	scripts\mp\bots_chat::init();
	scripts\mp\bots_menu::init();
}

// The waypoints of the disc's 16 maps (Bot Warfare's scripts/mp/<map>/wps_*.gsc set level.waypoints).
load_map_waypoints()
{
	switch ( getdvar( "mapname" ) )
	{
		case "mp_alpha": scripts\mp\mp_alpha\wps_lockdown::main(); break;
		case "mp_bootleg": scripts\mp\mp_bootleg\wps_bootleg::main(); break;
		case "mp_bravo": scripts\mp\mp_bravo\wps_mission::main(); break;
		case "mp_carbon": scripts\mp\mp_carbon\wps_carbon::main(); break;
		case "mp_dome": scripts\mp\mp_dome\wps_dome::main(); break;
		case "mp_exchange": scripts\mp\mp_exchange\wps_downturn::main(); break;
		case "mp_hardhat": scripts\mp\mp_hardhat\wps_hardhat::main(); break;
		case "mp_interchange": scripts\mp\mp_interchange\wps_interchange::main(); break;
		case "mp_lambeth": scripts\mp\mp_lambeth\wps_fallen::main(); break;
		case "mp_mogadishu": scripts\mp\mp_mogadishu\wps_bakaara::main(); break;
		case "mp_paris": scripts\mp\mp_paris\wps_resistance::main(); break;
		case "mp_plaza2": scripts\mp\mp_plaza2\wps_arkaden::main(); break;
		case "mp_radar": scripts\mp\mp_radar\wps_outpost::main(); break;
		case "mp_seatown": scripts\mp\mp_seatown\wps_seatown::main(); break;
		case "mp_underground": scripts\mp\mp_underground\wps_underground::main(); break;
		case "mp_village": scripts\mp\mp_village\wps_village::main(); break;
	}
}
