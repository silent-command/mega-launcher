10 print chr$(147);"hello from c64 mode!"
20 print:print "this is a c64 program on the demo disk."
30 print:print "press a key to go back to the menu."
40 get a$:if a$="" then 40
50 rem the reset vector's own entry: the mega65 boots, not c64 basic
60 sys 58552
