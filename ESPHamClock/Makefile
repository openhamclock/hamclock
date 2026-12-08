# Makefile for HamClock on linux or macos
# type "make help" for possible targets

# HamClock can be built for 16 or 32 bit frame buffers. The default is 32 but either size may be
# specified explicitly by setting FB_DEPTH either here or on the command line to 16 or 32.
# FB_DEPTH=16

# HamClock setup can ask for WiFi creds but by default only does so for fb0 systems. Even this may be
# disabled by setting WIFI_NEVER either here or on the command line to 1.
# WIFI_NEVER=1

# always runs these non-file targets
.PHONY: clean clobber help hclibs

# build flags common to all options and architectures
CXXFLAGS = -IArduinoLib -IwsServer/include -Izlib-hc -I. -g -O2 -Wall -pthread -std=c++17
# CXXFLAGS += -Wextra -pedantic -Werror -Wno-attributes -Wno-unknown-pragmas

# add explicit framebuffer depth as _FB_DEPTH if defined
ifdef FB_DEPTH
    CXXFLAGS += -D_FB_DEPTH=$(FB_DEPTH)
endif

# add server alias as _T if defined
ifdef T
    CXXFLAGS += -D_T=$(T)
endif
# add backend server as _B if defined
ifdef B
    CXXFLAGS += -D_B=$(B)
endif

# add software download server as _S if defined
ifdef S
    CXXFLAGS += -D_S=$(S)
endif
# PSKTEST=1 compiles in the set_psktest? web command for exercising the Live Spots failure handling.
# Leave it off for release builds and the command and its hooks do not exist.
ifeq ($(PSKTEST),1)
    CXXFLAGS += -D_PSK_TEST
endif
# handle WiFi configuration
ifeq ($(WIFI_NEVER),1)
    CXXFLAGS += -D_WIFI_NEVER
endif

LDXXFLAGS = -LArduinoLib -LwsServer -Lzlib-hc -g -pthread
LIBS = -lpthread -larduino -lzlib-hc -lws
CXX = g++
PYTHON = python3

# macOS does not have X11 by default; this assumes XQuartz or macports xorg has been installed
ifeq ($(shell uname -s), Darwin)
    CXXFLAGS += -I/opt/X11/include -I/opt/local/include
    LDXXFLAGS += -L/opt/X11/lib -L/opt/local/lib
endif

# check for proper version of gpiod on linux
ifeq ($(shell GF=/usr/include/gpiod.h; if [ -r $$GF ] && grep -q "gpiod_line " $$GF; then echo yes; fi), yes)
    CXXFLAGS += -D_USE_GPIOD
endif

# FreeBSD needs libgpio libexecinfo and local xorg
ifeq ($(shell uname -s), FreeBSD)
    CXXFLAGS += -I/usr/local/include
    LDXXFLAGS += -L/usr/local/lib
    LIBS += -lgpio -lexecinfo -lm
endif

# NetBSD
ifeq ($(shell uname -s), NetBSD)
    CXXFLAGS += -I/usr/pkg/include -I/usr/X11R7/include
    LDXXFLAGS += -L/usr/pkg/lib -R/usr/pkg/lib -L/usr/X11R7/lib -R/usr/X11R7/lib
    LIBS += -lexecinfo -lm
endif

# Linux needs libgpiod
ifeq ($(shell find /usr/lib -name libgpiod.a 2>/dev/null | wc -l), 1)
    LIBS += -lgpiod
endif


# make CXXFLAGS available to sub makes
export CXXFLAGS

# emit .d files so a changed header rebuilds every object that includes it
CPPFLAGS += -MMD -MP


OBJS = \
	BME280.o \
	ESPHamClock.o \
	Germano-Bold-16.o \
	Germano-Bold-30.o \
	Germano-Regular-16.o \
	OTAupdate.o \
	P13.o \
	adif.o \
	adif_parser.o \
	adsbbadge.o  \
	activenets.o \
	balloons.o \
    antenna_lookup.o \
	antennas.o \
	antennas-html.o \
	adif-html.o \
	askmodal.o \
	asknewpos.o \
	astro.o \
	bandactivity.o \
	nextup.o \
	refsworked.o \
	huntedparks.o \
	parks-html.o \
	bands.o \
	blinker.o \
	bmp.o \
	borders.o \
	brightness.o \
	cachefile.o \
	callsign.o \
	clocks.o \
	cities.o \
	color.o \
	configs.o \
	cfg_info.o \
	contests.o \
	cputemp.o \
	debug.o \
	drawextra.o \
	dxcluster.o \
	aprscluster.o \
	dxpeds.o \
	dxpeds_hide.o \
	hamalert.o \
	hamqsl.o \
	hamsat.o \
	hurricane.o \
	marinewarnings.o \
	firewx.o \
	fires.o \
	quakes.o \
	earthmap.o \
	earthsat.o \
	eclipsepane.o \
	emetool.o \
	favicon.o \
	fsfree.o \
	gimbal.o \
	gpsd.o \
	grayline.o \
	kd3tree.o \
	launches.o \
	lightning.o \
	infobox.o \
	iota.o \
	liveweb.o \
	liveweb-html.o \
	magdecl.o \
	maidenhead.o \
	mapmanage.o \
	menu.o \
	meshtastic.o \
	moon_imgs.o \
	moonpane.o \
	motd.o \
	ncdxf.o \
	natzones.o \
	natzones_data.o \
	nmea.o \
	nvram.o \
	continent.o \
	ontheair.o \
	parsespot.o \
	passwd.o \
	planets.o \
	plot.o \
	plotmap.o \
	plotmgmnt.o \
	potasched.o \
	prefixes.o \
	pskreporter.o \
	qrcodegen.o \
	qrmodal.o \
	qrz.o \
	radio.o \
	robinson.o \
	rss.o \
	runner.o \
	santa.o \
	sattool.o \
	satsked.o \
	scrollbar.o \
	scrollstate.o \
	sdo.o \
	selectFont.o \
	setup.o \
	sevenseg.o \
	spacewx.o \
	sphere.o \
	spots.o \
	stopwatch.o \
	string.o \
	tooltip.o \
	touch.o \
	tz.o \
	userguide.o \
	version.o \
	webserver.o \
	wefax.o \
	watchlist.o \
	wifi.o \
	wifimeter.o \
	windbadge.o \
	wx.o \
	xota.o \
	zones.o

help:
	@printf "\nThe following targets are available (as appropriate for your system)\n\n"
	@printf "    hamclock-800x480          X11 GUI desktop version, AKA hamclock\n"
	@printf "    hamclock-1600x960         X11 GUI desktop version, larger, AKA hamclock-big\n"
	@printf "    hamclock-2400x1440        X11 GUI desktop version, larger yet\n"
	@printf "    hamclock-3200x1920        X11 GUI desktop version, huge\n"
	@printf "\n";
	@printf "    hamclock-web-800x480      web server only (no local display)\n"
	@printf "    hamclock-web-1600x960     web server only (no local display), larger\n"
	@printf "    hamclock-web-2400x1440    web server only (no local display), larger yet\n"
	@printf "    hamclock-web-3200x1920    web server only (no local display), huge\n"
	@printf "\n";
	@printf "    hamclock-fb0-800x480      RPi stand-alone /dev/fb0, AKA hamclock-fb0-small\n"
	@printf "    hamclock-fb0-1600x960     RPi stand-alone /dev/fb0, larger, AKA hamclock-fb0\n"
	@printf "    hamclock-fb0-2400x1440    RPi stand-alone /dev/fb0, larger yet\n"
	@printf "    hamclock-fb0-3200x1920    RPi stand-alone /dev/fb0, huge\n"
	@printf "\n";
	@printf "    hamclock-wasm-800x480     web browser (WebAssembly), AKA hamclock-wasm\n"
	@printf "    hamclock-wasm-1600x960    web browser (WebAssembly), larger\n"
	@printf "    hamclock-wasm-2400x1440   web browser (WebAssembly), larger yet\n"
	@printf "    hamclock-wasm-3200x1920   web browser (WebAssembly), huge\n"
	@printf "    hamclock-wasm-all-with-launcher\n"
	@printf "                              all four browser sizes, stripped, with the launcher\n"
	@printf "                              (these need Emscripten: source emsdk_env.sh first;\n"
	@printf "                               they build into ../wasm/build/)\n"
	@printf "\n";
	@printf "Optional command line variables which may be set before the desired target:\n"
	@printf "    FB_DEPTH=16 or 32         - Specify a given frame buffer pixel size (default is 32 on all but fb0)\n"
	@printf "    WIFI_NEVER=1              - Disable WiFi fields in setup (already the default on all but fb0)\n"
	@printf "    B=backend                 - Set backend server default so -b is not required, format host:port\n"
	@printf "    S=software                - Set software server default so -S is not required. format host.domain\n"
	@printf "    T=time                    - Set timout default (seconds) so -b is not required if timout to backend need to be increased\n"

# supporting libs
hclibs:
	$(MAKE) -C ArduinoLib libarduino.a $(WASM_TOOLS)
	$(MAKE) -C wsServer libws.a $(WASM_TOOLS)
	$(MAKE) -C zlib-hc libzlib-hc.a $(WASM_TOOLS)



# X11 versions

# N.B. do it but also remain backward compatable

hamclock-big: hamclock-1600x960
	cp $? $@

hamclock: hamclock-800x480
	cp $? $@


hamclock-800x480: CXXFLAGS+=-D_USE_X11
hamclock-800x480: LIBS+=-lX11
hamclock-800x480: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-1600x960: CXXFLAGS+=-D_USE_X11 -D_CLOCK_1600x960
hamclock-1600x960: LIBS+=-lX11
hamclock-1600x960: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-2400x1440: CXXFLAGS+=-D_USE_X11 -D_CLOCK_2400x1440
hamclock-2400x1440: LIBS+=-lX11
hamclock-2400x1440: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-3200x1920: CXXFLAGS+=-D_USE_X11 -D_CLOCK_3200x1920
hamclock-3200x1920: LIBS+=-lX11
hamclock-3200x1920: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)




# web server versions


hamclock-web-800x480: CXXFLAGS+=-D_WEB_ONLY
hamclock-web-800x480: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-web-1600x960: CXXFLAGS+=-D_WEB_ONLY -D_CLOCK_1600x960
hamclock-web-1600x960: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-web-2400x1440: CXXFLAGS+=-D_WEB_ONLY -D_CLOCK_2400x1440
hamclock-web-2400x1440: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-web-3200x1920: CXXFLAGS+=-D_WEB_ONLY -D_CLOCK_3200x1920
hamclock-web-3200x1920: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)




# RPi fb0 versions

hamclock-fb0-small: hamclock-fb0-800x480
	cp $? $@

hamclock-fb0: hamclock-fb0-1600x960
	cp $? $@


hamclock-fb0-800x480: CXXFLAGS+=-D_USE_FB0
hamclock-fb0-800x480: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-fb0-1600x960: CXXFLAGS+=-D_USE_FB0 -D_CLOCK_1600x960
hamclock-fb0-1600x960: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-fb0-2400x1440: CXXFLAGS+=-D_USE_FB0 -D_CLOCK_2400x1440
hamclock-fb0-2400x1440: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)


hamclock-fb0-3200x1920: CXXFLAGS+=-D_USE_FB0 -D_CLOCK_3200x1920
hamclock-fb0-3200x1920: $(OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(OBJS) -o $@ $(LIBS)



install:
	@SOURCE=hamclock-*0x*0 ; \
	DIR=$${DIR:-/usr/local/bin} ; \
	TARGET=$$DIR/hamclock ; \
	if ! [ -x $$SOURCE ] ; then \
		echo 'make something first' ; \
		make help ; \
	elif [ `id -un` != 'root' ] && \
	     ( D="$$DIR"; \
	       while [ ! -d "$$D" ]; do \
	           D=`dirname "$$D"`; \
	       done ; \
	       [ -w "$$D" ] ) ; then \
		mkdir -p $$DIR \
		&& mv -f $$SOURCE $$TARGET ; \
	elif [ `id -un` != 'root' ] ; then \
		echo please run with sudo ; \
	else \
		mkdir -p $$DIR \
		&& mv -f $$SOURCE $$TARGET \
		&& chown root $$TARGET \
		&& chmod u+s $$TARGET; \
	fi

# browser (WebAssembly) versions of the web-only build, one per size like the others:
#   make hamclock-wasm-800x480   (AKA hamclock-wasm), hamclock-wasm-1600x960, -2400x1440, -3200x1920
# They need Emscripten (https://emscripten.org): run "source <emsdk>/emsdk_env.sh" first. These
# targets then use em++, emcc, emar and emranlib by themselves, here and in the supporting libs.
# Output is ../wasm/build/<size>/, like android/ and vega/ build into their own build/ folders:
# hamclock.js and hamclock.wasm, plus the page (index.html) and the server that runs it
# (devserver.py) from ../wasm/. Run "python3 ../wasm/build/<size>/devserver.py" and open
# http://localhost:8000/. hamclock-wasm-all-with-launcher builds all four sizes in turn, strips
# their debug info (about 9 MB down to 2), and adds launcher.py to ../wasm/build/. The object files
# stay here with the native ones, including wasm_glue.o from ../wasm/wasm_glue.cpp, the entry points
# the page calls (the way android/ and vega/ keep their own glue code).
# Only one size can be built at a time: all sizes share the object files, so building a different
# size, or with a different compiler, cleans first.
# PROXY_TO_PTHREAD runs all of HamClock in a Web Worker so its blocking network reads work.
# FETCH is Emscripten's Fetch API, which WiFiClient uses for HTTP; its IndexedDB cache is not
# needed because HamClock keeps its own in ~/.hamclock.
WASM_SIZES = 800x480 1600x960 2400x1440 3200x1920
WASM_TARGETS = $(addprefix hamclock-wasm-,$(WASM_SIZES))
WASM_OUT = ../wasm/build
WASM_LDFLAGS = -sPROXY_TO_PTHREAD -sPTHREAD_POOL_SIZE=16 -sALLOW_MEMORY_GROWTH=1 \
	-sINITIAL_MEMORY=268435456 -sSTACK_SIZE=8388608 -sDEFAULT_PTHREAD_STACK_SIZE=2097152 \
	-sEXIT_RUNTIME=0 -sINVOKE_RUN=0 -lidbfs.js -sFETCH -sFETCH_SUPPORT_INDEXEDDB=0 \
	-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,UTF8ToString,stringToNewUTF8,callMain,ENV \
	-sEXPORTED_FUNCTIONS=_main,_malloc,_free

# the size being built, from the goal: hamclock-wasm means 800x480
WASM_SIZE := $(sort $(patsubst hamclock-wasm-%,%,$(patsubst hamclock-wasm,hamclock-wasm-800x480, \
	$(filter hamclock-wasm $(WASM_TARGETS),$(MAKECMDGOALS)))))

# compile-time switches: a browser can't upgrade HamClock or reboot or shut down the computer, and a
# page can't exit, so leave those out of the menus. (Restart works: doReboot() reloads the page.)
WASM_DEFINES = -D_WEB_ONLY $(if $(filter-out 800x480,$(WASM_SIZE)),-D_CLOCK_$(WASM_SIZE)) \
	-DNO_UPGRADE -DNO_SYSTEM_CONTROLS -DNO_HAMCLOCK_CONTROLS

ifneq ($(filter hamclock-wasm hamclock-wasm-%,$(MAKECMDGOALS)),)
    # Emscripten's tools, unless given on the command line; hclibs passes them on
    CXX = em++
    CC = emcc
    AR = emar
    RANLIB = emranlib
    WASM_TOOLS = CXX="$(CXX)" CC="$(CC)" AR="$(AR)" RANLIB="$(RANLIB)"
    ifeq ($(shell command -v $(firstword $(CXX)) 2>/dev/null),)
        $(error $(CXX) not found: the hamclock-wasm targets need Emscripten. Run "source <emsdk>/emsdk_env.sh" first)
    endif
endif

ifneq ($(WASM_SIZE),)
    ifneq ($(words $(WASM_SIZE)),1)
        $(error build one hamclock-wasm size at a time: they share object files)
    endif
    # objects don't record the size, defines or compiler they were built with, so start clean
    # whenever any of them changes or the tree was last built natively (no .wasm-size yet)
    WASM_ID := $(firstword $(shell printf '%s' '$(WASM_SIZE) $(WASM_DEFINES) $(shell $(CXX) --version 2>/dev/null | sed -n 1p)' | cksum))
    ifneq ($(shell cat .wasm-size 2>/dev/null),$(WASM_ID))
        $(info hamclock-wasm: new size, defines or compiler, cleaning first)
        $(shell $(MAKE) --no-print-directory clean >/dev/null 2>&1; echo $(WASM_ID) > .wasm-size)
    endif
endif

# and the other way round: objects left by a browser build can't link into a native one
ifneq ($(MAKECMDGOALS),)
ifeq ($(filter hamclock-wasm hamclock-wasm-% clean clobber help,$(MAKECMDGOALS)),)
    ifneq ($(wildcard .wasm-size),)
        $(info last build was hamclock-wasm, cleaning first)
        $(shell $(MAKE) --no-print-directory clean >/dev/null 2>&1)
    endif
endif
endif

# stripping needs Binaryen's wasm-opt, which emsdk has but doesn't put on the PATH: ask Emscripten
# where it is, and check now rather than after four builds
ifneq ($(filter hamclock-wasm-all-with-launcher,$(MAKECMDGOALS)),)
    WASM_OPT := $(shell command -v wasm-opt 2>/dev/null)
    ifeq ($(WASM_OPT),)
        WASM_OPT := $(shell em-config BINARYEN_ROOT 2>/dev/null)/bin/wasm-opt
    endif
    ifeq ($(wildcard $(WASM_OPT)),)
        $(error wasm-opt not found: it comes with Emscripten, in emsdk's upstream/bin)
    endif
endif
WASM_OPT_FLAGS = --enable-threads --enable-bulk-memory --enable-mutable-globals --enable-sign-ext \
	--strip-debug -O2

.PHONY: hamclock-wasm $(WASM_TARGETS) hamclock-wasm-all-with-launcher

# the browser glue lives with the rest of the browser build; HamClock.h is found through -I.
wasm_glue.o: ../wasm/wasm_glue.cpp
	$(COMPILE.cpp) $(OUTPUT_OPTION) $<
hamclock-wasm: hamclock-wasm-800x480

$(WASM_TARGETS): CXXFLAGS+=$(WASM_DEFINES)
$(WASM_TARGETS): $(OBJS) wasm_glue.o hclibs
	mkdir -p $(WASM_OUT)/$(WASM_SIZE)
	$(CXX) $(LDXXFLAGS) $(OBJS) wasm_glue.o -o $(WASM_OUT)/$(WASM_SIZE)/hamclock.js $(LIBS) $(WASM_LDFLAGS)
	cp ../wasm/index.html ../wasm/devserver.py $(WASM_OUT)/$(WASM_SIZE)/
	@echo "built $(WASM_OUT)/$(WASM_SIZE)/: run python3 $(WASM_OUT)/$(WASM_SIZE)/devserver.py"

# one size at a time (they share the object files); each make cleans when the size changes
hamclock-wasm-all-with-launcher:
	@set -e; for size in $(WASM_SIZES); do \
	    $(MAKE) --no-print-directory hamclock-wasm-$$size; \
	    echo "stripping $(WASM_OUT)/$$size/hamclock.wasm"; \
	    "$(WASM_OPT)" $(WASM_OPT_FLAGS) $(WASM_OUT)/$$size/hamclock.wasm -o $(WASM_OUT)/$$size/hamclock.wasm; \
	done
	cp ../wasm/launcher.py $(WASM_OUT)/
	@echo "built all sizes in $(WASM_OUT)/: run python3 $(WASM_OUT)/launcher.py"

clean clobber:
	$(MAKE) -C ArduinoLib clean
	$(MAKE) -C wsServer clean
	$(MAKE) -C zlib-hc clean
	touch x.o x.dSYM hamclock hamclock-
	rm -rf *.o *.d *.dSYM hamclock hamclock-* .wasm-size


.PHONY: test test-eeprom

test: test-eeprom

test-eeprom:
	$(PYTHON) ../tests/test_eeprom.py

-include $(OBJS:.o=.d)
-include wasm_glue.d
