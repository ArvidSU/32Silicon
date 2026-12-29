property turns : 0

on jot(what)
	do shell script "echo " & quoted form of what & " >> \"$TMPDIR/applet.txt\""
end jot

on run
	jot("run")
end run

on idle
	set turns to turns + 1
	jot("idle " & turns)
	if turns = 2 then quit
	return 1
end idle

on quit
	jot("quit")
	continue quit
end quit
