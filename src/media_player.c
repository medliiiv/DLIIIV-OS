#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <ctype.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <signal.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#endif

#ifndef _WIN32
static pid_t g_ff_pid = -1;
static int   g_ff_fd  = -1;

static void media_shell_quote(const char *src, char *dst, size_t cap) {
    size_t o = 0;
    if (o + 1 < cap) dst[o++] = '\'';
    for (size_t i = 0; src && src[i]; i++) {
        if (src[i] == '\'') {
            if (o + 4 >= cap) break;
            memcpy(dst + o, "'\\''", 4);
            o += 4;
        } else {
            if (o + 1 >= cap) break;
            dst[o++] = src[i];
        }
    }
    if (o + 1 < cap) dst[o++] = '\'';
    dst[o] = '\0';
}

/* Async background movie poster thumbnailer (never blocks Cinema UI) */
static pthread_t g_th_thread;
static bool      g_th_active = false;
static bool      g_th_done = false;
static int       g_th_idx = -1;
static int       g_th_next = 0;
static char      g_th_src[256];
static char      g_th_dst[256];
static pthread_mutex_t g_th_mtx = PTHREAD_MUTEX_INITIALIZER;

static void *movie_thumb_worker(void *arg) {
    (void)arg;
    char q_in[320], q_out[320], cmd[720];
    media_shell_quote(g_th_src, q_in, sizeof(q_in));
    media_shell_quote(g_th_dst, q_out, sizeof(q_out));
    snprintf(cmd, sizeof(cmd),
             "ffmpeg -y -v quiet -ss 00:00:05 -i %s -frames:v 1 -vf \"scale=360:-1\" %s 2>/dev/null",
             q_in, q_out);
    if (system(cmd) != 0) {}
    pthread_mutex_lock(&g_th_mtx);
    g_th_done = true;
    pthread_mutex_unlock(&g_th_mtx);
    return NULL;
}
#endif

static void trim_tail(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
}

static bool has_audio_ext(const char *fn) {
    const char *dot = strrchr(fn, '.');
    if (!dot) return false;
    return strcasecmp(dot, ".mp3") == 0 || strcasecmp(dot, ".flac") == 0 ||
           strcasecmp(dot, ".ogg") == 0 || strcasecmp(dot, ".opus") == 0 ||
           strcasecmp(dot, ".wav") == 0 || strcasecmp(dot, ".m4a") == 0 ||
           strcasecmp(dot, ".aac") == 0;
}

static bool has_video_ext(const char *fn) {
    const char *dot = strrchr(fn, '.');
    if (!dot) return false;
    return strcasecmp(dot, ".mp4") == 0 || strcasecmp(dot, ".mkv") == 0 ||
           strcasecmp(dot, ".avi") == 0 || strcasecmp(dot, ".mov") == 0 ||
           strcasecmp(dot, ".webm") == 0 || strcasecmp(dot, ".m4v") == 0 ||
           strcasecmp(dot, ".flv") == 0;
}

static bool file_ok(const char *p) {
#ifndef _WIN32
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
#else
    (void)p;
    return false;
#endif
}

static int cmp_lrc(const void *a, const void *b) {
    const LrcLine *la = (const LrcLine *)a;
    const LrcLine *lb = (const LrcLine *)b;
    if (la->time_sec < lb->time_sec) return -1;
    if (la->time_sec > lb->time_sec) return 1;
    return 0;
}

static void parse_lrc_file(const char *lrc_path, MediaState *ms) {
    ms->lrc_count = 0;
    if (!lrc_path || !lrc_path[0]) return;
    FILE *f = fopen(lrc_path, "r");
    if (!f) return;

    char line[512];
    while (fgets(line, sizeof(line), f) && ms->lrc_count < MAX_LRC_LINES) {
        trim_tail(line);
        const char *p = line;
        /* Skip UTF-8 BOM if present */
        if ((uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) p += 3;

        double times[8];
        int tcnt = 0;
        while (*p == '[') {
            const char *close = strchr(p + 1, ']');
            if (!close) break;
            int mm = 0;
            double ss = 0.0;
            if (isdigit((unsigned char)p[1]) && sscanf(p + 1, "%d:%lf", &mm, &ss) == 2) {
                if (tcnt < 8) times[tcnt++] = mm * 60.0 + ss;
            } else if (strncmp(p + 1, "ti:", 3) == 0 && ms->cur_track >= 0) {
                /* Optional LRC title metadata override */
            }
            p = close + 1;
        }
        while (*p == ' ' || *p == '\t') p++;
        if (tcnt > 0) {
            for (int k = 0; k < tcnt && ms->lrc_count < MAX_LRC_LINES; k++) {
                LrcLine *ll = &ms->lrc[ms->lrc_count++];
                ll->time_sec = times[k];
                snprintf(ll->text, sizeof(ll->text), "%s", *p ? p : "• • •");
            }
        }
    }
    fclose(f);
    if (ms->lrc_count > 1) {
        qsort(ms->lrc, (size_t)ms->lrc_count, sizeof(LrcLine), cmp_lrc);
    }
}

static void parse_stem(const char *path, char *dir, size_t dcap, char *stem, size_t scap) {
    const char *sl = strrchr(path, '/');
    if (sl) {
        size_t dl = (size_t)(sl - path);
        if (dl >= dcap) dl = dcap - 1;
        memcpy(dir, path, dl);
        dir[dl] = '\0';
        snprintf(stem, scap, "%s", sl + 1);
    } else {
        snprintf(dir, dcap, ".");
        snprintf(stem, scap, "%s", path);
    }
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';
}

static void scan_music_dir(MediaState *ms, const char *dir_path) {
#ifndef _WIN32
    DIR *dir = opendir(dir_path);
    if (!dir) return;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL && ms->track_count < MAX_TRACKS) {
        if (de->d_name[0] == '.') continue;
        if (!has_audio_ext(de->d_name)) continue;

        char full[256];
        snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        if (!file_ok(full)) continue;

        /* Deduplicate identical basename across /roms/BGM and /roms/bgmusic */
        bool dup = false;
        for (int i = 0; i < ms->track_count; i++) {
            const char *b1 = strrchr(ms->tracks[i].file_path, '/');
            b1 = b1 ? b1 + 1 : ms->tracks[i].file_path;
            if (strcmp(b1, de->d_name) == 0) { dup = true; break; }
        }
        if (dup) continue;

        MusicTrack *t = &ms->tracks[ms->track_count++];
        memset(t, 0, sizeof(*t));
        snprintf(t->file_path, sizeof(t->file_path), "%s", full);

        char dir[192], stem[128];
        parse_stem(full, dir, sizeof(dir), stem, sizeof(stem));

        /* Infer Artist - Title if named cleanly */
        char *sep = strstr(stem, " - ");
        if (sep) {
            *sep = '\0';
            snprintf(t->artist, sizeof(t->artist), "%s", stem);
            snprintf(t->title, sizeof(t->title), "%s", sep + 3);
        } else {
            snprintf(t->title, sizeof(t->title), "%s", stem);
            snprintf(t->artist, sizeof(t->artist), "Local Audio Library");
        }
        snprintf(t->album, sizeof(t->album), "DLIIIV Music");

        /* Check paired .lrc file */
        snprintf(t->lrc_path, sizeof(t->lrc_path), "%s/%s.lrc", dir, stem);
        if (file_ok(t->lrc_path)) {
            t->has_lrc = true;
        } else {
            snprintf(t->lrc_path, sizeof(t->lrc_path), "%s/lyrics/%s.lrc", dir, stem);
            if (file_ok(t->lrc_path)) t->has_lrc = true;
            else t->lrc_path[0] = '\0';
        }

        /* Check nearby cover art */
        const char *cexts[] = {"png", "jpg", "jpeg", NULL};
        for (int k = 0; cexts[k]; k++) {
            char cand[256];
            snprintf(cand, sizeof(cand), "%s/images/%s.%s", dir, stem, cexts[k]);
            if (file_ok(cand)) { snprintf(t->cover_path, sizeof(t->cover_path), "%s", cand); break; }
            snprintf(cand, sizeof(cand), "%s/%s.%s", dir, stem, cexts[k]);
            if (file_ok(cand)) { snprintf(t->cover_path, sizeof(t->cover_path), "%s", cand); break; }
        }
    }
    closedir(dir);
#else
    (void)ms; (void)dir_path;
#endif
}

static void scan_movie_dir(MediaState *ms, const char *dir_path) {
#ifndef _WIN32
    DIR *dir = opendir(dir_path);
    if (!dir) return;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL && ms->movie_count < MAX_MOVIES) {
        if (de->d_name[0] == '.') continue;
        if (!has_video_ext(de->d_name)) continue;

        char full[256];
        snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        if (!file_ok(full)) continue;

        bool dup = false;
        for (int i = 0; i < ms->movie_count; i++) {
            if (strcmp(ms->movies[i].file_path, full) == 0) { dup = true; break; }
        }
        if (dup) continue;

        MovieEntry *mv = &ms->movies[ms->movie_count++];
        memset(mv, 0, sizeof(*mv));
        snprintf(mv->file_path, sizeof(mv->file_path), "%s", full);

        char dir[192], stem[128];
        parse_stem(full, dir, sizeof(dir), stem, sizeof(stem));
        snprintf(mv->title, sizeof(mv->title), "%s", stem);

        /* Check sidecar subtitles */
        const char *sexts[] = {"srt", "ass", "vtt", NULL};
        for (int k = 0; sexts[k]; k++) {
            snprintf(mv->sub_path, sizeof(mv->sub_path), "%s/%s.%s", dir, stem, sexts[k]);
            if (file_ok(mv->sub_path)) { mv->has_sub = true; break; }
        }
        if (!mv->has_sub) mv->sub_path[0] = '\0';

        /* Check pre-cached poster thumbnail only during startup (missing thumbs are built lazily in Cinema view) */
        char tdir[220];
        snprintf(tdir, sizeof(tdir), "%s/.thumbs", dir);
        snprintf(mv->thumb_path, sizeof(mv->thumb_path), "%s/%s.jpg", tdir, stem);
        if (!file_ok(mv->thumb_path)) mv->thumb_path[0] = '\0';
    }
    closedir(dir);
#else
    (void)ms; (void)dir_path;
#endif
}

void media_ensure_next_movie_thumb(MediaState *ms) {
#ifndef _WIN32
    if (ms->movie_count <= 0) { g_th_next = 0; return; }

    if (g_th_active) {
        bool finished = false;
        pthread_mutex_lock(&g_th_mtx);
        finished = g_th_done;
        pthread_mutex_unlock(&g_th_mtx);
        if (!finished) return;

        pthread_join(g_th_thread, NULL);
        g_th_active = false;
        g_th_done = false;
        if (g_th_idx >= 0 && g_th_idx < ms->movie_count && file_ok(g_th_dst)) {
            ui_invalidate_image_tex(g_th_dst);
            snprintf(ms->movies[g_th_idx].thumb_path, sizeof(ms->movies[g_th_idx].thumb_path), "%s", g_th_dst);
        }
        g_th_idx = -1;
    }

    while (g_th_next < ms->movie_count) {
        int idx = g_th_next++;
        MovieEntry *mv = &ms->movies[idx];
        if (mv->thumb_path[0]) continue;
        char dir[192], stem[128], tdir[220], out[256];
        parse_stem(mv->file_path, dir, sizeof(dir), stem, sizeof(stem));
        snprintf(tdir, sizeof(tdir), "%s/.thumbs", dir);
        mkdir(tdir, 0755);
        snprintf(out, sizeof(out), "%s/%s.jpg", tdir, stem);
        if (file_ok(out)) {
            ui_invalidate_image_tex(out);
            snprintf(mv->thumb_path, sizeof(mv->thumb_path), "%s", out);
            continue;
        }
        g_th_idx = idx;
        g_th_done = false;
        snprintf(g_th_src, sizeof(g_th_src), "%s", mv->file_path);
        snprintf(g_th_dst, sizeof(g_th_dst), "%s", out);
        if (pthread_create(&g_th_thread, NULL, movie_thumb_worker, NULL) == 0) {
            g_th_active = true;
        }
        break;
    }
#else
    (void)ms;
#endif
}

void media_init(MediaState *ms) {
    memset(ms, 0, sizeof(*ms));
    ms->cur_track = -1;
}

#define MEDIA_CACHE_MAGIC   0x444C4D43u
#define MEDIA_CACHE_VERSION 1u

typedef struct {
    uint32_t magic;
    uint32_t version;
    int32_t  track_count;
    int32_t  movie_count;
    uint32_t track_sz;
    uint32_t movie_sz;
    uint64_t fingerprint;
} MediaCacheHdr;

static uint64_t compute_media_fingerprint(void) {
    static const char *dirs[] = {
        "/roms/music", "/roms2/music", "/roms/BGM", "/roms/bgmusic",
        "/roms/movies", "/roms2/movies", "/roms/videos", "/roms/mplayer", NULL
    };
    uint64_t h = 14695981039346656037ULL;
#ifndef _WIN32
    for (int i = 0; dirs[i]; i++) {
        struct stat st;
        uint64_t pair[2] = {0x517cc1b727220a95ULL, 0};
        if (stat(dirs[i], &st) == 0) {
            pair[0] = (uint64_t)st.st_mtime;
            pair[1] = (uint64_t)st.st_size;
        }
        const uint8_t *p = (const uint8_t *)pair;
        for (size_t b = 0; b < sizeof(pair); b++) {
            h ^= p[b];
            h *= 1099511628211ULL;
        }
    }
#else
    (void)dirs;
#endif
    return h;
}

bool media_load_cache(MediaState *ms) {
#ifdef _WIN32
    (void)ms;
    return false;
#else
    if (!ms) return false;
    char path[256];
    snprintf(path, sizeof(path), "%s/media_cache_v1.bin", DLIIIV_CONF_DIR);
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    MediaCacheHdr hdr;
    if (fread(&hdr, sizeof(hdr), 1, f) != 1 ||
        hdr.magic != MEDIA_CACHE_MAGIC || hdr.version != MEDIA_CACHE_VERSION ||
        hdr.track_sz != (uint32_t)sizeof(MusicTrack) ||
        hdr.movie_sz != (uint32_t)sizeof(MovieEntry) ||
        hdr.track_count < 0 || hdr.track_count > MAX_TRACKS ||
        hdr.movie_count < 0 || hdr.movie_count > MAX_MOVIES ||
        hdr.fingerprint != compute_media_fingerprint()) {
        fclose(f);
        return false;
    }
    if (hdr.track_count > 0 &&
        fread(ms->tracks, sizeof(MusicTrack), (size_t)hdr.track_count, f) != (size_t)hdr.track_count) {
        fclose(f);
        return false;
    }
    if (hdr.movie_count > 0 &&
        fread(ms->movies, sizeof(MovieEntry), (size_t)hdr.movie_count, f) != (size_t)hdr.movie_count) {
        ms->track_count = 0;
        fclose(f);
        return false;
    }
    fclose(f);
    ms->track_count = hdr.track_count;
    ms->movie_count = hdr.movie_count;
    if (ms->cur_track >= ms->track_count) ms->cur_track = -1;
    g_th_next = 0;
    return true;
#endif
}

void media_save_cache(const MediaState *ms) {
#ifndef _WIN32
    if (!ms) return;
    mkdir("/home/ark/.config", 0755);
    mkdir(DLIIIV_CONF_DIR, 0755);
    char dst[256], tmp[264];
    snprintf(dst, sizeof(dst), "%s/media_cache_v1.bin", DLIIIV_CONF_DIR);
    snprintf(tmp, sizeof(tmp), "%s/media_cache_v1.bin.tmp", DLIIIV_CONF_DIR);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;

    MediaCacheHdr hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = MEDIA_CACHE_MAGIC;
    hdr.version = MEDIA_CACHE_VERSION;
    hdr.track_count = ms->track_count;
    hdr.movie_count = ms->movie_count;
    hdr.track_sz = (uint32_t)sizeof(MusicTrack);
    hdr.movie_sz = (uint32_t)sizeof(MovieEntry);
    hdr.fingerprint = compute_media_fingerprint();

    bool ok = (fwrite(&hdr, sizeof(hdr), 1, f) == 1);
    if (ok && ms->track_count > 0) {
        ok = (fwrite(ms->tracks, sizeof(MusicTrack), (size_t)ms->track_count, f) == (size_t)ms->track_count);
    }
    if (ok && ms->movie_count > 0) {
        ok = (fwrite(ms->movies, sizeof(MovieEntry), (size_t)ms->movie_count, f) == (size_t)ms->movie_count);
    }
    if (fclose(f) != 0) ok = false;
    if (ok) rename(tmp, dst);
    else unlink(tmp);
#else
    (void)ms;
#endif
}

void media_scan(MediaState *ms) {
    ms->track_count = 0;
    ms->movie_count = 0;
#ifndef _WIN32
    g_th_next = 0;
#endif

    const char *mdirs[] = {"/roms/music", "/roms2/music", "/roms/BGM", "/roms/bgmusic", NULL};
    for (int i = 0; mdirs[i]; i++) scan_music_dir(ms, mdirs[i]);

    const char *vdirs[] = {"/roms/movies", "/roms2/movies", "/roms/videos", "/roms/mplayer", NULL};
    for (int i = 0; vdirs[i]; i++) scan_movie_dir(ms, vdirs[i]);
    if (ms->cur_track >= ms->track_count) ms->cur_track = -1;
    media_save_cache(ms);
}

static void kill_ffmpeg_pipe(void) {
#ifndef _WIN32
    if (g_ff_fd >= 0) { close(g_ff_fd); g_ff_fd = -1; }
    if (g_ff_pid > 0) {
        kill(g_ff_pid, SIGTERM);
        int st = 0;
        waitpid(g_ff_pid, &st, 0);
        g_ff_pid = -1;
    }
#endif
}

static void start_ffmpeg_at(MediaState *ms, int idx, double seek_sec) {
    kill_ffmpeg_pipe();
    ui_audio_clear();

    const MusicTrack *tr = &ms->tracks[idx];
#ifndef _WIN32
    int pfd[2];
    if (pipe(pfd) != 0) return;

    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { dup2(devnull, STDERR_FILENO); close(devnull); }

        char ss_buf[32];
        snprintf(ss_buf, sizeof(ss_buf), "%.2f", seek_sec > 0.0 ? seek_sec : 0.0);
        char *argv[] = {
            "ffmpeg", "-nostdin", "-v", "quiet",
            "-ss", ss_buf,
            "-i", (char *)tr->file_path,
            "-vn", "-f", "s16le", "-acodec", "pcm_s16le", "-ar", "44100", "-ac", "2", "-",
            NULL
        };
        execvp("ffmpeg", argv);
        _exit(127);
    }
    close(pfd[1]);
    int flags = fcntl(pfd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pfd[0], F_SETFL, flags | O_NONBLOCK);
    g_ff_pid = pid;
    g_ff_fd = pfd[0];
#else
    (void)seek_sec; (void)tr;
#endif
}

void media_play_track(MediaState *ms, int idx) {
    if (idx < 0 || idx >= ms->track_count) return;
    ms->cur_track = idx;
    ms->pos_sec = 0.0;
    ms->dur_sec = 180.0;
    ms->playing = true;
    ms->paused = false;
    MusicTrack *tr = &ms->tracks[idx];

#ifndef _WIN32
    /* Probe metadata & extract embedded art safely with shell single-quoting */
    char q_in[320], cmd[640], line[256];
    media_shell_quote(tr->file_path, q_in, sizeof(q_in));
    snprintf(cmd, sizeof(cmd),
             "ffprobe -v error -show_entries format=duration:format_tags=title,artist,album "
             "-of default=noprint_wrappers=1 %s 2>/dev/null", q_in);
    FILE *pf = popen(cmd, "r");
    if (pf) {
        while (fgets(line, sizeof(line), pf)) {
            trim_tail(line);
            if (strncmp(line, "duration=", 9) == 0) {
                double d = atof(line + 9);
                if (d > 1.0) ms->dur_sec = d;
            } else if (strncmp(line, "TAG:title=", 10) == 0 && line[10]) {
                snprintf(tr->title, sizeof(tr->title), "%s", line + 10);
            } else if (strncmp(line, "TAG:artist=", 11) == 0 && line[11]) {
                snprintf(tr->artist, sizeof(tr->artist), "%s", line + 11);
            } else if (strncmp(line, "TAG:album=", 10) == 0 && line[10]) {
                snprintf(tr->album, sizeof(tr->album), "%s", line + 10);
            }
        }
        pclose(pf);
    }

    if (!tr->cover_path[0]) {
        const char *tmp_art = "/tmp/dliiiv_album.jpg";
        unlink(tmp_art);
        snprintf(cmd, sizeof(cmd),
                 "ffmpeg -y -v quiet -i %s -an -vcodec mjpeg -vf \"scale=320:-1\" '%s' 2>/dev/null",
                 q_in, tmp_art);
        if (system(cmd) == 0 && file_ok(tmp_art)) {
            ui_invalidate_image_tex(tmp_art);
            snprintf(tr->cover_path, sizeof(tr->cover_path), "%s", tmp_art);
        }
    }
#endif

    parse_lrc_file(tr->lrc_path, ms);
    if (ui_audio_open(44100)) {
        ui_audio_pause(false);
        start_ffmpeg_at(ms, idx, 0.0);
    }
}

void media_toggle_pause(MediaState *ms) {
    if (!ms->playing) {
        if (ms->track_count > 0) media_play_track(ms, ms->cur_track >= 0 ? ms->cur_track : 0);
        return;
    }
    ms->paused = !ms->paused;
    ui_audio_pause(ms->paused);
}

void media_stop_music(MediaState *ms) {
    kill_ffmpeg_pipe();
    ui_audio_clear();
    ms->playing = false;
    ms->paused = false;
    ms->pos_sec = 0.0;
    memset(ms->spectrum, 0, sizeof(ms->spectrum));
}

void media_seek_rel(MediaState *ms, double delta_sec) {
    if (!ms->playing || ms->cur_track < 0) return;
    double np = ms->pos_sec + delta_sec;
    if (np < 0.0) np = 0.0;
    if (np > ms->dur_sec - 1.0) np = ms->dur_sec - 1.0;
    ms->pos_sec = np;
    start_ffmpeg_at(ms, ms->cur_track, np);
}

void media_next_track(MediaState *ms, int dir) {
    if (ms->track_count <= 0) return;
    int next = ms->cur_track;
    if (ms->shuffle && ms->track_count > 1) {
        next = (next + 1 + (rand() % (ms->track_count - 1))) % ms->track_count;
    } else {
        next = (next + dir + ms->track_count) % ms->track_count;
    }
    media_play_track(ms, next);
}

void media_tick(MediaState *ms, double dt_sec) {
    if (!ms->playing || ms->paused) {
        for (int b = 0; b < 28; b++) ms->spectrum[b] *= 0.85f;
        return;
    }

#ifndef _WIN32
    /* Pump decoded PCM frames up to ~0.35s buffer ahead (44100 * 4 = 176400 B/s) */
    uint32_t queued = ui_audio_queued_bytes();
    const uint32_t target_buf = 61440;
    int16_t pcm[2048];
    bool eof = false;

    while (g_ff_fd >= 0 && queued < target_buf) {
        ssize_t n = read(g_ff_fd, pcm, sizeof(pcm));
        if (n > 0) {
            ui_audio_queue(pcm, (uint32_t)n);
            queued += (uint32_t)n;

            /* Compute lightweight 28-band pseudo-spectrum from incoming stereo PCM */
            int frames = (int)(n / 4);
            float rms = 0.0f;
            float diff_e = 0.0f;
            int prev = 0;
            for (int i = 0; i < frames; i++) {
                int s = ((int)pcm[i * 2] + (int)pcm[i * 2 + 1]) >> 1;
                float fn = s / 32768.0f;
                rms += fn * fn;
                diff_e += fabsf((s - prev) / 32768.0f);
                prev = s;
            }
            if (frames > 0) {
                float energy = sqrtf(rms / frames) * 2.8f;
                float bright = (diff_e / frames) * 2.2f;
                for (int b = 0; b < 28; b++) {
                    float w = 1.0f - (float)b / 28.0f;
                    float band = energy * (0.4f + 0.6f * w) + bright * (1.0f - w);
                    float mod = 0.7f + 0.3f * sinf((float)ms->pos_sec * 5.0f + b * 0.65f);
                    float target = band * mod;
                    if (target > 1.0f) target = 1.0f;
                    if (target > ms->spectrum[b]) ms->spectrum[b] = target;
                }
            }
        } else if (n == 0) {
            eof = true;
            break;
        } else {
            if (errno != EAGAIN && errno != EWOULDBLOCK) eof = true;
            break;
        }
    }

    for (int b = 0; b < 28; b++) ms->spectrum[b] *= 0.92f;
    ms->pos_sec += dt_sec;

    if (eof && ui_audio_queued_bytes() < 2048) {
        media_next_track(ms, +1);
    }
#else
    (void)dt_sec;
#endif
}

int media_active_lrc_index(const MediaState *ms) {
    if (ms->lrc_count <= 0) return -1;
    int idx = 0;
    for (int i = 0; i < ms->lrc_count; i++) {
        if (ms->lrc[i].time_sec <= ms->pos_sec + 0.15) idx = i;
        else break;
    }
    return idx;
}

bool media_launch_movie(MediaState *ms, int idx, const RgbConfig *rgb_cfg) {
    if (idx < 0 || idx >= ms->movie_count) return false;
    media_stop_music(ms);
#ifndef _WIN32
    unlink(DLIIIV_POWER_REQ);
    const MovieEntry *mv = &ms->movies[idx];
    ui_suspend_video();

    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        char *argv[] = {
            "/usr/local/bin/mediaplayer.sh",
            (char *)mv->file_path,
            (char *)(mv->has_sub ? mv->sub_path : ""),
            NULL
        };
        execv("/usr/local/bin/mediaplayer.sh", argv);
        _exit(127);
    } else if (pid > 0) {
        FILE *af = fopen(DLIIIV_ACTIVE_GAME_INFO, "w");
        if (af) {
            fprintf(af, "pid=%d\npgid=%d\nkind=movie\nname=%s\n", (int)pid, (int)pid, mv->title);
            fclose(af);
            chmod(DLIIIV_ACTIVE_GAME_INFO, 0666);
        }
        int st = 0;
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
        unlink(DLIIIV_ACTIVE_GAME_INFO);
    }

    bool power_req = (access(DLIIIV_POWER_REQ, F_OK) == 0);
    if (power_req) unlink(DLIIIV_POWER_REQ);

    rgb_notify_daemon_reload(rgb_cfg);
    ui_resume_video();
    return power_req;
#else
    (void)rgb_cfg;
    return false;
#endif
}

void media_shutdown(MediaState *ms) {
    media_stop_music(ms);
#ifndef _WIN32
    if (g_th_active) {
        pthread_join(g_th_thread, NULL);
        g_th_active = false;
        g_th_done = false;
    }
#endif
}
