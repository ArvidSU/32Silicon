on jot(what)
	do shell script "echo " & quoted form of what & " >> \"$TMPDIR/applet.txt\""
end jot

on run
	set mine to POSIX path of (path to me)
	jot("run from " & (do shell script "basename " & quoted form of mine))
	jot("two and three make " & (2 + 3))
end run

on quit
	jot("quit")
	continue quit
end quit
