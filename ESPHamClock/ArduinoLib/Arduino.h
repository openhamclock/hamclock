#ifndef _ARDUINO_H
#define _ARDUINO_H

/* Arduino.h over unix
 */



#include <stdint.h>
#include <string>

#include "../ArduinoLib.h"

#define	String std::string

#define	PROGMEM	
#define	F(X)	 X
#define	PSTR(X)	 X
#define FPSTR(X) X
#define PGM_P    const char *
#define	__FlashStringHelper char
#define strlen_P  strlen
#define strcpy_P  strcpy
#define strncpy_P  strncpy
#define strcmp_P  strcmp
#define strncmp_P  strncmp
#define strspn_P  strspn
#define strstr_P  strstr

#define LSBFIRST 0
#define MSBFIRST 1

// normally in cores/esp8266/flash_utils.h
#define FLASH_SECTOR_SIZE       4096

#define HIGH 0x1
#define LOW  0x0
#define INPUT             0x00
#define INPUT_PULLUP      0x02
#define OUTPUT            0x01
#define	A0	0

#define	pgm_read_byte(a)	(*(a))
#define	pgm_read_word(a)	(*(a))
#define	pgm_read_dword(a)	(*(a))
#define	pgm_read_float(a)	(*(a))
#define	pgm_read_ptr(a)	        (*(a))

extern uint32_t millis(void);
extern long random(int max);
extern void randomSeed(int s);
extern void delay (uint32_t ms);
extern uint16_t analogRead(int pin);
extern void setup(void);
extern void loop(void);
extern bool rm_eeprom;
extern bool ignore_x11geom;
extern bool fill_screen;

#if defined(_AUTO_SIZE)
// drawing size chosen at run time: 1..4 times 800x480, 0 until chosen
extern int dpy_tier;
static inline int dpyTier(void)
{
    // using a size before it is chosen would silently give wrong results
    if (!dpy_tier) {
        fprintf (stderr, "Bug! drawing size used before it was chosen\n");
        abort();
    }
    return (dpy_tier);
}

// choose the drawing size and its fonts and images, call once before drawing anything
extern void setDisplayTier (int tier);
extern int tier_override;
#endif


extern char **our_argv;
extern char our_make[];
extern char build_variables[];

extern void capturePasswords (const char *fn);
extern int hamclock_main (int ac, char *av[]);

// Hooks for hosts that run hamclock_main() on a thread inside their own process (e.g. Vega).
// Standalone builds leave both unset and behave as before.
// hamclock_stop_requested: when set, hamclock_main() returns at the next loop() boundary.
// hamclock_restart_hook: if set, ESP::restart() calls it with the new argv instead of execvp();
//   it must not return.
// hamclock_stop_hook: if set, delay() calls it while hamclock_stop_requested is set, so the host can
//   end the engine thread from inside nested wait loops (Setup, modals); it may return.
extern volatile bool hamclock_stop_requested;
extern void (*hamclock_restart_hook) (char *argv[]);
extern void (*hamclock_stop_hook) (void);

// Optional platform hooks and run counter; standalone builds leave hooks NULL.
extern unsigned hamclock_run_count;
extern void (*hamclock_exit_hook) (void);
extern void exitFailure (void) __attribute__((noreturn));     // exit(1), or the hook if set
extern void (*hamclock_open_url_hook) (const char *url);
extern bool (*hamclock_get_clipboard_hook) (char *buf, size_t buf_len);
extern bool (*hamclock_pick_adif_hook) (char *path, size_t path_len);     // ask user for a log, false if none
extern bool (*hamclock_ip_str_hook) (bool backend, char *buf, size_t buf_len);
extern bool (*hamclock_connect_http_hook) (const char *cmd, int *read_fd);

#include "ESP.h"
#include "Serial.h"
#include "TimeLib.h"


#endif // _ARDUINO_H
