all: foobar.d64 big.d64

clean:
	rm -f *.seq *.prg foobar.d64 big.d64

foobar.d64: poetry.prg makefile.seq
	c1541 -format "foobar,ab" d64 $@ -write poetry.prg poetry -write makefile.seq "makefile,s"

DIGITS := 0 1 2 3 4 5 6 7 8 9
NUMS   := $(foreach a,0 1,$(foreach b,$(DIGITS),$(foreach c,$(DIGITS),$a$b$c)))

big.d64: poetry.prg
	c1541 -format "big,ab" d64 $@ $(foreach i,$(wordlist 1,150,$(NUMS)),-write poetry.prg p$i)

makefile.seq: Makefile
	petcat -text -w2 -o makefile.seq -- Makefile

poetry.prg: poetry.bas
	petcat -o poetry.prg -- poetry.bas
