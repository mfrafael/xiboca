// ORION Media Center - the launch helper: a payload that starts a title.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A title cannot start while another app is in front: from inside Xiboca the
// system answers 0x8094000f. So Xiboca writes the title to start into
// /data/xiboca/launch-request.txt, sends this payload to the console's ELF
// loader (127.0.0.1:9021) and closes itself. The payload runs outside any
// app: it waits until no app is in front, then asks the system to start the
// title for the foreground user. ShadowMountPlus mounts the title on its way
// up, as it does for a launch from the home screen. Every step is appended to
// /data/xiboca/launch-helper.txt.
//
// The request: the title ID on the first line, then one line each of
//   <argument>                 an argument for the title (the system hands
//                              the RetroArch port none, but others may read them)
//   @install <staged>\t<file>  for this one start the title is to read
//                              <staged> (a file Xiboca wrote in /data/xiboca) as
//                              its <file> (RetroArch's args.txt and
//                              test-run.txt). The original is kept as
//                              <file>.orion-backup (or <file>.orion-absent
//                              marks that there was none), the staged copy is
//                              written readable by every app, and once the
//                              title has read it the original comes back
//                              (PS5SX2's disc-launch.txt: once it closes). The
//                              helper writes it because the title cannot read
//                              files Xiboca writes from inside its sandbox until
//                              it has repaired them, which is too late.
//   @notify <text>             a system notification once the title starts
//   @return <title ID>         when the title closes, start this one (Xiboca)
//   @record <id>\t<log>        when the title closes, append "<start> <end> <id>"
//                              (seconds since 1970) to <log>, a play-log.txt
//                              in Xiboca's folder: how long it was played
//
// The helper stays until the title closes when it has something to watch
// for, and ends at once otherwise.

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// The app's own folder.
#define STATE_DIR "/data/xiboca/"
#define REQUEST_PATH STATE_DIR "launch-request.txt"
#define FRESH_REQUEST_S 120     // a launch request older than this is a leftover
#define LOG_PATH STATE_DIR "launch-helper.txt"
#define WAIT_FOR_EXIT_MS 20000
#define WAIT_FOR_LAUNCH_MS 15000
#define WAIT_FOR_TITLE_MS 20000
#define TITLE_READS_MS 15000 // after it is up, before its files go back
#define REFUSED_GRACE_MS 8000 // a refused title that still comes up, within this
// The system's answer while the app before is still being torn down. Seen on
// players' consoles for web-based homebrew a second after Xiboca closed, and
// for the app itself the moment a game closed: asked
// again a moment later, it starts.
#define LAUNCH_BUSY 0x80940033
#define BUSY_RETRY_MS 12000
#define BUSY_STEP_MS 1000
#define GONE_FOR_MS 1000     // no app in front this long: the title has closed
// Asked the moment a game has closed, the system sometimes still refuses
// (LAUNCH_BUSY) and shows the player an error before the retry starts the
// app anyway: a moment more first, and the first ask is taken.
#define RETURN_PAUSE_MS 1500
#define POLL_MS 100
#define MAX_ARGUMENTS 16
#define MAX_INSTALLS 4
#define MAX_STAGED 4096 // bytes of one staged file

// The launch parameters as the PS5 homebrew loader passes them: only the
// user is filled in.
typedef struct launch_param
{
    uint32_t structsize;
    uint32_t user_id;
    uint32_t app_opt;
    uint64_t crash_report;
    uint32_t check_flag;
} launch_param_t;

// A system notification, as the payload SDK's hello_world sends one.
typedef struct notify_request
{
    char useless1[45];
    char message[3075];
} notify_request_t;

int sceSystemServiceGetAppIdOfRunningBigApp(void);
int sceSystemServiceLaunchApp(const char *title_id, char **argv, launch_param_t *param);
int sceUserServiceInitialize(void *params);
int sceUserServiceGetForegroundUser(int *user);
int sceKernelSendNotificationRequest(int device, notify_request_t *request, size_t size, int blocking);

static void say(const char *format, ...)
{
    char line[512];
    int length = snprintf(line, sizeof(line), "%lld  helper  ", (long long)time(NULL));
    va_list arguments;
    va_start(arguments, format);
    length += vsnprintf(line + length, sizeof(line) - (size_t)length - 1, format, arguments);
    va_end(arguments);
    if (length > (int)sizeof(line) - 2)
        length = (int)sizeof(line) - 2;
    line[length++] = '\n';
    // Plain appends, readable by everyone: the PC reads this file over FTP.
    int fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0)
        return;
    write(fd, line, (size_t)length);
    close(fd);
}

static void notify(const char *text)
{
    static notify_request_t request;
    memset(&request, 0, sizeof(request));
    strncpy(request.message, text, sizeof(request.message) - 1);
    const int result = sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
    say("notification \"%s\": 0x%08x", text, (unsigned)result);
}

static int ends_with(const char *text, const char *end)
{
    const size_t length = strlen(text);
    const size_t tail = strlen(end);
    return length > tail && strcmp(text + length - tail, end) == 0;
}

// PS5SX2's launch note: it deletes the note once read, after a jailbreak
// that can take ten seconds, so the note is put back only when it closes.
static const char *const kPs5sx2Note = "/data/PCSX2/logs/disc-launch.txt";

// Only args.txt, test-run.txt, orion-continue.cfg (RetroArch's settings for
// a Continue) and config/frontend.cfg (which earlier builds changed) of a
// title under /data/homebrew, and PS5SX2's launch note.
static int changeable(const char *path)
{
    if (strcmp(path, kPs5sx2Note) == 0)
        return 1;
    return strncmp(path, "/data/homebrew/", 15) == 0 && strstr(path, "..") == NULL &&
           strlen(path) <= 400 &&
           (ends_with(path, "/args.txt") || ends_with(path, "/test-run.txt") ||
            ends_with(path, "/orion-continue.cfg") || ends_with(path, "/config/frontend.cfg") ||
            ends_with(path, "/config/smb.cfg"));
}

// What the title reads again as it runs stays until it has closed: the note
// PS5SX2 takes, and the server a game of RetroArch's is read from.
static int lasts(const char *path)
{
    return strcmp(path, kPs5sx2Note) == 0 || ends_with(path, "/config/smb.cfg");
}

// Writes bytes as a file every app can read, whatever the umask.
static int write_shared(const char *path, const char *bytes, size_t size)
{
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return 0;
    const int whole = write(fd, bytes, size) == (ssize_t)size;
    fchmod(fd, 0666);
    close(fd);
    return whole;
}

// Up to size bytes of a file; -1 when it cannot be read.
static long read_up_to(const char *path, char *bytes, size_t size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return -1;
    const size_t got = fread(bytes, 1, size, file);
    fclose(file);
    return (long)got;
}

// One file changed for this start, and what this helper wrote there.
typedef struct installed
{
    const char *staged;
    const char *path;
    char bytes[MAX_STAGED];
    long size;
    int done;
} installed_t;

// Keeps the original of <path> aside and writes the staged copy in its
// place. A backup still there from an earlier start is the original: it stays.
static int install(installed_t *file)
{
    if (!changeable(file->path) || strncmp(file->staged, STATE_DIR, sizeof(STATE_DIR) - 1) != 0 ||
        strstr(file->staged, "..") != NULL)
    {
        say("not installing %s: not a file Xiboca changes", file->path);
        return 0;
    }
    file->size = read_up_to(file->staged, file->bytes, sizeof(file->bytes));
    if (file->size < 0)
    {
        say("cannot read %s", file->staged);
        return 0;
    }
    char backup[512];
    char absent[512];
    snprintf(backup, sizeof(backup), "%s.orion-backup", file->path);
    snprintf(absent, sizeof(absent), "%s.orion-absent", file->path);
    if (access(backup, F_OK) != 0 && access(absent, F_OK) != 0)
    {
        if (access(file->path, F_OK) == 0)
        {
            if (rename(file->path, backup) != 0)
            {
                say("could not keep %s aside", file->path);
                return 0;
            }
        }
        else if (!write_shared(absent, "", 0))
        {
            say("could not mark %s as new", file->path);
            return 0;
        }
    }
    if (!write_shared(file->path, file->bytes, (size_t)file->size))
    {
        say("could not write %s", file->path);
        return 0;
    }
    file->done = 1;
    say("installed %s (%ld bytes)", file->path, file->size);
    return 1;
}

// Puts back a file Xiboca changed for one start, unless a later start has
// written its own there since (Xiboca's copies carry a token of their start):
// that start puts it back itself.
static void restore(installed_t *file)
{
    if (!file->done)
        return;
    file->done = 0;
    static char now[MAX_STAGED];
    const long size = read_up_to(file->path, now, sizeof(now));
    if (size >= 0 && (size != file->size || memcmp(now, file->bytes, (size_t)size) != 0))
    {
        say("%s belongs to a later start now; leaving it", file->path);
        return;
    }
    char backup[512];
    char absent[512];
    snprintf(backup, sizeof(backup), "%s.orion-backup", file->path);
    snprintf(absent, sizeof(absent), "%s.orion-absent", file->path);
    if (access(backup, F_OK) == 0)
        say(rename(backup, file->path) == 0 ? "restored %s" : "could not restore %s",
            file->path);
    else if (access(absent, F_OK) == 0)
    {
        remove(file->path);
        remove(absent);
        say("removed %s (there was none before)", file->path);
    }
}

// One session in the play log Xiboca reads: "<start> <end> <id>".
static void record(const char *id, const char *log, long long from)
{
    if (id == NULL || log == NULL)
        return;
    if (strncmp(log, "/data/homebrew/", 15) != 0 || strstr(log, "..") != NULL ||
        !ends_with(log, "/play-log.txt") || strchr(id, ' ') != NULL || strlen(id) > 40)
    {
        say("not recording to %s", log);
        return;
    }
    const long long to = (long long)time(NULL);
    char line[128];
    const int length = snprintf(line, sizeof(line), "%lld %lld %s\n", from, to, id);
    const int fd = open(log, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0 || length <= 0)
    {
        say("could not record the session in %s", log);
        return;
    }
    write(fd, line, (size_t)length);
    fchmod(fd, 0666);
    close(fd);
    say("recorded %lld s of %s", to - from, id);
}

// Four capital letters and five digits.
static int is_title_id(const char *text)
{
    if (strlen(text) != 9)
        return 0;
    for (int i = 0; i < 4; ++i)
    {
        if (text[i] < 'A' || text[i] > 'Z')
            return 0;
    }
    for (int i = 4; i < 9; ++i)
    {
        if (text[i] < '0' || text[i] > '9')
            return 0;
    }
    return 1;
}

typedef struct launch_job
{
    char title[16];
    char *argv[MAX_ARGUMENTS + 1]; // NULL-terminated; argv[0] NULL when there are none
    launch_param_t param;
    volatile int done;
    volatile int result;
} launch_job_t;

// The launch request can block while the system brings the title up, so it
// runs on its own thread and the main one keeps the log going.
static void *launch_thread(void *argument)
{
    launch_job_t *job = (launch_job_t *)argument;
    job->result =
        sceSystemServiceLaunchApp(job->title, job->argv[0] != NULL ? job->argv : NULL, &job->param);
    job->done = 1;
    return NULL;
}

// Starts a title for the foreground user. A start the system takes answers
// the new app's ID (0x00002018 on a console), not 0; a refusal is a negative
// error code (0x8...). Returns the answer, or -1 when there was none in time.
static int launch(launch_job_t *job)
{
    int user = 0;
    if (sceUserServiceGetForegroundUser(&user) != 0)
        say("no foreground user; launching for user 0");
    job->param.user_id = (uint32_t)user;
    job->done = 0;
    job->result = 0;
    say("launching %s for user 0x%08x", job->title, (unsigned)user);
    pthread_t thread;
    if (pthread_create(&thread, NULL, launch_thread, job) != 0)
    {
        say("could not start the launch thread");
        return -1;
    }
    int waited = 0;
    for (; !job->done && waited < WAIT_FOR_LAUNCH_MS; waited += 100)
        usleep(100 * 1000);
    if (!job->done)
    {
        say("system has not answered after %d ms; the title may still be starting", waited);
        return -1;
    }
    say("system answered 0x%08x (%s)", (unsigned)job->result,
        job->result >= 0 ? "accepted" : "refused");
    return job->result;
}

// launch(), asked again while the system is busy closing the app before.
// Stops as soon as something is in front: a busy refusal has been followed
// by the title coming up by itself, and a second request then would not help.
static int launch_patiently(launch_job_t *job)
{
    int answer = launch(job);
    for (int waited = 0; (unsigned)answer == LAUNCH_BUSY && waited < BUSY_RETRY_MS;
         waited += BUSY_STEP_MS)
    {
        usleep(BUSY_STEP_MS * 1000);
        const int app = sceSystemServiceGetAppIdOfRunningBigApp();
        if (app > 0)
        {
            say("an app (0x%08x) came up while the system was busy", (unsigned)app);
            return app;
        }
        say("the system was busy; asking again after %d ms", waited + BUSY_STEP_MS);
        answer = launch(job);
    }
    return answer;
}

int main(void)
{
    // The helper may not remove Xiboca's request after reading it, so an old
    // one can still be there: only a fresh one is a launch.
    struct stat info;
    if (stat(REQUEST_PATH, &info) != 0)
    {
        say("no request at " REQUEST_PATH "; nothing to do");
        return 1;
    }
    const long long age = (long long)time(NULL) - (long long)info.st_mtime;
    if (age > FRESH_REQUEST_S)
    {
        say("the launch request is %lld s old: a leftover, not launching", age);
        return 1;
    }
    static char request[4096];
    memset(request, 0, sizeof(request));
    if (read_up_to(REQUEST_PATH, request, sizeof(request) - 1) < 0)
        return 1;
    // A request is used once.
    remove(REQUEST_PATH);
    static launch_job_t job;
    memset(&job, 0, sizeof(job));
    static installed_t files[MAX_INSTALLS];
    int file_count = 0;
    const char *note = NULL;
    const char *return_to = NULL;
    const char *record_id = NULL;
    const char *record_log = NULL;
    int line_number = 0;
    int arguments = 0;
    for (char *line = request; *line != '\0';)
    {
        char *end = strchr(line, '\n');
        if (end != NULL)
            *end = '\0';
        const size_t length = strlen(line);
        if (length > 0 && line[length - 1] == '\r')
            line[length - 1] = '\0';
        if (line[0] == '\0')
        {
            // blank lines say nothing
        }
        else if (line_number++ == 0)
        {
            if (strlen(line) >= sizeof(job.title) || !is_title_id(line))
            {
                say("request is not a title ID: \"%.20s\"", line);
                return 1;
            }
            strcpy(job.title, line);
        }
        else if (strncmp(line, "@install ", 9) == 0)
        {
            char *tab = strchr(line, '\t');
            if (tab != NULL && file_count < MAX_INSTALLS)
            {
                *tab = '\0';
                files[file_count].staged = line + 9;
                files[file_count++].path = tab + 1;
            }
        }
        else if (strncmp(line, "@notify ", 8) == 0)
            note = line + 8;
        else if (strncmp(line, "@return ", 8) == 0 && is_title_id(line + 8))
            return_to = line + 8;
        else if (strncmp(line, "@record ", 8) == 0 && strchr(line, '\t') != NULL)
        {
            char *tab = strchr(line, '\t');
            *tab = '\0';
            record_id = line + 8;
            record_log = tab + 1;
        }
        else if (arguments < MAX_ARGUMENTS)
            job.argv[arguments++] = line;
        if (end == NULL)
            break;
        line = end + 1;
    }
    if (job.title[0] == '\0')
    {
        say("empty request");
        return 1;
    }
    say("started for %s with %d argument(s)%s%s", job.title, arguments,
        return_to != NULL ? ", returning to " : "", return_to != NULL ? return_to : "");
    for (int i = 0; i < arguments; ++i)
        say("  argument %d: %s", i + 1, job.argv[i]);
    for (int i = 0; i < file_count; ++i)
        say("  %s is for this start only", files[i].path);

    // Xiboca closes itself after sending this payload; wait until no app is
    // in front before asking for the next one.
    int waited = 0;
    int app = sceSystemServiceGetAppIdOfRunningBigApp();
    for (; app > 0 && waited < WAIT_FOR_EXIT_MS; waited += 200)
    {
        usleep(200 * 1000);
        app = sceSystemServiceGetAppIdOfRunningBigApp();
    }
    if (app > 0)
    {
        say("an app (0x%08x) is still in front after %d ms; not launching", (unsigned)app, waited);
        return 1;
    }
    say("no app in front after %d ms", waited);
    for (int i = 0; i < file_count; ++i)
    {
        if (!install(&files[i]))
        {
            // Half a change is worse than none: put back what was done.
            for (int j = 0; j < i; ++j)
                restore(&files[j]);
            say("not launching: the title would not get what it needs");
            notify("Xiboca could not start that game");
            // Not left on the home screen: back to Xiboca, which asked.
            if (return_to != NULL)
            {
                static launch_job_t back;
                memset(&back, 0, sizeof(back));
                strcpy(back.title, return_to);
                launch_patiently(&back);
            }
            return 1;
        }
    }
    usleep(500 * 1000); // let the system finish tearing the last one down
    sceUserServiceInitialize(NULL);
    // -1: no answer yet (the title may still come up); below that, refused.
    // A refusal is not always the end: PS5SX2 has come up three seconds
    // after a 0x80940010. So it counts only once nothing has appeared.
    const int answer = launch_patiently(&job);
    if (answer < -1)
    {
        int late = 0;
        for (; sceSystemServiceGetAppIdOfRunningBigApp() <= 0 && late < REFUSED_GRACE_MS;
             late += POLL_MS)
            usleep(POLL_MS * 1000);
        if (sceSystemServiceGetAppIdOfRunningBigApp() > 0)
            say("the title came up %d ms after the refusal; carrying on", late);
        else
        {
            for (int i = 0; i < file_count; ++i)
                restore(&files[i]);
            char said[160];
            snprintf(said, sizeof(said), "The system did not start %s (0x%08x)", job.title,
                     (unsigned)answer);
            notify(said);
            // Not left on the home screen: back to Xiboca, which asked.
            if (return_to != NULL)
            {
                static launch_job_t back;
                memset(&back, 0, sizeof(back));
                strcpy(back.title, return_to);
                launch_patiently(&back);
            }
            return 1;
        }
    }

    // Wait for the title to be in front.
    for (waited = 0; sceSystemServiceGetAppIdOfRunningBigApp() <= 0 && waited < WAIT_FOR_TITLE_MS;
         waited += POLL_MS)
        usleep(POLL_MS * 1000);
    int title_app = sceSystemServiceGetAppIdOfRunningBigApp();
    const long long played_from = (long long)time(NULL);
    say("the title is in front after %d ms (app 0x%08x)", waited, (unsigned)title_app);
    if (note != NULL && title_app > 0)
        notify(note);

    // Then watch it: put its files back once it has read them, and notice
    // when it closes.
    int elapsed = 0;
    int gone = 0;
    int restored = file_count == 0;
    int note_out = 0;
    for (int i = 0; i < file_count; ++i)
        note_out |= strcmp(files[i].path, kPs5sx2Note) == 0;
    const int watching =
        (return_to != NULL || record_id != NULL || note_out) && title_app > 0;
    while (!restored || watching)
    {
        usleep(POLL_MS * 1000);
        // Counted only until the files are back: a game left open for weeks
        // would run an int of milliseconds over.
        if (!restored)
            elapsed += POLL_MS;
        if (!restored && elapsed >= TITLE_READS_MS)
        {
            for (int i = 0; i < file_count; ++i)
            {
                if (!lasts(files[i].path))
                    restore(&files[i]);
            }
            restored = 1;
        }
        if (!watching)
            continue;
        const int now = sceSystemServiceGetAppIdOfRunningBigApp();
        if (now == title_app)
        {
            gone = 0;
            continue;
        }
        if (now > 0)
        {
            // The player started something else: not ours to follow.
            say("another app (0x%08x) is in front; not returning", (unsigned)now);
            record(record_id, record_log, played_from);
            break;
        }
        gone += POLL_MS;
        if (gone < GONE_FOR_MS)
            continue;
        say("the title has closed");
        record(record_id, record_log, played_from);
        if (return_to != NULL)
        {
            static launch_job_t back;
            memset(&back, 0, sizeof(back));
            strcpy(back.title, return_to);
            usleep(RETURN_PAUSE_MS * 1000);
            launch_patiently(&back);
        }
        break;
    }
    // restore() skips what is already back, so this catches the note too.
    for (int i = 0; i < file_count; ++i)
        restore(&files[i]);
    say("done");
    return 0;
}
