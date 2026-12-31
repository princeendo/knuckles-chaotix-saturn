.PHONY: test contents inventory replay diagnostic smoke mednafen captures slice audio bench scene song music stage crosscheck tours
ROMS ?= $(HOME)/Downloads/kc32x
test:
	python3 -m unittest discover -s tests -v
contents: inventory
	python3 tools/contents.py local/ju.32x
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
captures: replay
	python3 tools/tables.py ju build/tables-ju.bin
	DUMP=1470,2520 MID=1 sh tools/trace.sh ju tests/route.txt m-route
	DUMP=7200,7900 MID=1 POKE="7300:b7f7=10" sh tools/trace.sh ju tests/demo.txt m-swap 7900
	MODE=8f6f6c MID=1 DUMP=900,3000 POKE="1160:e05c=10" sh tools/trace.sh ju tests/duo.txt m-duo 3000
	DUMP=1470,7600 MID=1 sh tools/trace.sh ju tests/encounter.txt m-encounter 7600
	for route in moves climb wall; do DUMP=1470,3000 MID=1 sh tools/trace.sh ju tests/$$route.txt m-$$route 3000; done
	MODE=885850 COUNT=6004654 sh tools/trace.sh ju tests/special.txt m-special 2400
tours: replay
	python3 tools/tours.py
slice:
	python3 tools/slice.py
audio:
	python3 tools/audio.py
bench:
	python3 tools/bench.py
scene: replay
	SCENE=2000 sh tools/trace.sh ju tests/route.txt s-route-2000
	SCENE=3300 sh tools/trace.sh ju tests/encounter.txt s-encounter-3300 7600
	SCENE=7000 sh tools/trace.sh ju tests/encounter.txt s-encounter-7000 7600
	SCENE=3200 sh tools/trace.sh ju tests/demo.txt s-demo-3200 7900
	SCENE=7200 sh tools/trace.sh ju tests/demo.txt s-demo-7200 7900
	python3 tools/scene.py
song: music
	uv run --no-project --with numpy python tools/bank.py --effects
	uv run --no-project --with numpy python tools/bank.py
stage:
	uv run --no-project --with numpy python tools/stage.py
play:
	cc -O2 -Itools -w build/objects.c tools/m68c_check.c -o build/m68c_check
	uv run --no-project --with numpy python tools/play.py
crosscheck:
	uv run --no-project --with numpy python tools/stage.py --host
	python3 tools/mame.py
music: replay
	python3 tools/music.py
	python3 tools/music.py effects
