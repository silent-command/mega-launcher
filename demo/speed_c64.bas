10 print chr$(147);"c64 speed test"
20 t=ti:for i=1 to 2000:next:d=ti-t
30 print:print "2000 empty loops took";d;"jiffies."
40 print "a c64 at 1 mhz takes about 120."
50 print:print "press a key to go back to the menu."
60 get a$:if a$="" then 60
70 rem jmp ($fffc), the reset, in c64 and mega65 mode alike
80 poke 8112,108:poke 8113,252:poke 8114,255:sys 8112
