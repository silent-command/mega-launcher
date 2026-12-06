10 print chr$(147);"hello from c64 mode!"
20 print:print "this is a c64 program on the demo disk."
30 print:print "press a key to go back to the menu."
40 get a$:if a$="" then 40
50 rem jmp ($fffc), the reset: in c64 mode it is sys 58552, and it works
55 rem when the program is run from basic 65 too, where that sys crashes
60 poke 8112,108:poke 8113,252:poke 8114,255:sys 8112
