.PHONY: test inventory replay diagnostic smoke mednafen
ROMS ?= $(HOME)/Downloads/kc32x
test:
	python3 -m unittest discover -s tests -v
inventory:
	python3 tools/catalog.py "$(ROMS)"
replay: inventory
	sh tools/replay.sh ju eu
diagnostic:
	sh tools/saturn.sh
smoke: test
	sh tools/saturn.sh test
mednafen: diagnostic
	python3 tools/mednafen.py
