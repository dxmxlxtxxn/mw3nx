// Bot Warfare's engine calls for mw3nx (MW3 Xbox 360 TU24), in place of bots_adapter_piw5.gsc.
// A compiled script can only name the game's builtins, so the bot methods go through getviewmodel: mw3nx's runtime
// (mw3mp/src/mw3mp_gsc.cpp, after CoD Xe's IW5 plugin) takes parameter 0 as the method's name. File access is left
// out, as in the PlutoniumIW5 adapter: waypoints come from the scripts under scripts/mp/<map>/.

init()
{
	level.bot_builtins["printconsole"] = ::do_printconsole;
	level.bot_builtins["filewrite"] = ::do_filewrite;
	level.bot_builtins["fileread"] = ::do_fileread;
	level.bot_builtins["fileexists"] = ::do_fileexists;
	level.bot_builtins["botaction"] = ::do_botaction;
	level.bot_builtins["botstop"] = ::do_botstop;
	level.bot_builtins["botmovement"] = ::do_botmovement;
	level.bot_builtins["botmeleeparams"] = ::do_botmeleeparams;
	level.bot_builtins["botremoteangles"] = ::do_botremoteangles;
	level.bot_builtins["botangles"] = ::do_botangles;
}

do_printconsole( s )
{
	println( s );
}

do_filewrite( file, contents, mode )
{
}

do_fileread( file )
{
	return undefined;
}

do_fileexists( file )
{
	return false;
}

do_botaction( action )
{
	self getviewmodel( "botaction", action );
}

do_botstop()
{
	self getviewmodel( "botstop" );
}

do_botmovement( forward, right )
{
	self getviewmodel( "botmovement", forward, right );
}

do_botmeleeparams( entNum, dist )
{
	self getviewmodel( "botmeleeparams", entNum, dist );
}

do_botremoteangles( pitch, yaw )
{
	self getviewmodel( "botremoteangles", pitch, yaw );
}

do_botangles( angles )
{
	self getviewmodel( "botangles", angles[ 0 ], angles[ 1 ], angles[ 2 ] );
}
