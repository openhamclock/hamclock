#include <utime.h>
#include <pthread.h>
#include <string>
#include <thread>
#include <vector>

#include "HamClock.h"



/* return whether the given file is at least the minimum size
 */
static bool fileSizeOk (const char *path, int min_size)
{
    struct stat sbuf;
    if (stat (path, &sbuf) < 0)
        Serial.printf ("Cache: size stat(%s) %s\n", path, strerror(errno));
    else if (sbuf.st_size < min_size)
        Serial.printf ("Cache: %s too small %ld < %d\n", path, (long)sbuf.st_size, min_size);
    else {
        const char *basename = strrchr (path, '/');
        if (basename)
            path = basename + 1;
        if (debugLevel (DEBUG_CACHE, 1))
            Serial.printf ("Cache: %s size ok: %ld >= %d\n", path, (long)sbuf.st_size, min_size);
        return (true);
    }
    return (false);
}

/* return whether the given file is no older than the given age in seconds
 * or CACHE_FOREVER means the files never expire.
 */
static bool fileAgeOk (const char *path, int max_age)
{
    if (max_age == CACHE_FOREVER)
        return (true);

    struct stat sbuf;
    if (stat (path, &sbuf) < 0)
        Serial.printf ("Cache: age stat(%s) %s\n", path, strerror(errno));
    else {
        int age = myNow() - sbuf.st_mtime;
        if (age > max_age)
            Serial.printf ("Cache: %s too old %d > %d\n", path, age, max_age);
        else {
            const char *basename = strrchr (path, '/');
            if (basename)
                path = basename + 1;
            if (debugLevel (DEBUG_CACHE, 1))
                Serial.printf ("Cache: %s age ok: %d <= %d\n", path, age, max_age);
            return (true);
        }
    }
    return (false);
}


/* download url from the backend into fn_path via a temp file named with tmp_prefix, using
 * If-Modified-Since when the existing file is at least min_size.
 * return whether fn_path is now fresh.
 * N.B. runs on both the main thread and the background thread so it must not draw.
 */
static bool downloadCacheFile (const char *fn_path, const char *tmp_prefix, const char *url, int min_size,
int to_ms)
{
    const char *fn = strrchr (fn_path, '/');
    fn = fn ? fn + 1 : fn_path;
    bool ok = false;

    WiFiClient cache_client;
    if (to_ms > 0)
        cache_client.setTimeout(to_ms);
    Serial.println (url);
    if (cache_client.connect(backend_host, backend_port)) {

        // check if local file exists and is of sufficient size to provide timestamp for conditional GET
        struct stat sbuf;
        time_t file_mtime = 0;
        if (stat (fn_path, &sbuf) == 0 && sbuf.st_size >= min_size)
            file_mtime = sbuf.st_mtime;

        // query web page with optional If-Modified-Since
        httpHCGET (cache_client, backend_host, url, file_mtime);

        // skip header and retrieve HTTP status; only the main thread may update remote_addr
        int http_status = 0;
        bool hdr_ok = onBGThread() ? httpSkipHeader (cache_client, &http_status, NULL, NULL, 0)
                                   : httpSkipHeader (cache_client, &http_status);
        if (!hdr_ok) {
            Serial.printf ("Cache: %s head short\n", url);
            goto out;
        }

        // if server returned 304 Not Modified, local file is still fresh
        if (http_status == 304) {
            if (utime (fn_path, NULL) < 0)
                Serial.printf ("Cache: utime(%s): %s\n", fn_path, strerror(errno));
            if (debugLevel (DEBUG_CACHE, 1))
                Serial.printf ("Cache: %s not modified (304)\n", fn);
            ok = true;
            goto out;
        }

        // start new temp file near first so it can be renamed
        char tmp_path[1000];
        snprintf (tmp_path, sizeof(tmp_path), "%.*s%s%s", (int)(fn - fn_path), fn_path, tmp_prefix, fn);
        FILE *fp = fopen (tmp_path, "w");
        if (!fp) {
            Serial.printf ("Cache: %s: %s\n", tmp_path, strerror(errno));
            goto out;
        }

        // friendly
        if (fchown (fileno(fp), getuid(), getgid()) < 0)
            Serial.printf ("Cache: chown(%s,%d,%d) %s\n", tmp_path, getuid(), getgid(), strerror(errno));

        // download
        char buf[1024];
        bool io_ok = true;
        while (io_ok && getTCPLine (cache_client, buf, sizeof(buf), NULL)) {
            if (fprintf (fp, "%s\n", buf) < 1) {
                io_ok = false;
                Serial.printf ("Cache: write(%s) %s\n", tmp_path, strerror(errno));
            }
        }
        fclose (fp);

        // tmp replaces fn_path if io and size ok
        if (io_ok && fileSizeOk (tmp_path, min_size)) {
            if (rename (tmp_path, fn_path) == 0) {
                Serial.printf ("Cache: fresh %s installed\n", fn);
                ok = true;
            } else
                Serial.printf ("Cache: rename(%s,%s) %s\n", tmp_path, fn_path, strerror(errno));
        }

        // clean up tmp
        if (access (tmp_path, F_OK) == 0) {
            if (unlink (tmp_path) < 0)
                Serial.printf ("Cache: unlink(%s): %s\n", tmp_path, strerror(errno));
        }
    }

  out:

    // insure socket is closed
    cache_client.stop();
    return (ok);
}

bool bgDownloadCacheFile (const char *fn_path, const char *url, int min_size, int to_ms)
{
    return (downloadCacheFile (fn_path, "bg.", url, min_size, to_ms));
}



/* background refresh.
 * the main thread draws, takes touches and serves the web, so a download on it freezes all of those.
 * each bgWant() records when the main thread wanted a file; the background thread learns each caller's
 * period from those times and refreshes the file shortly before the next want would find it stale.
 * so the backend sees the same downloads as before, they just happen off the main thread.
 */

struct BGEntry {
    std::string fn_path;                        // full path of local file
    std::string url;                            // backend url
    BGDownload dl;                              // how to download url into fn_path
    int max_age, min_size, to_ms;               // as for openCachedFile()
    time_t prev_want, last_want;                // last two times the main thread wanted it, time(NULL)
    time_t last_try;                            // last time we downloaded it, time(NULL)
    bool done;                                  // decided or refreshed since last_want
    bool force;                                 // refresh as soon as possible if stale
    bool force_now;                             // refresh as soon as possible regardless of age
};
static std::vector<BGEntry> bg_entries;
static pthread_mutex_t bg_lock = PTHREAD_MUTEX_INITIALIZER;
static thread_local bool on_bg_thread;
#define BG_RETRY_S 30                           // min secs between forced refreshes of one file
#define BG_SAME_WANT_S 10                       // wants this close together count as one

/* return whether we are running on the background refresh thread
 */
bool onBGThread (void)
{
    return (on_bg_thread);
}

/* pick the next entry to refresh, if any, and copy it to e.
 * call with bg_lock held.
 */
static bool bgPickEntry (time_t now, BGEntry &e)
{
    for (size_t i = 0; i < bg_entries.size(); i++) {
        BGEntry &b = bg_entries[i];
        struct stat sbuf;
        bool have = stat (b.fn_path.c_str(), &sbuf) == 0;
        if (b.force || b.force_now) {
            bool want = b.force_now || !have || now - sbuf.st_mtime > b.max_age;
            if (!want)
                b.force = false;
            else if (now - b.last_try >= BG_RETRY_S) {     // else keep the request until then
                b.force = b.force_now = false;
                b.done = true;
                b.last_try = now;
                e = b;
                return (true);
            }
        }
        if (b.done || b.last_want == 0)
            continue;
        // learn the period from the last two wants; after just one, guess the caller comes back at max_age
        long period = b.prev_want ? b.last_want - b.prev_want : b.max_age;
        time_t next_want = b.last_want + period;
        if (now > next_want + period && !b.force && !b.force_now) {
            bg_entries.erase (bg_entries.begin() + i--);        // caller stopped wanting it
            continue;
        }
        long lead = period/2 < 15 ? period/2 : 15;              // time to download before next want
        if (now < next_want - lead)
            continue;
        b.done = true;
        if (have && next_want + lead - sbuf.st_mtime <= b.max_age)
            continue;                           // will still be fresh at next want, with some slack
        b.force = b.force_now = false;          // this download answers any waiting request too
        b.last_try = now;
        e = b;
        return (true);
    }
    return (false);
}

static void *bgThread (void *)
{
    on_bg_thread = true;
    bool any = false;
    for (;;) {
        if (!any)
            sleep (1);                          // but go straight on while files are due
        any = false;
        if (hamclock_stop_requested)
            continue;
        BGEntry e;
        pthread_mutex_lock (&bg_lock);
        any = bgPickEntry (time(NULL), e);
        pthread_mutex_unlock (&bg_lock);
        if (any) {
            Serial.printf ("Cache: background refresh %s\n", e.url.c_str());
            (void) e.dl (e.fn_path.c_str(), e.url.c_str(), e.min_size, e.to_ms);
        }
    }
    return (NULL);
}

static void bgStart (void)
{
    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init (&attr);
    pthread_attr_setdetachstate (&attr, PTHREAD_CREATE_DETACHED);
    int e = pthread_create (&tid, &attr, bgThread, NULL);
    if (e)
        Serial.printf ("Cache: background thread: %s\n", strerror(e));
    pthread_attr_destroy (&attr);
}

/* note the main thread wants fn_path now, so the background thread can keep it fresh.
 * force: 0 no, 1 refresh soon if stale and already being looked after, 2 refresh soon regardless.
 * return whether fn_path had been wanted before, so the background thread was already looking after it.
 */
static bool bgNote (const char *fn_path, const char *url, BGDownload dl, int max_age, int min_size, int to_ms,
int force)
{

    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once (&once, bgStart);

    time_t now = time(NULL);
    pthread_mutex_lock (&bg_lock);
    BGEntry *b = NULL;
    for (BGEntry &x : bg_entries)
        if (x.fn_path == fn_path)
            b = &x;
    if (!b) {
        bg_entries.push_back (BGEntry());
        b = &bg_entries.back();
        b->fn_path = fn_path;
        b->prev_want = 0;
        b->last_want = 0;
        b->last_try = 0;
        b->force = false;
        b->force_now = false;
    }
    b->url = url;
    b->dl = dl;
    b->max_age = max_age;
    b->min_size = min_size;
    b->to_ms = to_ms;
    bool tracked = b->last_want != 0;
    if (now - b->last_want >= BG_SAME_WANT_S) {         // closer wants are one caller reading twice per update
        b->prev_want = b->last_want;
        b->last_want = now;
    }
    b->done = false;
    b->force = b->force || (force == 1 && tracked);
    b->force_now = b->force_now || force == 2;
    pthread_mutex_unlock (&bg_lock);

    return (tracked);
}

/* note the main thread wants fn_path now, so the background thread can keep it fresh.
 * if force, refresh it soon if stale, but only once the background thread is looking after it.
 * return whether the background thread was already looking after it; if not the caller should
 * download it itself.
 */
bool bgWant (const char *fn_path, const char *url, BGDownload dl, int max_age, int min_size, int to_ms,
bool force)
{
    if (max_age == CACHE_FOREVER)
        return (false);                         // never goes stale
    return (bgNote (fn_path, url, dl, max_age, min_size, to_ms, force ? 1 : 0));
}

/* have the background thread run dl to refresh fn_path from url soon, then about every max_age secs
 * if called that often. read the result with bgReadChanged().
 */
void bgFetchNow (const char *fn_path, const char *url, BGDownload dl, int max_age)
{
    (void) bgNote (fn_path, url, dl, max_age, 0, 0, 2);
}

/* run fn(args) now on its own thread to make what key names, for results the user is waiting to see: the
 * background thread above may be busy with other files, and downloading here would freeze the display.
 * call again with the same key if its files are still missing when job is no longer BGJ_BUSY.
 * return BGJ_BUSY if fn or an earlier request is running, else BGJ_FAILED if fn just ran for key in vain.
 * N.B. fn must not draw nor use anything the main thread might change.
 */
BGJobState bgJobRun (BGJob &job, const std::string &key, BGJobFn fn, const BGJobArgs &args)
{
    if (job.state != BGJ_BUSY) {
        bool tried = job.waiting && job.state != BGJ_IDLE && job.key == key;
        job.state = BGJ_IDLE;
        if (tried) {
            job.waiting = false;
            return (BGJ_FAILED);
        }
        job.key = key;
        job.state = BGJ_BUSY;
        std::thread ([&job, fn, args] {
            on_bg_thread = true;
            job.state = fn (args) ? BGJ_OK : BGJ_FAILED;
        }).detach();
    }
    job.waiting = true;
    return (BGJ_BUSY);
}

/* if fn_path was written at or after since and has changed since *mtime, return its contents in a
 * malloced string of at most max_len chars that the caller must free, and update *mtime.
 * else return NULL.
 */
char *bgReadChanged (const char *fn_path, time_t since, time_t *mtime, size_t max_len)
{
    struct stat sbuf;
    if (stat (fn_path, &sbuf) < 0 || sbuf.st_mtime < since || sbuf.st_mtime == *mtime)
        return (NULL);
    FILE *fp = fopen (fn_path, "r");
    if (!fp)
        return (NULL);
    char *buf = (char *) malloc (max_len + 1);
    if (buf) {
        size_t n = fread (buf, 1, max_len, fp);
        buf[n] = '\0';
        *mtime = sbuf.st_mtime;
    }
    fclose (fp);
    return (buf);
}

/* replace fn_path with text, atomically so a reader never sees it partly written.
 * return whether ok.
 */
bool bgWriteFile (const char *fn_path, const char *text)
{
    std::string tmp = std::string(fn_path) + ".bg";
    FILE *fp = fopen (tmp.c_str(), "w");
    if (!fp) {
        Serial.printf ("Cache: %s: %s\n", tmp.c_str(), strerror(errno));
        return (false);
    }
    bool ok = fputs (text, fp) >= 0;
    ok = fclose (fp) == 0 && ok;
    ok = ok && rename (tmp.c_str(), fn_path) == 0;
    if (!ok) {
        Serial.printf ("Cache: writing %s failed\n", fn_path);
        (void) unlink (tmp.c_str());
    }
    return (ok);
}

/* return an open FILE * to the local cached copy of url, downloading it if absent or older than max_age.
 * once the background thread is keeping the file fresh, one at most 2*max_age old is returned as is while
 * it catches up, so the main thread only waits on the network for a new, missing or long stale file.
 * if a download fails, a file large enough is returned however old. CACHE_FOREVER never expires.
 */
FILE *openCachedFile (const char *fn, const char *url, int max_age, int min_size, int to_ms)
{
    char fn_path[1000];
    snprintf (fn_path, sizeof(fn_path), "%s/%s", our_dir.c_str(), fn);

    // try local first
    FILE *fp = fopen (fn_path, "r");
    if (fp) {
        // file exists, now check the age and size
        if (fileSizeOk (fn_path, min_size)) {
            if (fileAgeOk (fn_path, max_age)) {
                // still good!
                (void) bgWant (fn_path, url, bgDownloadCacheFile, max_age, min_size, to_ms, false);
                return (fp);
            }
            if (fileAgeOk (fn_path, 2*max_age)
                    && bgWant (fn_path, url, bgDownloadCacheFile, max_age, min_size, to_ms, true)) {
                Serial.printf ("Cache: using stale %s while refreshing in background\n", fn);
                return (fp);
            }
            if (hostUnreachable (backend_host)) {
                // don't freeze trying to download now: any age beats nothing while the backend is down
                (void) bgWant (fn_path, url, bgDownloadCacheFile, max_age, min_size, to_ms, true);
                Serial.printf ("Cache: backend unreachable, using old %s\n", fn);
                return (fp);
            }
        }
        // open again after download
        fclose (fp);
        Serial.printf ("Cache: %s not suitable -- downloading %s\n", fn, url);
    } else
        Serial.printf ("Cache: %s not found -- downloading %s\n", fn, url);

    // download now
    updateClocks(false);
    (void) downloadCacheFile (fn_path, "x.", url, min_size, to_ms);
    (void) bgWant (fn_path, url, bgDownloadCacheFile, max_age, min_size, to_ms, false);

    // open again but now tolerate too old if must
    fp = fopen (fn_path, "r");
    if (fp && fileSizeOk (fn_path, min_size))
        return (fp);
    if (fp)
        fclose (fp);

    Serial.printf ("Cache: updating %s failed\n", fn);
    return (NULL);
}

/* read the next line from fp into line[] without its \r\n, like getTCPLine(), with optional length in *ll.
 * a line longer than line_len is truncated and the rest skipped.
 * return whether a line was read.
 */
bool getFileLine (FILE *fp, char line[], int line_len, uint16_t *ll)
{
    if (!fgets (line, line_len, fp))
        return (false);
    if (!strchr (line, '\n')) {
        int c;
        while ((c = getc (fp)) != EOF && c != '\n')
            continue;
    }
    chompString (line);
    if (ll)
        *ll = strlen (line);
    return (true);
}

/* remove files that contain the given string and older than the given age in seconds
 * return whether any where removed.
 */
bool cleanCache (const char *contains, int max_age)
{
    // just ignore if CACHE_FOREVER
    if (max_age == CACHE_FOREVER)
        return (true);

    // open our working directory
    DIR *dirp = opendir (our_dir.c_str());
    if (dirp == NULL) {
        Serial.printf ("Cache: %s: %s\n", our_dir.c_str(), strerror(errno));
        return (false);
    }

    // malloced list of malloced names to be removed (so we don't modify dir while scanning)
    typedef struct {
        char *ffn;                                  // malloced full file name
        char *bfn;                                  // malloced base name
        long age;                                   // age, seconds
    } RMFile;
    RMFile *rm_files = NULL;                        // malloced list
    int n_rm = 0;                                   // n in list

    // add matching files to rm_files
    const time_t now = myNow();
    struct dirent *dp;
    while ((dp = readdir(dirp)) != NULL) {
        if (strstr (dp->d_name, contains)) {
            // file name matches now check age
            char fpath[10000];
            struct stat sbuf;
            snprintf (fpath, sizeof(fpath), "%s/%s", our_dir.c_str(), dp->d_name);
            if (stat (fpath, &sbuf) < 0)
                Serial.printf ("Cache: %s: %s\n", fpath, strerror(errno));
            else {
                long age = now - sbuf.st_mtime;      // last modified time
                if (age > max_age) {
                    // add to list to be removed
                    rm_files = (RMFile *) realloc (rm_files, (n_rm+1)*sizeof(RMFile));
                    rm_files[n_rm].ffn = strdup (fpath);
                    rm_files[n_rm].bfn = strdup (dp->d_name);
                    rm_files[n_rm].age = age;
                    n_rm++;
                }
            }
        }
    }
    closedir (dirp);

    // remove files and clean up rm_files along the way
    bool rm_any = false;
    for (int i = 0; i < n_rm; i++) {
        RMFile &rmf = rm_files[i];
        if (unlink (rmf.ffn) == 0) {
            Serial.printf ("Cache: rm %s %ld > %d s old\n", rmf.bfn, rmf.age, max_age);
            rm_any = true;
        } else {
            Serial.printf ("Cache: unlink(%s): %s\n", rmf.ffn, strerror(errno));
        }
        free (rmf.ffn);
        free (rmf.bfn);
    }
    free (rm_files);

    // return whether any were removed
    return (rm_any);
}
