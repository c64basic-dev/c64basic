10 rem Sort - sort lines of text, as the Unix tool sort does.
20 rem
30 rem   sort [-n] [-r] [-u] [file...]
40 rem
50 rem Reads the files in turn, or standard input if there are none or a
60 rem file is "-", and writes all the lines in order to standard output.
70 rem -n sorts by the number at the start of each line, -r in reverse
80 rem order, and -u writes equal lines only once. Options may be joined,
90 rem as -nr, and "--" ends them.
100 rem
110 rem An example of a program as a tool in a pipe: it gets its arguments
120 rem in AR% and AR$(), reads its input to the end, and its output may go
130 rem on to the next tool:
140 rem
150 rem   c64basicc sort.bas
160 rem   ls | ./sort -r
170 rem   ./sort -nu scores.txt > sorted.txt
175 rem   ./sort --stopwatch big.txt > sorted.txt
176 rem
177 rem --stopwatch is for the runtime, not for sort: it writes the time
178 rem used to standard error at the end, so the output is not changed.
180 rem
190 rem The lines are kept in one string, B$, while they are read, as their
200 rem number is not known; then they are split into an array of the right
210 rem size and sorted by heapsort, which takes n*log(n) steps. -n uses
215 rem VAL, so as on a C64 it skips spaces in a number: "1 000" is 1000.
220 :
1000 rem ----- Options and input -----
1010 NU=0:RE=0:UN=0:NF=0:OE=0:B$="":C=0:CR$=chr$(13)
1020 open 15,8,15
1030 if AR%=0 then 1090
1035 for A=1 to AR%:A$=AR$(A)
1040 if OE=0 and A$="--" then OE=1:goto 1080
1050 if OE=0 and len(A$)>1 and left$(A$,1)="-" then gosub 5000:goto 1080
1060 NF=NF+1:if A$="-" then gosub 6100:goto 1080
1070 gosub 6000
1080 next
1090 if NF=0 then gosub 6100
1100 close 15
1110 if C=0 then end
1120 :
2000 rem ----- Split the lines into L$(), and their numbers into K() -----
2010 dim L$(C-1),K(C-1)
2020 rem MID$ only goes forward through B$, which is fast also when B$ holds
2025 rem characters beyond ASCII, as each step starts where the last ended.
2030 N=0:P$="":for I=1 to len(B$):K$=mid$(B$,I,1)
2035 if K$=CR$ then L$(N)=P$:N=N+1:P$="":goto 2040
2037 P$=P$+K$
2040 next:B$=""
2050 if NU then for I=0 to C-1:K(I)=val(L$(I)):next
2060 :
3000 rem ----- Heapsort: build the heap, then take the largest out -----
3010 for R0=int(C/2)-1 to 0 step -1:R=R0:E=C-1:gosub 7000:next
3020 for E0=C-1 to 1 step -1
3030 I=0:J=E0:gosub 7200:R=0:E=E0-1:gosub 7000
3040 next
3050 :
4000 rem ----- Output, leaving out equal lines with -u -----
4010 for I=0 to C-1
4020 if UN=0 or I=0 then 4050
4030 if NU then if K(I)=K(I-1) then 4060
4040 if NU=0 then if L$(I)=L$(I-1) then 4060
4050 print L$(I)
4060 next
4070 end
4080 :
5000 rem ----- Options in A$, such as -nr -----
5010 for J=2 to len(A$):O$=mid$(A$,J,1)
5020 if O$="N" or O$="n" then NU=1:goto 5060
5030 if O$="R" or O$="r" then RE=1:goto 5060
5040 if O$="U" or O$="u" then UN=1:goto 5060
5050 print "sort: unknown option -";O$:print "usage: sort [-n] [-r] [-u] [file...]":end
5060 next:return
5070 :
6000 rem ----- Read the file A$ -----
6010 rem A name without "/" or "\" gets "./" first, so it is always taken as
6020 rem a native path, not as a name on a C64 disk (see filenames.txt).
6030 SL=0:for J=1 to len(A$):O$=mid$(A$,J,1):if O$="/" or O$="\" then SL=1
6040 next:F$=A$:if SL=0 then F$="./"+A$
6070 open 2,8,2,F$:input#15,EN,EM$
6080 if EN then print "sort: ";A$;": ";EM$:close 2:close 15:end
6090 F=2:gosub 6200:close 2:return
6100 rem ----- Read standard input -----
6110 open 1,0:F=1:gosub 6200:close 1:return
6200 rem ----- Read file F to its end, appending its lines to B$ -----
6210 rem ST is 64 at the end: from a file with its last character, from a
6220 rem pipe with the "" after it. A pipe also gives "" when nothing has
6230 rem come yet, with ST 0. A last line without a newline counts too.
6240 P=0
6250 get#F,K$:S=ST
6260 if K$=CR$ then B$=B$+CR$:C=C+1:P=0:goto 6280
6270 if K$<>"" then B$=B$+K$:P=1
6280 if (S and 64)=0 then 6250
6290 if P then B$=B$+CR$:C=C+1
6300 return
6310 :
7000 rem ----- Sift element R down the heap of elements 0 to E -----
7010 CH=R*2+1:if CH>E then return
7020 if CH<E then A=CH:B=CH+1:gosub 7100:if G then CH=CH+1
7030 A=R:B=CH:gosub 7100:if G=0 then return
7040 I=R:J=CH:gosub 7200:R=CH:goto 7010
7100 rem ----- G=1 if element A comes before element B -----
7110 if NU=0 then 7140
7120 if K(A)<K(B) then G=1-RE:return
7130 if K(A)>K(B) then G=RE:return
7140 if L$(A)<L$(B) then G=1-RE:return
7150 if L$(A)>L$(B) then G=RE:return
7160 G=0:return
7200 rem ----- Swap elements I and J -----
7210 T$=L$(I):L$(I)=L$(J):L$(J)=T$:T=K(I):K(I)=K(J):K(J)=T:return
