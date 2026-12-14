10 rem Kana - write Japanese in romaji as kana, or kana as romaji.
20 rem
30 rem   kana [-k] [-r] [file...]
40 rem
50 rem Reads the files in turn, or standard input if there are none or a
60 rem file is "-", and writes each line in hiragana, or in katakana with
70 rem -k. With -r it goes the other way: hiragana and katakana become
80 rem romaji. "." and "," are 。 and 、, and other characters are kept as
85 rem they are.
90 rem
100 rem   echo "konnichiwa" | ./kana            gives こんにちは
110 rem   echo "kōhī" | ./kana -k               gives コーヒー
120 rem   echo "さようなら" | ./kana -r           gives sayounara
130 rem
140 rem The romaji are Hepburn, as "shi", "tsu" and "fu", but "si", "tu",
150 rem "hu" and the like are also read, and "di" and "du" are ぢ and づ.
155 rem They are written as they sound, so "wa" is わ, also where Japanese
157 rem writes the particle は.
160 rem What makes it more than a table:
170 rem
180 rem - A syllable is 1 to 4 letters, so the longest that matches is
190 rem   taken: "kyo" before "ky" before "k".
200 rem - A doubled consonant, as in "kitte" and "matcha", is a small っ.
210 rem - "n" is ん, except before a vowel or "y", where it starts a
220 rem   syllable: "kani" is かに, but "kan'i" is かんい. "nn" is ん too.
230 rem - ō, ā and the like, or ô, are long: おう, ああ in hiragana and ー in
240 rem   katakana. A "-" after a syllable is ー.
250 rem - The y syllables, as "kya" and "sha", are made from the i column,
260 rem   き and し, with a small ゃ, ゅ or ょ, and not written out.
270 rem
280 rem With -r, the same tables give the romaji, written the way that the
290 rem other direction reads them back, so kana to romaji and back gives
300 rem the same kana again, in hiragana, or with -k in katakana. ー is a
305 rem macron after katakana, as in kōhī, and "-" after hiragana.
310 rem
320 rem An example of Unicode far beyond Latin-1: CHR$ and ASC take every
330 rem code point, here hiragana at 12353 to 12438 (U+3041 to U+3096) and
340 rem katakana 96 higher.
350 :
1000 rem ----- Options and input -----
1010 MO=0:KA=0:NF=0:OE=0:CR$=chr$(13)
1015 dim R$(200),HI$(200),KT$(200),F%(25),G%(25),V$(100),PK$(60),PR$(60)
1020 gosub 8000:open 15,8,15
1030 if AR%=0 then 1090
1035 for A=1 to AR%:A$=AR$(A)
1040 if OE=0 and A$="--" then OE=1:goto 1080
1050 if OE=0 and len(A$)>1 and left$(A$,1)="-" then gosub 5000:goto 1080
1060 NF=NF+1:if A$="-" then gosub 6100:goto 1080
1070 gosub 6000
1080 next
1090 if NF=0 then gosub 6100
1100 close 15:end
1110 :
3000 rem ----- Write the line L$ the other way -----
3010 if MO then gosub 4000:print O$:return
3020 gosub 3100:print O$:return
3030 :
3100 rem ----- Romaji to kana: W$ is L$ in lower case, with ō and the like
3105 rem as o, and Z$ has "~" where a vowel is long. All three have the
3110 rem same length, so IX is the same place in each.
3115 W$="":Z$=""
3120 for I=1 to len(L$):C$=mid$(L$,I,1):C=asc(C$):LG$=" "
3125 if C>=65 and C<=90 then C$=chr$(C+32)
3130 if C>127 then for J=1 to 20:if C$=mid$(LV$,J,1) then C$=mid$("aiueo",J-5*int((J-1)/5),1):LG$="~"
3135 if C>127 then next
3140 W$=W$+C$:Z$=Z$+LG$:next
3145 :
3150 O$="":IX=1:LN=len(W$):PV$=""
3155 if IX>LN then return
3160 C$=mid$(W$,IX,1):C2$=mid$(W$,IX+1,1)
3165 if C$="-" and PV$<>"" then O$=O$+chr$(12540):IX=IX+1:goto 3155
3168 if C$="." then O$=O$+chr$(12290):PV$="":IX=IX+1:goto 3155
3169 if C$="," then O$=O$+chr$(12289):PV$="":IX=IX+1:goto 3155
3170 if C$<"a" or C$>"z" then 3250
3175 if C$="n" then gosub 3400:if NN then 3155
3180 IS=0:if C$="a" or C$="i" or C$="u" or C$="e" or C$="o" or C$="n" then IS=1
3185 if IS=0 and C2$=C$ then O$=O$+SK$:IX=IX+1:goto 3155
3190 if C$="t" and C2$="c" then if mid$(W$,IX+2,1)="h" then O$=O$+SK$:IX=IX+1:goto 3155
3195 :
3200 rem The longest syllable from IX that is in the table, from 4 letters
3205 rem down to 1, among those with the same first letter, F%() to G%()
3210 LI=asc(C$)-97:if G%(LI)<F%(LI) then 3250
3215 LL=4
3220 S$=mid$(W$,IX,LL):J=F%(LI):if len(S$)<LL then 3235
3225 if R$(J)=S$ then 3240
3230 J=J+1:if J<=G%(LI) then 3225
3235 LL=LL-1:if LL>0 then 3220
3237 goto 3250
3240 KS$=HI$(J):if KA then KS$=KT$(J)
3242 O$=O$+KS$:PV$=right$(R$(J),1):IX=IX+LL
3244 if mid$(Z$,IX-1,1)="~" then gosub 3500
3246 goto 3155
3250 O$=O$+mid$(L$,IX,1):PV$="":IX=IX+1:goto 3155
3260 :
3400 rem ----- "n" at IX: NN=1 if it is ん, which is then written -----
3410 NN=0:C=C2$="y":if C2$="a" or C2$="i" or C2$="u" or C2$="e" or C2$="o" or C then return
3420 NN=1:O$=O$+NS$:PV$="":IX=IX+1
3430 if C2$="'" then IX=IX+1:return
3440 if C2$<>"n" then return
3450 C3$=mid$(W$,IX+1,1):C=C3$="y"
3460 if C3$="a" or C3$="i" or C3$="u" or C3$="e" or C3$="o" or C then return
3470 IX=IX+1:return
3480 :
3500 rem ----- A long vowel after PV$: ー, or the vowel again (o: う) -----
3510 if KA then O$=O$+chr$(12540):return
3520 for J=1 to 5:if PV$=mid$("aiueo",J,1) then O$=O$+mid$("あいうえう",J,1)
3530 next:return
3540 :
4000 rem ----- Kana to romaji: katakana is taken as hiragana. DB is 1 after
4005 rem a small っ, which doubles the next consonant, NA is 1 after ん,
4010 rem which gets "'" if a vowel or "y" follows, and KK is 1 after
4012 rem katakana, where ー is a macron, as ō; after hiragana it is "-".
4015 O$="":IX=1:LN=len(L$):DB=0:NA=0:KK=0:PV$=""
4020 if IX>LN then gosub 4500:return
4025 C=asc(mid$(L$,IX,1)):if C>=12449 and C<=12534 then C=C-96:KK=1:goto 4030
4027 if C>=12353 and C<=12438 then KK=0
4030 if C=12540 then gosub 4400:IX=IX+1:goto 4020
4035 if C=12387 then gosub 4500:DB=1:IX=IX+1:goto 4020
4040 if C=12435 then gosub 4500:O$=O$+"n":NA=1:PV$="":IX=IX+1:goto 4020
4042 if C=12290 then gosub 4500:NA=0:O$=O$+".":PV$="":IX=IX+1:goto 4020
4043 if C=12289 then gosub 4500:NA=0:O$=O$+",":PV$="":IX=IX+1:goto 4020
4045 if C<12353 or C>12438 then 4090
4050 C2=0:if IX<LN then C2=asc(mid$(L$,IX+1,1))
4055 if C2>=12449 and C2<=12534 then C2=C2-96
4060 RM$="":P2$=chr$(C)+chr$(C2):if NC=0 then 4075
4065 J=0
4070 if PK$(J)=P2$ then RM$=PR$(J):IX=IX+2:goto 4085
4072 J=J+1:if J<NC then 4070
4075 RM$=V$(C-12352):if RM$="" then 4090
4080 IX=IX+1
4085 gosub 4600:PV$=right$(RM$,1):goto 4020
4090 gosub 4500:NA=0:O$=O$+mid$(L$,IX,1):PV$="":IX=IX+1:goto 4020
4095 :
4400 rem ----- ー: after katakana the vowel PV$ with a macron, as ō -----
4410 gosub 4500:NA=0:LM$="-":if KK=0 then 4440
4420 for J=1 to 5:if PV$=mid$("aiueo",J,1) then LM$=mid$(LV$,J,1)
4430 next:if LM$<>"-" then O$=left$(O$,len(O$)-1)
4440 O$=O$+LM$:PV$="":return
4450 :
4500 rem ----- A small っ with nothing to double is "xtsu" -----
4510 if DB then O$=O$+"xtsu":DB=0
4520 return
4530 :
4600 rem ----- Write the romaji RM$, after "'" or a doubled consonant -----
4610 F$=left$(RM$,1):C=F$="y"
4620 IS=0:if F$="a" or F$="i" or F$="u" or F$="e" or F$="o" then IS=1
4630 if NA and (IS or C) then O$=O$+"'"
4640 NA=0:if DB=0 then 4680
4650 DB=0:if IS or F$="n" then O$=O$+"xtsu":goto 4680
4660 if left$(RM$,2)="ch" then F$="t"
4670 O$=O$+F$
4680 O$=O$+RM$:return
4690 :
5000 rem ----- Options in A$, such as -kr -----
5010 for J=2 to len(A$):Q$=mid$(A$,J,1)
5020 if Q$="K" or Q$="k" then KA=1:SK$=chr$(12483):NS$=chr$(12531):goto 5050
5030 if Q$="R" or Q$="r" then MO=1:goto 5050
5040 print "kana: unknown option -";Q$:print "usage: kana [-k] [-r] [file...]":end
5050 next:return
5060 :
6000 rem ----- Read the file A$, as sort.bas does -----
6010 SL=0:for J=1 to len(A$):Q$=mid$(A$,J,1):if Q$="/" or Q$="\" then SL=1
6020 next:F$=A$:if SL=0 then F$="./"+A$
6030 open 2,8,2,F$:input#15,EN,EM$
6040 if EN then print "kana: ";A$;": ";EM$:close 2:close 15:end
6050 F=2:gosub 6200:close 2:return
6100 rem ----- Read standard input -----
6110 open 1,0:F=1:gosub 6200:close 1:return
6200 rem ----- Read file F to its end, writing each line the other way -----
6210 L$="":PL=0
6220 get#F,K$:S=ST
6230 if K$=CR$ then gosub 3000:L$="":PL=0:goto 6250
6240 if K$<>"" then L$=L$+K$:PL=1
6250 if (S and 64)=0 then 6220
6260 if PL then gosub 3000
6270 return
6280 :
8000 rem ----- Tables -----
8010 rem The kana of each romaji syllable, from the DATA below: the first
8015 rem romaji of a kana is the one written by -r, so variants such as
8020 rem "si" come last. Then the y syllables, made from the i column, and
8025 rem "fa" to "fo" from ふ, are added, and V$() and PK$()/PR$() are the
8030 rem ways back. Last, R$() is sorted, and F%(L) to G%(L) are those
8035 rem that begin with the letter L, 0 for "a".
8045 LV$="āīūēōĀĪŪĒŌâîûêôÂÎÛÊÔ":SK$=chr$(12387):NS$=chr$(12435):NT=0:NC=0
8050 read A$:if A$="*" then 8070
8055 read B$:R$(NT)=A$:HI$(NT)=B$:NT=NT+1:goto 8050
8060 :
8070 NB=NT:for I=0 to NB-1:A$=R$(I):B$=HI$(I)
8075 if right$(A$,1)<>"i" or len(A$)<2 or left$(A$,1)="x" then 8095
8080 SM$=left$(A$,len(A$)-1):if A$<>"shi" and A$<>"chi" and A$<>"ji" then SM$=SM$+"y"
8085 for J=1 to 3:R$(NT)=SM$+mid$("auo",J,1):HI$(NT)=B$+mid$("ゃゅょ",J,1):NT=NT+1:next
8095 if A$="fu" then for J=1 to 4:R$(NT)="f"+mid$("aieo",J,1):HI$(NT)=B$+mid$("ぁぃぇぉ",J,1):NT=NT+1:next
8100 next
8105 :
8110 for I=0 to NT-1:B$=HI$(I)
8115 if len(B$)=1 then if V$(asc(B$)-12352)="" then V$(asc(B$)-12352)=R$(I)
8120 if len(B$)<>2 then 8150
8125 J=0:if NC=0 then 8140
8130 if PK$(J)=B$ then 8150
8135 J=J+1:if J<NC then 8130
8140 PK$(NC)=B$:PR$(NC)=R$(I):NC=NC+1
8150 next
8155 :
8160 for I=1 to NT-1:A$=R$(I):B$=HI$(I):J=I-1
8165 if J>=0 then if R$(J)>A$ then R$(J+1)=R$(J):HI$(J+1)=HI$(J):J=J-1:goto 8165
8170 R$(J+1)=A$:HI$(J+1)=B$:next
8175 :
8180 for L=0 to 25:F%(L)=0:G%(L)=-1:next
8185 for I=0 to NT-1:L=asc(R$(I))-97:if G%(L)<F%(L) then F%(L)=I
8190 G%(L)=I:next
8195 :
8200 rem Katakana is hiragana 96 higher, but ー
8205 for I=0 to NT-1:B$=HI$(I):C$=""
8210 for J=1 to len(B$):C=asc(mid$(B$,J,1)):if C>=12353 and C<=12438 then C=C+96
8215 C$=C$+chr$(C):next:KT$(I)=C$:next
8220 return
8230 :
9000 rem ----- Romaji and kana: the first of a kana is the one -r writes -----
9010 data "a","あ","i","い","u","う","e","え","o","お"
9020 data "ka","か","ki","き","ku","く","ke","け","ko","こ"
9030 data "sa","さ","shi","し","su","す","se","せ","so","そ"
9040 data "ta","た","chi","ち","tsu","つ","te","て","to","と"
9050 data "na","な","ni","に","nu","ぬ","ne","ね","no","の"
9060 data "ha","は","hi","ひ","fu","ふ","he","へ","ho","ほ"
9070 data "ma","ま","mi","み","mu","む","me","め","mo","も"
9080 data "ya","や","yu","ゆ","yo","よ"
9090 data "ra","ら","ri","り","ru","る","re","れ","ro","ろ"
9100 data "wa","わ","wo","を"
9110 data "ga","が","gi","ぎ","gu","ぐ","ge","げ","go","ご"
9120 data "za","ざ","ji","じ","zu","ず","ze","ぜ","zo","ぞ"
9130 data "da","だ","di","ぢ","du","づ","de","で","do","ど"
9140 data "ba","ば","bi","び","bu","ぶ","be","べ","bo","ぼ"
9150 data "pa","ぱ","pi","ぴ","pu","ぷ","pe","ぺ","po","ぽ"
9160 data "vu","ゔ"
9170 rem Small kana, as typed on a Japanese keyboard
9180 data "xa","ぁ","xi","ぃ","xu","ぅ","xe","ぇ","xo","ぉ"
9190 data "xya","ゃ","xyu","ゅ","xyo","ょ","xtsu","っ","xwa","ゎ"
9200 rem Other spellings, read but not written
9210 data "si","し","ti","ち","tu","つ","hu","ふ","zi","じ","xtu","っ"
9220 data "*"
