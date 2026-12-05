10 print chr$(147);"hello from basic 65!"
20 print:print "this is a mega65 program on the demo disk."
30 print:print "press a key to go back to the menu."
40 getkey a$
50 rem jmp ($fffc): the kernal's reset, which boots autoboot.c65 again
60 poke $1fb0,108:poke $1fb1,252:poke $1fb2,255:sys $1fb0
