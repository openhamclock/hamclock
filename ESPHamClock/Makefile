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
# add backend server as _HC_BACKEND if defined. N.B. not _B, Cygwin's ctype.h uses that name
ifdef B
    CXXFLAGS += -D_HC_BACKEND=$(B)
endif

# add software download server as _HC_SOFTWARE if defined. N.B. not _S, ditto
ifdef S
    CXXFLAGS += -D_HC_SOFTWARE=$(S)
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
# default NTP source to OS clock rather than remote NTP servers
ifeq ($(DEFAULT_NTP_OS),1)
    CXXFLAGS += -DDEFAULT_NTP_OS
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

# Cygwin and MSYS2 hide many of the functions we need when using -std=c++17 unless this is also defined
ifneq (,$(filter CYGWIN% MSYS% MINGW%,$(shell uname -s)))
    CXXFLAGS += -D_GNU_SOURCE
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

# auto size builds hold the fonts and images of every size. each of these files is compiled
# once per size with its symbols renamed, then setDisplayTier() chooses a set at run time.
AUTO_ASSETS = Germano-Bold-16 Germano-Bold-30 Germano-Regular-16 moon_imgs runner
AUTO_SYMS = Germano_Bold16pt7b Germano_Bold30pt7b Germano_Regular16pt7b Courier_Prime_Sans6pt7b \
    moon_image runner santa_colors santa_zip santa_nzip
AUTO_OBJS = $(filter-out $(AUTO_ASSETS:=.o),$(OBJS)) \
    $(foreach n,1 2 3 4,$(addsuffix -x$(n).o,$(AUTO_ASSETS) santa CourierPrimeSans6))
AUTO_CLOCK_1 =
AUTO_CLOCK_2 = -D_CLOCK_1600x960
AUTO_CLOCK_3 = -D_CLOCK_2400x1440
AUTO_CLOCK_4 = -D_CLOCK_3200x1920
AUTO_COMPILE = $(CXX) $(filter-out -D_AUTO_SIZE,$(CXXFLAGS)) $(AUTO_CLOCK_$(1)) \
    $(foreach s,$(AUTO_SYMS),-D$(s)=$(s)_x$(1)) -DSANTA_ART_ONLY -c $$< -o $$@

define AUTO_RULES
%-x$(1).o: %.cpp
	$(AUTO_COMPILE)
CourierPrimeSans6-x$(1).o: ArduinoLib/CourierPrimeSans6.cpp
	$(AUTO_COMPILE)
endef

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
	@printf "    hamclock-fb0-auto         RPi stand-alone /dev/fb0, any screen size\n"
	@printf "\n";
	@printf "Optional command line variables which may be set before the desired target:\n"
	@printf "    FB_DEPTH=16 or 32         - Specify a given frame buffer pixel size (default is 32 on all but fb0)\n"
	@printf "    WIFI_NEVER=1              - Disable WiFi fields in setup (already the default on all but fb0)\n"
	@printf "    B=backend                 - Set backend server default so -b is not required, format host:port\n"
	@printf "    S=software                - Set software server default so -S is not required. format host.domain\n"
	@printf "    T=time                    - Set timout default (seconds) so -b is not required if timout to backend need to be increased\n"

# supporting libs
hclibs:
	$(MAKE) -C ArduinoLib libarduino.a
	$(MAKE) -C wsServer libws.a
	$(MAKE) -C zlib-hc libzlib-hc.a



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


# one binary for any screen size
hamclock-fb0-auto: CXXFLAGS+=-D_USE_FB0 -D_AUTO_SIZE
hamclock-fb0-auto: $(AUTO_OBJS) hclibs
	$(CXX) $(LDXXFLAGS) $(AUTO_OBJS) -o $@ $(LIBS)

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
	@SOURCE=`ls -d hamclock-*0x*0 hamclock-fb0-auto 2>/dev/null` ; \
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

clean clobber:
	$(MAKE) -C ArduinoLib clean
	$(MAKE) -C wsServer clean
	$(MAKE) -C zlib-hc clean
	touch x.o x.dSYM hamclock hamclock-
	rm -rf *.o *.d *.dSYM hamclock hamclock-*


.PHONY: test test-eeprom test-time test-color

test: test-eeprom test-time test-color

test-eeprom:
	$(PYTHON) ../tests/test_eeprom.py

test-time:
	$(CXX) -std=c++17 -IArduinoLib ../tests/time_test.cpp ArduinoLib/Time.cpp -o time_test
	./time_test
	rm -f time_test

test-color:
	$(CXX) -std=c++17 -I. -IArduinoLib ../tests/color_test.cpp color.cpp -o color_test
	./color_test
	rm -f color_test

-include $(OBJS:.o=.d)

$(foreach n,1 2 3 4,$(eval $(call AUTO_RULES,$(n))))
