#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/resource.h>

#include "Arduino.h"
#include "timeout.h"
// max cpu usage, throttle with -t
#define DEF_CPU_USAGE 0.8F
static float max_cpu_usage = DEF_CPU_USAGE;
// even at 100% throttle, don't busy-spin the host when loop() has nothing to do:
// a pass quicker than DEF_MIN_IDLE_LOOP_US was idle, so rest IDLE_REST_US unless a map sweep is under way
#define DEF_MIN_IDLE_LOOP_US 1000
#define IDLE_REST_US 20000
extern bool mapSweepActive (void);

char **our_argv;                // our argv for restarting
volatile bool hamclock_stop_requested;          // see Arduino.h
void (*hamclock_restart_hook) (char *argv[]);   // see Arduino.h
void (*hamclock_stop_hook) (void);              // see Arduino.h
unsigned hamclock_run_count;                    // see Arduino.h
void (*hamclock_exit_hook) (void);              // see Arduino.h
void (*hamclock_open_url_hook) (const char *url); // see Arduino.h
bool (*hamclock_get_clipboard_hook) (char *buf, size_t buf_len); // see Arduino.h
bool (*hamclock_pick_adif_hook) (char *path, size_t path_len); // see Arduino.h
bool (*hamclock_ip_str_hook) (bool backend, char *buf, size_t buf_len); // see Arduino.h
bool (*hamclock_connect_http_hook) (const char *cmd, int *read_fd); // see Arduino.h
std::string our_dir;            // our storage directory, including trailing /
bool rm_eeprom;                 // set by -0 to rm eeprom to restore defaults
bool ignore_x11geom;            // set by -q to ignore startup loc and size
bool fill_screen;               // set by -z to stretch the fb0 display to fill the screen
#if defined(_AUTO_SIZE)
int dpy_tier;                   // drawing size, see Arduino.h
int tier_override;              // set by -c, else 0 to choose from the screen size
#endif

bool version_https=false;             // forces https to be used for fetching version

// list of diagnostic files, newest first
const char *diag_files[N_DIAG_FILES] = {
    "diagnostic-log.txt",
    "diagnostic-log-0.txt",
    "diagnostic-log-1.txt",
    "diagnostic-log-2.txt"
};
// helper macro to get value of macro without quotes
#define STRINGIFY(x) #x
#define TOSTRING(x)  STRINGIFY(x)
// how we were made
char build_variables[128];
char build_B[128];

#if defined(_USE_FB0)
  #define HC_BACKEND_NAME "hamclock-fb0-"
#elif defined(_USE_X11)
  #define HC_BACKEND_NAME "hamclock-"
#elif defined(_WEB_ONLY)
  #define HC_BACKEND_NAME "hamclock-web-"
#else
  #error Unknown build configuration
#endif

#if defined(_AUTO_SIZE)
  #define HC_SIZE_NAME "auto"
#elif defined(_CLOCK_1600x960)
  #define HC_SIZE_NAME "1600x960"
#elif defined(_CLOCK_2400x1440)
  #define HC_SIZE_NAME "2400x1440"
#elif defined(_CLOCK_3200x1920)
  #define HC_SIZE_NAME "3200x1920"
#else
  #define HC_SIZE_NAME "800x480"
#endif

char our_make[] = HC_BACKEND_NAME HC_SIZE_NAME;


// public for user agent
const char *pw_file;

/* initialize build variables */
static void initBuildVariables(void)
{
    build_variables[0] = '\0';  // start empty
    #if defined(_FB_DEPTH)
        snprintf (build_variables, sizeof(build_variables), "FB_DEPTH=%d ", _FB_DEPTH);
    #endif
    #if defined(_T)
        snprintf (build_variables+strlen(build_variables), sizeof(build_variables)-strlen(build_variables), "T=%d ", _T);
    #endif
    #if defined(_HC_BACKEND)
        snprintf (build_variables+strlen(build_variables), sizeof(build_variables)-strlen(build_variables), "B=%s ", TOSTRING(_HC_BACKEND));
    #endif
    #if defined(_HC_SOFTWARE)
        snprintf (build_variables+strlen(build_variables), sizeof(build_variables)-strlen(build_variables), "S=%s ", TOSTRING(_HC_SOFTWARE));
    #endif
    #if defined(_WIFI_NEVER)
        strcat(build_variables, "WIFI_NEVER=1 ");
    #endif
    #if defined(DEFAULT_NTP_OS)
        strcat(build_variables, "DEFAULT_NTP_OS=1 ");
    #endif
    strTrimAll (build_variables);
}



/* return milliseconds since first call
 */
uint32_t millis(void)
{
    #if defined(_IS_LINUX) || defined(_IS_ANDROID)
        // use the monotonic clock: gettimeofday() follows the wall clock, which can be stepped backwards
        // (eg by WSL2 or NTP), making millis() run backwards. that turned wdDelay() into a multi-minute sleep.
    static struct timespec t0;
    struct timespec t;
    clock_gettime (CLOCK_MONOTONIC, &t);
    if (t0.tv_sec == 0)
        t0 = t;
    uint32_t dt_ms = (t.tv_sec - t0.tv_sec)*1000 + (t.tv_nsec - t0.tv_nsec)/1000000;
    return (dt_ms);
    #else
    static struct timeval t0;
    struct timeval t;
    gettimeofday (&t, NULL);
    if (t0.tv_sec == 0)
        t0 = t;
    uint32_t dt_ms = (t.tv_sec - t0.tv_sec)*1000 + (t.tv_usec - t0.tv_usec)/1000;
    return (dt_ms);
    #endif
}

void delay (uint32_t ms)
{
    // embedded host: let it end the engine thread from inside nested wait loops too
    if (hamclock_stop_requested && hamclock_stop_hook)
        hamclock_stop_hook();
    usleep (ms*1000);
}

long random(int max)
{
        return ((::random() >> 3) % max);
}

void randomSeed (int s)
{
    ::srandom(s);
}

uint16_t analogRead(int pin)
{
        (void) pin;

    return (0);     // not supported on Pi, consider https://www.adafruit.com/product/1083
}

/* give up after an error that could not be shown. inside an app this ends HamClock, not the app.
 */
void exitFailure (void)
{
        if (hamclock_exit_hook) {
            hamclock_exit_hook();                       // does not return on the main thread
            for (;;)
                sleep (60);
        }
        exit (1);
}

static void mvLog (const char *from, const char *to)
{
        std::string from_path = our_dir + from;
        std::string to_path = our_dir + to;
        const char *from_fn = from_path.c_str();
        const char *to_fn = to_path.c_str();
        if (rename (from_fn, to_fn) < 0 && errno != ENOENT) {
            // fails for a reason other than from does not exist
            fprintf (stderr, "rename(%s,%s): %s\n", from_fn, to_fn, strerror(errno));
            exitFailure();
        }
}


/* roll diag files and divert stdout and stderr to fresh file in our_dir
 */
static void makeDiagFile()
{
        // roll previous few
        for (int i = N_DIAG_FILES-1; i > 0; --i)
            mvLog (diag_files[i-1], diag_files[i]);

        // reopen stdout as new log
        std::string new_log = our_dir + diag_files[0];
        const char *new_log_fn = new_log.c_str();
        int logfd = open (new_log_fn, O_WRONLY|O_CREAT, 0664);
        if (logfd < 0 || ::dup2(logfd, 1) < 0 || ::dup2(logfd, 2) < 0) {
            fprintf (stderr, "%s: %s\n", new_log_fn, strerror(errno));
            exitFailure();
        }
        (void) !fchown (logfd, getuid(), getgid());

        // original fd no longer needed
        close (logfd);
}

/* return default working directory
 */
static std::string defaultAppDir()
{
        std::string home = getenv ("HOME");
        return (home + "/.hamclock/");
}

/* like mkdir() but checks/creates all intermediate components
 */
static int mkpath (const char *path, int mode)
{
        mode_t old_um = umask(0);
        char *path_copy = strdup(path);
        char *p = path_copy;
        int ok, atend, atslash;

        do {
            atend = (*p == '\0');
            atslash = (*p == '/' && p > path_copy);
            ok = 1;
            if (atend || atslash) {
                *p = '\0';
                if (mkdir (path_copy, mode) == 0) {
                    if (chown (path_copy, getuid(), getgid()) < 0)
                        ok = 0;
                } else if (errno != EEXIST)
                    ok = 0;
                if (atslash)
                    *p = '/';
            }
            p++;
        } while (ok && !atend);

        free (path_copy);
        umask(old_um);

        return (ok ? 0 : -1);
}


/* insure our application work directory exists and named in our_dir.
 * use default unless user_dir.
 * exit if trouble.
 */
static void mkAppDir(const char *user_dir)
{
        // use user_dir else default
        if (user_dir) {
            our_dir = user_dir;
            // insure ends with /
            if (our_dir.compare (our_dir.length()-1, 1, "/")) {
                std::string slash = "/";
                our_dir = our_dir + slash;
            }
        } else {
            // use default
            our_dir = defaultAppDir();
        }

        // insure exists, fine if already created
        const char *path = our_dir.c_str();
        if (mkpath (path, 0775) < 0 && errno != EEXIST) {
            // EEXIST just means it already exists
            fprintf (stderr, "%s: %s\n", path, strerror(errno));
            exitFailure();
        }
}

/* convert the given ISO 8601 date-time string to UNIX seconds in usr_datetime.
 * bale if bad format.
 */
static void setUsrDateTime (const char *iso8601)
{
        int yr, mo, dy, hr, mn, sc;
        if (sscanf (iso8601, "%d-%d-%dT%d:%d:%d", &yr, &mo, &dy, &hr, &mn, &sc) != 6) {
            fprintf (stderr, "-s format not recognized\n");
            exitFailure();
        }

        struct tm tms;
        memset (&tms, 0, sizeof(tms));
        tms.tm_year = yr - 1900;                // wants year - 1900
        tms.tm_mon = mo - 1;                    // wants month 0..11
        tms.tm_mday = dy;
        tms.tm_hour = hr;
        tms.tm_min = mn;
        tms.tm_sec = sc;
        setenv ("TZ", "UTC0", 1);               // UTC
        tzset();
        usr_datetime = mktime (&tms);
}

static int qsStrcmp (const void *v1, const void *v2)
{
    return (strcmp (*(char **)v1, *(char **)v2));
}

/* log some misc sys info
 */
static void logSys()
{
        char cwd[1000];
        char *cwdp = getcwd (cwd, sizeof(cwd));
        if (cwdp)
            printf ("CWD %s\n", cwdp);
        printf ("process id %d\n", getpid());
        printf ("built as %s %s\n", build_variables, our_make);
        printf ("working directory is %s\n", our_dir.c_str());
        printf ("ruid %d euid %d\n", getuid(), geteuid());
        if (pw_file)
            capturePasswords (pw_file);

        // show sorted env w/o changing original list
        extern char **environ;
        int n_env = 0;
        for (char **e = environ; *e != NULL; e++)
            n_env++;
        char **env_sort = (char **) malloc (n_env * sizeof(char *));
        for (int i = 0; i < n_env; i++)
            env_sort[i] = environ[i];
        qsort (env_sort, n_env, sizeof(char*), qsStrcmp);
        printf ("ENV:\n");
        // only log allowlisted env vars so shared/uploaded logs don't leak tokens or unrelated apps
        static const char *const env_allow[] = {
            "DISPLAY=",
            "HAMCLOCK_",
            "HC_",
            "HOME=",
            "LANG=",
            "PATH=",
            "TEMP=",
            "TMP=",
            "TZ=",
            "WAYLAND_DISPLAY=",
            "XDG_SESSION_TYPE=",
        };
        for (int i = 0; i < n_env; i++) {
            for (const char *a : env_allow) {
                if (strncmp (env_sort[i], a, strlen(a)) == 0) {
                    printf ("  %s\n", env_sort[i]);
                    break;
                }
            }
        }
        free (env_sort);

        // host time
        if (system ("date -u"))
            printf ("can not run date??\n");

        // disk
        if (system ("df -h ."))
            printf ("can not run df??\n");
}

/* log easy OS info
 */
static void logOS()
{
        const char osf[] = "/etc/os-release";
        FILE *fp = fopen (osf, "r");
        if (fp) {
            char line[100];
            printf ("%s:\n", osf);
            while (fgets (line, sizeof(line), fp))
                printf ("    %s", line);        // line already includes \n
            fclose(fp);
        }

        if ((system ("uname -a") >> 8) != 0)
            printf ("uname failed\n");

    #if defined (_IS_LINUX_RPI)
        // try to display model name
        static const char rpi_model[] = "/sys/firmware/devicetree/base/model";
        int rpi_fd = open (rpi_model, O_RDONLY);
        if (rpi_fd >= 0) {
            char line[100];
            ssize_t nr = read (rpi_fd, line, sizeof(line));
            if (nr > 0)
                printf ("%.*s\n", (int)nr, line);                // line does not include \n
            else
                printf ("%.*s: %s\n", (int)nr, line, nr == 0 ? "EOF" : strerror(errno));
        } else {
            printf ("%s: %s\n", rpi_model, strerror(errno));
        }
    #endif
}

/* show version info
 */
static void showVersion()
{
        fprintf (stderr, "Version %s\n", hc_version);
        fprintf (stderr, "built as: make %s %s\n", build_variables, our_make);
}

/* show error or usage then exit(1)
 */
static void usage (const char *errfmt, ...)
{
        if (errfmt) {
            va_list ap;
            va_start (ap, errfmt);
            fprintf (stderr, "Usage error: ");
            vfprintf (stderr, errfmt, ap);
            va_end (ap);
            fprintf (stderr, "\n");
        } else {
            char *slash = strrchr (our_argv[0], '/');
            char *me = slash ? slash+1 : our_argv[0];

            fprintf (stderr, "Purpose: display time and other information useful to amateur radio operators\n");
            fprintf (stderr, "Usage: %s [options]\n", me);
            fprintf (stderr, "Version %s\n", hc_version);
            fprintf (stderr, "Built as: make %s %s\n", build_variables, our_make);
            fprintf (stderr, "Options:\n");
            fprintf (stderr, " -0   : restore all original default Setup values\n");
            fprintf (stderr, " -a x : set debug name=level, bogus name gives list\n");
            fprintf (stderr, " -b h : set backend host:port to h; default is %s:%d\n", backend_host, backend_port);
    #if defined(_AUTO_SIZE)
            fprintf (stderr, " -c n : draw at n times 800x480, 1..4; default is to suit the screen\n");
    #endif
            fprintf (stderr, " -d d : set working directory to d; default is %s\n", defaultAppDir().c_str());
            fprintf (stderr, " -e p : set RESTful web server port to p or -1 to disable; default is %d\n",
                                    RESTFUL_PORT);
            fprintf (stderr, " -f o : force display full screen initially to \"on\" or \"off\"\n");
            fprintf (stderr, " -g   : init DE using geolocation with current public IP; requires -k\n");
            fprintf (stderr, " -h   : print this help summary then exit\n");
            fprintf (stderr, " -i i : init DE using geolocation with IP i; requires -k\n");
            fprintf (stderr, " -k   : start in normal mode, ie, don't offer Setup or wait for Skips\n");
            fprintf (stderr, " -l l : set Mercator or Robinson center longitude to l degrees, +E; requires -k\n");
            fprintf (stderr, " -m   : enable demo mode\n");
            fprintf (stderr, " -n t : set live web idle timeout to t minutes; default forever\n");
            fprintf (stderr, " -o   : write diagnostic log to stdout instead of in %s\n",
                                    defaultAppDir().c_str());
            fprintf (stderr, " -p f : require passwords in file f formatted as lines of \"category password\"\n");
            fprintf (stderr, "        changeUTC configurations exit newde newdx reboot restart setup shutdown unlock upgrade\n");

            fprintf (stderr, " -q   : ignore saved startup screen location and size\n");
            fprintf (stderr, " -r p : set read-only live web server port to p or -1 to disable; default %d\n",
                                    LIVEWEB_RO_PORT);
            fprintf (stderr, " -s d : start time as if UTC now is d formatted as YYYY-MM-DDTHH:MM:SS\n");
            fprintf (stderr, " -S s : set Software server host for OTA download; default is %s\nMust come after -b if used\n",software_host);
            fprintf (stderr, " -t p : throttle max cpu to p percent; default is %.0f\n", DEF_CPU_USAGE*100);
            fprintf (stderr, " -T t : set max timeout for responses from backend\n");
            fprintf (stderr, " -u   : open Setup at once, without the countdown; overrides -k; not kept on restart\n");
            fprintf (stderr, " -v   : show version info then exit\n");
            fprintf (stderr, " -w p : set read-write live web server port to p or -1 to disable; default %d\n",
                                    LIVEWEB_RW_PORT);
            fprintf (stderr, " -x n : set n max live web connections; max %d; default %d\n", liveweb_maxmax,
                                    liveweb_max);
            fprintf (stderr, " -y   : activate keyboard cursor control arrows/hjkl/Return -- beware stuck keys!\n");
    #if defined(_USE_FB0)
            fprintf (stderr, " -z   : stretch display to fill the whole screen\n");
    #endif
        }

        exit(1);
}

/* print available debugs
 */
static void prDebugs (void)
{
    const char *db_names[DEBUG_SUBSYS_N];
    int db_levels[DEBUG_SUBSYS_N];
    getDebugs (db_names, db_levels);
    fprintf (stderr, "-a names:");
    for (int i = 0; i < DEBUG_SUBSYS_N; i++)
        fprintf (stderr, " %s", db_names[i]);
    fprintf (stderr, "\n");
}

/* process main's argc/argv -- never returns if any issues
 */
static void crackArgs (int ac, char *av[])
{
        bool diag_to_file = true;
        bool full_screen = false;
        bool fs_set = false;
        const char *new_appdir = NULL;
        bool cl_set = false;
        int max_lw = 0;
        // reset CLI-controlled globals for in-process restarts (Vega, iOS);
        // -T, -x, -m, -a, and -s are intentionally left alone
        static const char *const default_backend_host = backend_host;
        static const char *const default_software_host = software_host;
        static const int default_backend_port = backend_port;
        static std::string be_host_buf, sw_host_buf;
        backend_host = default_backend_host;
        software_host = default_software_host;
        backend_port = default_backend_port;
        rm_eeprom = false;
        ignore_x11geom = false;
        version_https = false;
        pw_file = NULL;
        max_cpu_usage = DEF_CPU_USAGE;
        skip_skip = false;
        setup_now = false;
        want_kbcursor = false;
        init_iploc = false;
        init_locip = NULL;
        restful_port = RESTFUL_PORT;
        liveweb_rw_port = LIVEWEB_RW_PORT;
        liveweb_ro_port = LIVEWEB_RO_PORT;
        liveweb_to = 0;
// process build variables before processing command options that override them
    #if defined(_T)
        {
            uint8_t to = atoi(TOSTRING(_T));
            if (to < 1  || to > 65)
                usage ("build error, T=timout, timeout must be [1,65] seconds");
            set_timeout_s(to);
        }
    #endif
// Process B first since it modifies backend_host and software_host for backward compatibility to -b arg
    #if defined(_HC_BACKEND)
        {
             be_host_buf = TOSTRING(_HC_BACKEND);
             size_t colon = be_host_buf.find (':');
             if (colon != std::string::npos) {
                backend_port = atoi (be_host_buf.c_str() + colon + 1);
                be_host_buf.resize (colon);
                backend_host = be_host_buf.c_str();
                software_host = be_host_buf.c_str();
                if (backend_port < 1 || backend_port > 65535)
                   usage ("build error, B=host:port, port must be [1,65355]");
             } else {
                usage ("build error, B=host:port, : missing");
             }
        }
    #endif
    #if defined(_HC_SOFTWARE)
        {
            sw_host_buf = TOSTRING(_HC_SOFTWARE);
            software_host = sw_host_buf.c_str();
            version_https=true;
        }
    #endif
        while (--ac && **++av == '-') {
            char *s = *av;
            while (*++s) {
                switch (*s) {
                case '0':
                    rm_eeprom = true;
                    break;
                case 'a': {
                        if (ac < 2)
                            usage ("missing name=level for -a");
                        char *debug_name = strdup (*++av);              // copy so we don't modify av[]
                        char *debug_level = strchr (debug_name, '=');   // find name=level separator
                        if (!debug_level)
                            usage ("missing name=level for -a");
                        *debug_level++ = '\0';                          // terminate name and advance to level
                        if (!setDebugLevel (debug_name, atoi(debug_level))) {
                            prDebugs();
                            exitFailure();
                        }
                        free (debug_name);
                        ac--;
                    }
                    break;
                case 'b': {
                        if (ac < 2)
                            usage ("missing host:port for -b");
                        be_host_buf = *++av;
                        size_t colon = be_host_buf.find (':');
                        if (colon != std::string::npos) {
                            backend_port = atoi (be_host_buf.c_str() + colon + 1);
                            be_host_buf.resize (colon);
                            backend_host = be_host_buf.c_str();
                            software_host = be_host_buf.c_str();
                            if (backend_port < 1 || backend_port > 65535)
                                usage ("-b port must be [1,65355]");
                        } else
                            usage ("no : in -b arg");
                        ac--;
                    }
                    break;
    #if defined(_AUTO_SIZE)
                case 'c':
                    if (ac < 2)
                        usage ("missing size for -c");
                    tier_override = atoi(*++av);
                    if (tier_override < 1 || tier_override > 4)
                        usage ("-c must be [1,4]");
                    ac--;
                    break;
    #endif
                case 'd':
                    if (ac < 2)
                        usage ("missing directory path for -d");
                    new_appdir = *++av;
                    ac--;
                    break;
                case 'e':
                    if (ac < 2)
                        usage ("missing RESTful port number for -e");
                    restful_port = atoi(*++av);
                    ac--;
                    break;
                case 'f':
                    if (ac < 2) {
                        usage ("missing arg for -f");
                    } else {
                        char *oo = *++av;
                        if (strcmp (oo, "on") == 0 || strcmp (oo, "yes") == 0)
                            full_screen = true;
                        else if (strcmp (oo, "off") == 0 || strcmp (oo, "no") == 0)
                            full_screen = false;
                        else
                            usage ("-f requires on or off");
                        ac--;
                        fs_set = true;
                    }
                    break;
                case 'g':
                    init_iploc = true;
                    break;
                case 'h':                       // fallthru
                case '-':                       // in case --help
                    usage (NULL);
                    break;
                case 'i':
                    if (ac < 2)
                        usage ("missing IP for -i");
                    init_locip = *++av;
                    ac--;
                    break;
                case 'k':                       // fallthru
                case 'K':
                    skip_skip = true;
                    break;
                case 'u':
                    setup_now = true;
                    break;
                case 'l':
                    if (ac < 2)
                        usage ("missing longitude for -l");
                    setCenterLng(atoi(*++av));
                    cl_set = true;
                    ac--;
                    break;
                case 'm':
                    setDemoMode(true);
                    break;
                case 'n':
                    if (ac < 2)
                        usage ("missing timeout for -n");
                    liveweb_to = atoi(*++av);
                    if (liveweb_to <= 0)
                        usage ("-n timeout must be positive");
                    ac--;
                    break;
                case 'o':
                    diag_to_file = false;
                    break;
                case 'p':
                    if (ac < 2)
                        usage ("missing file name for -p");
                    pw_file = *++av;
                    ac--;
                    break;
                case 'q':
                    ignore_x11geom = true;
                    break;
                case 'r':
                    if (ac < 2)
                        usage ("missing R/O web port number for -r");
                    liveweb_ro_port = atoi(*++av);
                    ac--;
                    break;
                case 's':
                    if (ac < 2)
                        usage ("missing date/time for -s");
                    setUsrDateTime(*++av);
                    ac--;
                    break;
               case 'S': {
                        if (ac < 2)
                            usage ("missing software server for -S");
                        sw_host_buf = *++av;
                        software_host = sw_host_buf.c_str();
                        version_https=true;
                        ac--;
                    }
                    break;
                case 't':
                    if (ac < 2)
                        usage ("missing percentage for -t");
                    max_cpu_usage = atoi (*++av)/100.0F;
                    if (max_cpu_usage < 0.1F || max_cpu_usage>1)
                        usage ("-t percentage must be [10,100]");
                    ac--;
                    break;
                case 'T': {
                        if (ac < 2)
                            usage ("Missing timeout for -T");
                        uint8_t to = atoi(*++av);
                        if (to < 1 || to > 65)
                            usage ("-T must be [1,65]");
                        ac--;
                        set_timeout_s(to);
                    }
                    break;
                case 'v':
                    showVersion();
                    exit(0);
                    break;      // lint
                case 'w':
                    if (ac < 2)
                        usage ("missing R/W web port number for -w");
                    liveweb_rw_port = atoi(*++av);
                    ac--;
                    break;
                case 'x':
                    if (ac < 2)
                        usage ("missing max live web for -x");
                    max_lw = atoi(*++av);
                    if (max_lw < 1 || max_lw > liveweb_maxmax)
                        usage ("-x must be [1,%d]", liveweb_maxmax);
                    ac--;
                    break;
                case 'y':
                    want_kbcursor = true;
                    break;
    #if defined(_USE_FB0)
                case 'z':
                    fill_screen = true;
                    break;
    #endif
                default:
                    usage ("unknown option: %c", *s);
                }
            }
        }

        // if software host and back are different, get version from software host via https
        if (strcmp(backend_host,software_host) != 0)
            version_https=true;
        // initial checks
        if (ac > 0)
            usage ("extra args");
        if (init_iploc && init_locip)
            usage ("can not use both -g and -i");
        if (init_iploc && !skip_skip)
            usage ("-g requires -k");
        if (init_locip && !skip_skip)
            usage ("-i requires -k");
        if (cl_set && !skip_skip)
            usage ("-l requires -k");
        if (liveweb_rw_port != -1 && (liveweb_rw_port < 1 || liveweb_rw_port > 65535))
            usage ("-w port must be -1 or [1,65535]");
        if (liveweb_ro_port != -1 && (liveweb_ro_port < 1 || liveweb_ro_port > 65535))
            usage ("-r port must be -1 or [1,65535]");
        if (restful_port != -1 && (restful_port < 1 || restful_port > 65535))
            usage ("-e port must be -1 or [1,65355]");
        if (liveweb_rw_port > 0 && liveweb_ro_port > 0 && liveweb_rw_port == liveweb_ro_port)
            usage ("Live web R/W and R/O ports must not be equal: %d %d", liveweb_rw_port, liveweb_ro_port);
        if (liveweb_rw_port > 0 && restful_port > 0 && liveweb_rw_port == restful_port)
            usage ("Live web R/W and RESTful ports must not be equal: %d %d", liveweb_rw_port, restful_port);
        if (liveweb_ro_port > 0 && restful_port > 0 && liveweb_ro_port == restful_port)
            usage ("Live web R/O and RESTful ports must not be equal: %d %d", liveweb_ro_port, restful_port);

        // change liveweb_max if set here
        if (max_lw > 0)
            liveweb_max = max_lw;

        // prepare our working directory in our_dir
        mkAppDir (new_appdir);

        // redirect stdout to diag file unless requested not to
        if (diag_to_file)
            makeDiagFile();

        // set desired screen option if set
        if (fs_set)
            setX11FullScreen (full_screen);
}

/* Main HamClock entry point.
 */
int hamclock_main (int ac, char *av[])
{
    ++hamclock_run_count;

    // save our args for restart or remote update
    our_argv = av;

    // always want stdout immediate and allow for multiple processes writing
    fcntl (1, F_SETFL, fcntl (1, F_GETFL, 0) | O_APPEND);
    setbuf (stdout, NULL);

    // initialize extra defines
    initBuildVariables();

    // check args
    crackArgs (ac, av);

    // log args after cracking so they get into the proper diag file
    printf ("\nNew program args:\n");
    for (int i = 0; i < ac; i++)
        printf ("  argv[%d] = %s\n", i, av[i]);

    // log some sys info
    logSys();

    // log os release, if available
    logOS();

    // call Arduino setup one time
    printf ("Calling Arduino setup()\n");
    setup();

    // call Arduino loop forever
    // this loop by itself would run 100% CPU so offer a means to be a better citizen and throttle back
    printf ("Starting Arduino loop()\n");

    #define TVUSEC(tv0,tv1) (((tv1).tv_sec-(tv0).tv_sec)*1000000 + ((tv1).tv_usec-(tv0).tv_usec))

#if defined(_IS_WASM)
    // browser: no getrusage() to throttle with; the minimum idle cadence keeps the worker polite
    max_cpu_usage = 1;
#endif
    if (max_cpu_usage == 1) {

        // pure loop, but rest when loop() had nothing to do.
        for (;;) {
            if (hamclock_stop_requested)
                break;
            struct timeval tv0;
            gettimeofday (&tv0, NULL);
            loop();
            struct timeval tv1;
            gettimeofday (&tv1, NULL);
            int loop_us = TVUSEC(tv0, tv1);
            // a sweep draws one row per pass, so don't rest between rows
            if (loop_us < DEF_MIN_IDLE_LOOP_US && !mapSweepActive())
                usleep (IDLE_REST_US);
        }

    } else {

        // throttle by measuring cpu over a window of many loop() passes, not each pass: some kernels
        // count cpu time in whole ticks (eg 4 ms at HZ=250), far coarser than one idle pass.
        const int window_us = 1000000;  // measuring window, usecs
        const int min_sleep = 10000;    // sleep in chunks at least this long so short passes don't wake us thousands of times a second
        const int max_sleep = 50000;    // max sleep owed each loop, usecs
        float sleep_per_loop = 0;       // sleep owed for each loop() pass, usecs
        float owed_us = 0;              // sleep owed but not yet taken, usecs
        int n_loops = 0;                // loop() passes this window
        int slept_us = 0;               // time actually spent in usleep this window
        struct rusage ru0;
        getrusage (RUSAGE_SELF, &ru0);
        struct timeval tv0;
        gettimeofday (&tv0, NULL);

        for (;;) {

            if (hamclock_stop_requested)
                break;

            // Ardino loop
            struct timeval tvp;
            gettimeofday (&tvp, NULL);
            loop();
            n_loops++;
            owed_us += sleep_per_loop;

            struct timeval tv1;
            gettimeofday (&tv1, NULL);
            if (TVUSEC(tvp,tv1) < DEF_MIN_IDLE_LOOP_US && !mapSweepActive())
                owed_us = fmaxf (owed_us, IDLE_REST_US);
            if (owed_us >= min_sleep) {
                usleep ((useconds_t)owed_us);
                struct timeval ts;
                gettimeofday (&ts, NULL);
                int s_us = TVUSEC(tv1,ts);
                slept_us += s_us;
                owed_us = fmaxf (0, owed_us - s_us);
                tv1 = ts;
            }

            int et_us = TVUSEC(tv0,tv1);
            if (et_us < window_us)
                continue;

            // window complete: find cpu time used
            struct rusage ru1;
            getrusage (RUSAGE_SELF, &ru1);
            int cpu_us = TVUSEC(ru0.ru_utime,ru1.ru_utime) + TVUSEC(ru0.ru_stime,ru1.ru_stime);

            // owe each pass the sleep that would have held this window to max_cpu_usage
            int want_us = (int)(cpu_us/max_cpu_usage) - (et_us - slept_us);
            sleep_per_loop = want_us <= 0 ? 0 : fminf (max_sleep, (float)want_us/n_loops);

            // printf ("sleep/loop= %10g cpu= %10d et= %10d n= %6d %g\n", sleep_per_loop, cpu_us, et_us, n_loops, 100.0*cpu_us/et_us);

            // start next window
            ru0 = ru1;
            tv0 = tv1;
            n_loops = 0;
            slept_us = 0;
        }
    }
    return 0;
}

#if !defined(NO_MAIN)
/* Standard main entry point for standalone binaries */
int main (int ac, char *av[])
{
    return hamclock_main (ac, av);
}
#endif

