#define _GNU_SOURCE
#include "dliiiv.h"
#include "systems_table.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#endif

static void ensure_conf_dir(void) {
#ifndef _WIN32
    mkdir("/home/ark/.config", 0755);
    mkdir(DLIIIV_CONF_DIR, 0755);
#endif
}

static void xml_unescape_len(const char *src, size_t len, char *dst, size_t cap) {
    size_t i = 0;
    const char *end = src + len;
    while (src < end && i + 1 < cap) {
        if (*src == '&') {
            size_t rem = (size_t)(end - src);
            if (rem >= 5 && strncmp(src, "&amp;", 5) == 0)  { dst[i++] = '&'; src += 5; continue; }
            if (rem >= 4 && strncmp(src, "&lt;", 4) == 0)   { dst[i++] = '<'; src += 4; continue; }
            if (rem >= 4 && strncmp(src, "&gt;", 4) == 0)   { dst[i++] = '>'; src += 4; continue; }
            if (rem >= 6 && strncmp(src, "&quot;", 6) == 0) { dst[i++] = '"'; src += 6; continue; }
            if (rem >= 6 && strncmp(src, "&apos;", 6) == 0) { dst[i++] = '\''; src += 6; continue; }
            if (rem >= 5 && strncmp(src, "&#39;", 5) == 0)  { dst[i++] = '\''; src += 5; continue; }
        }
        char ch = *src++;
        if (ch == '\r' || ch == '\n' || ch == '\t') ch = ' ';
        dst[i++] = ch;
    }
    dst[i] = '\0';
}

static const char *find_bounded(const char *hay, const char *hay_end, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0 || (size_t)(hay_end - hay) < nlen) return NULL;
    const char *last = hay_end - nlen;
    for (const char *p = hay; p <= last; p++) {
        if (*p == *needle && memcmp(p, needle, nlen) == 0) return p;
    }
    return NULL;
}

static void extract_xml_tag_range(const char *blk_s, const char *blk_e, const char *tag, char *out, size_t cap) {
    out[0] = '\0';
    char open_t[48], close_t[48];
    snprintf(open_t, sizeof(open_t), "<%s>", tag);
    snprintf(close_t, sizeof(close_t), "</%s>", tag);
    const char *s = find_bounded(blk_s, blk_e, open_t);
    if (!s) return;
    s += strlen(open_t);
    const char *e = find_bounded(s, blk_e, close_t);
    if (!e || e <= s) return;
    xml_unescape_len(s, (size_t)(e - s), out, cap);
    size_t n = strlen(out);
    while (n > 0 && out[n - 1] == ' ') out[--n] = '\0';
}

static void join_rom_rel(const char *base_dir, const char *rel, char *out, size_t cap) {
    if (!rel || !rel[0]) { out[0] = '\0'; return; }
    if (rel[0] == '/') {
        snprintf(out, cap, "%s", rel);
        return;
    }
    const char *p = rel;
    if (p[0] == '.' && (p[1] == '/' || p[1] == '\\')) p += 2;
    size_t bl = strlen(base_dir);
    while (bl > 0 && base_dir[bl - 1] == '/') bl--;
    snprintf(out, cap, "%.*s/%s", (int)bl, base_dir, p);
}

static bool ext_matches(const char *filename, const char *exts_space_sep) {
    if (!filename || !exts_space_sep || !exts_space_sep[0]) return false;
    const char *dot = strrchr(filename, '.');
    if (!dot) return false;
    char low_ext[24];
    int n = 0;
    for (int i = 0; dot[i] && n < (int)sizeof(low_ext) - 1; i++) {
        low_ext[n++] = (char)tolower((unsigned char)dot[i]);
    }
    low_ext[n] = '\0';

    const char *p = exts_space_sep;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *q = p;
        while (*q && *q != ' ' && *q != '\t') q++;
        size_t tok_len = (size_t)(q - p);
        if (tok_len < sizeof(low_ext)) {
            char tok[24];
            for (size_t i = 0; i < tok_len; i++) tok[i] = (char)tolower((unsigned char)p[i]);
            tok[tok_len] = '\0';
            if (strcmp(low_ext, tok) == 0) return true;
        }
        p = q;
    }
    return false;
}

static void clean_title_from_filename(const char *fn, char *out, size_t cap) {
    const char *base = strrchr(fn, '/');
    base = base ? base + 1 : fn;
    snprintf(out, cap, "%s", base);
    char *dot = strrchr(out, '.');
    if (dot) *dot = '\0';
}

static void add_game(GameLibrary *lib, const GameEntry *g) {
    if (lib->game_count >= MAX_GAMES) return;
    if (lib->game_count >= lib->game_cap) {
        int nc = lib->game_cap ? lib->game_cap * 2 : 512;
        if (nc > MAX_GAMES) nc = MAX_GAMES;
        GameEntry *ng = (GameEntry *)realloc(lib->games, (size_t)nc * sizeof(GameEntry));
        if (!ng) return;
        lib->games = ng;
        lib->game_cap = nc;
    }
    lib->games[lib->game_count++] = *g;
}

static int cmp_game_name(const void *a, const void *b) {
    const GameEntry *ga = (const GameEntry *)a;
    const GameEntry *gb = (const GameEntry *)b;
    return strcasecmp(ga->name, gb->name);
}

static int cmp_game_fav_first(const void *a, const void *b) {
    const GameEntry *ga = (const GameEntry *)a;
    const GameEntry *gb = (const GameEntry *)b;
    if (ga->favorite != gb->favorite) return ga->favorite ? -1 : 1;
    return strcasecmp(ga->name, gb->name);
}

static int cmp_sys_priority(const char *id) {
    if (strcmp(id, "ports") == 0)     return 1;
    if (strcmp(id, "ppsspp") == 0 || strcmp(id, "psp") == 0) return 2;
    if (strcmp(id, "psx") == 0)       return 3;
    if (strcmp(id, "n64") == 0)       return 4;
    if (strcmp(id, "dreamcast") == 0) return 5;
    if (strcmp(id, "nds") == 0)       return 6;
    if (strcmp(id, "gba") == 0)       return 7;
    if (strcmp(id, "snes") == 0)      return 8;
    if (strcmp(id, "nes") == 0)       return 9;
    if (strcmp(id, "megadrive") == 0) return 10;
    if (strcmp(id, "genesis") == 0)   return 11;
    if (strcmp(id, "gbc") == 0)       return 12;
    if (strcmp(id, "gb") == 0)        return 13;
    if (strcmp(id, "arcade") == 0)    return 14;
    if (strcmp(id, "fbneo") == 0)     return 15;
    if (strcmp(id, "mame") == 0)      return 16;
    if (strcmp(id, "cps1") == 0)      return 17;
    if (strcmp(id, "cps2") == 0)      return 18;
    if (strcmp(id, "cps3") == 0)      return 19;
    return 50;
}

void lib_init(GameLibrary *lib) {
    memset(lib, 0, sizeof(*lib));
    lib->port_sys_idx = -1;
    lib->vis_sys_cached = -1;
    lib->vis_gen = 1;
    lib->vis_idx = (int *)malloc((size_t)MAX_GAMES * sizeof(int));
}

void lib_free(GameLibrary *lib) {
    free(lib->games);
    lib->games = NULL;
    free(lib->vis_idx);
    lib->vis_idx = NULL;
    lib->game_count = 0;
    lib->game_cap = 0;
}

static bool is_media_or_ignored_sys(const char *name, const char *path) {
    if (strcmp(name, "movies") == 0 || strcmp(name, "videos") == 0 || strcmp(name, "mplayer") == 0) return true;
    if (strcmp(name, "music") == 0 || strcmp(name, "bgmusic") == 0 || strcmp(name, "BGM") == 0) return true;
    if (strstr(path, "retropie") != NULL || strstr(path, "retroarch") != NULL) return true;
    return false;
}

static bool file_exists_nonempty(const char *p) {
#ifndef _WIN32
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
#else
    (void)p;
    return false;
#endif
}

static void find_fallback_image(const char *rom_dir, const char *rom_path, bool is_ports, char *out, size_t cap) {
    out[0] = '\0';
    char stem[128];
    clean_title_from_filename(rom_path, stem, sizeof(stem));

    size_t bl = strlen(rom_dir);
    while (bl > 0 && rom_dir[bl - 1] == '/') bl--;

    const char *exts[] = {"png", "jpg", "jpeg", NULL};
    const char *subdirs[] = {"images", "downloaded_images", "media/images", "covers", "image", "snap", NULL};
    for (int s = 0; subdirs[s]; s++) {
        for (int i = 0; exts[i]; i++) {
            snprintf(out, cap, "%.*s/%s/%s.%s", (int)bl, rom_dir, subdirs[s], stem, exts[i]);
            if (file_exists_nonempty(out)) return;
            if (s == 0) {
                snprintf(out, cap, "%.*s/images/%s-image.%s", (int)bl, rom_dir, stem, exts[i]);
                if (file_exists_nonempty(out)) return;
            }
        }
    }

    if (is_ports) {
        /* Inspect gamelist/cover hints or lowercased folder inside /roms/ports/<slug>/cover.png */
        char slug[96] = {0};
        int j = 0;
        for (int i = 0; stem[i] && j < (int)sizeof(slug) - 1; i++) {
            unsigned char ch = (unsigned char)stem[i];
            if (isalnum(ch)) slug[j++] = (char)tolower(ch);
        }
        if (slug[0]) {
            snprintf(out, cap, "%.*s/%s/cover.png", (int)bl, rom_dir, slug);
            if (file_exists_nonempty(out)) return;
            snprintf(out, cap, "%.*s/%s/screenshot.png", (int)bl, rom_dir, slug);
            if (file_exists_nonempty(out)) return;
            snprintf(out, cap, "%.*s/%s/screenshot.jpg", (int)bl, rom_dir, slug);
            if (file_exists_nonempty(out)) return;
        }
    }
    out[0] = '\0';
}

static void load_favorites_and_recents(GameLibrary *lib) {
    ensure_conf_dir();
    char path[256];
    snprintf(path, sizeof(path), "%s/favorites.txt", DLIIIV_CONF_DIR);
    FILE *ff = fopen(path, "r");
    if (ff) {
        char line[256];
        while (fgets(line, sizeof(line), ff)) {
            char *nl = strpbrk(line, "\r\n");
            if (nl) *nl = '\0';
            if (!line[0]) continue;
            for (int i = 0; i < lib->game_count; i++) {
                if (strcmp(lib->games[i].rom_path, line) == 0) {
                    lib->games[i].favorite = true;
                }
            }
        }
        fclose(ff);
    }

    if (lib->sort_fav_first) {
        for (int s = 0; s < lib->sys_count; s++) {
            int f0 = lib->systems[s].first_game;
            int cnt = lib->systems[s].game_count;
            if (cnt > 1) qsort(&lib->games[f0], (size_t)cnt, sizeof(GameEntry), cmp_game_fav_first);
        }
    }

    lib->recent_count = 0;
    snprintf(path, sizeof(path), "%s/recents.txt", DLIIIV_CONF_DIR);
    FILE *rf = fopen(path, "r");
    if (rf) {
        char line[256];
        while (fgets(line, sizeof(line), rf) && lib->recent_count < 24) {
            char *nl = strpbrk(line, "\r\n");
            if (nl) *nl = '\0';
            if (!line[0]) continue;
            for (int i = 0; i < lib->game_count; i++) {
                if (strcmp(lib->games[i].rom_path, line) == 0) {
                    lib->recents[lib->recent_count++] = i;
                    break;
                }
            }
        }
        fclose(rf);
    }
}

static void save_favorites(const GameLibrary *lib) {
#ifdef _WIN32
    (void)lib;
#else
    ensure_conf_dir();
    char path[256];
    snprintf(path, sizeof(path), "%s/favorites.txt", DLIIIV_CONF_DIR);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < lib->game_count; i++) {
        if (lib->games[i].favorite) fprintf(f, "%s\n", lib->games[i].rom_path);
    }
    fclose(f);
#endif
}

static void save_recents(const GameLibrary *lib) {
#ifdef _WIN32
    (void)lib;
#else
    ensure_conf_dir();
    char path[256];
    snprintf(path, sizeof(path), "%s/recents.txt", DLIIIV_CONF_DIR);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < lib->recent_count; i++) {
        int gi = lib->recents[i];
        if (gi >= 0 && gi < lib->game_count) fprintf(f, "%s\n", lib->games[gi].rom_path);
    }
    fclose(f);
#endif
}

void lib_toggle_favorite(GameLibrary *lib, int game_idx) {
    if (game_idx < 0 || game_idx >= lib->game_count) return;
    lib->games[game_idx].favorite = !lib->games[game_idx].favorite;
    lib->vis_sys_cached = -1;
    lib->vis_gen++;
    save_favorites(lib);
}

int lib_get_visible(GameLibrary *lib, int sys_idx, bool fav_only) {
    if (!lib || !lib->vis_idx || sys_idx < 0 || sys_idx >= lib->sys_count) return 0;
    if (lib->vis_sys_cached == sys_idx && lib->vis_fav_cached == fav_only) {
        return lib->vis_count;
    }
    const SystemEntry *cs = &lib->systems[sys_idx];
    int vn = 0;
    for (int i = 0; i < cs->game_count && vn < MAX_GAMES; i++) {
        int gi = cs->first_game + i;
        if (fav_only && !lib->games[gi].favorite) continue;
        lib->vis_idx[vn++] = gi;
    }
    lib->vis_count = vn;
    lib->vis_sys_cached = sys_idx;
    lib->vis_fav_cached = fav_only;
    return vn;
}

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static void scan_one_system(GameLibrary *lib, int sys_idx) {
#ifndef _WIN32
    SystemEntry *sys = &lib->systems[sys_idx];
    sys->first_game = lib->game_count;
    sys->game_count = 0;
    bool is_ports = (strcmp(sys->id, "ports") == 0);
    bool is_tools = (strcmp(sys->id, "tools") == 0);

    /* 1. Read gamelist.xml with zero per-game heap allocations (up to 32 MB) */
    char gl_path[300];
    size_t dl = strlen(sys->rom_dir);
    while (dl > 0 && sys->rom_dir[dl - 1] == '/') dl--;
    snprintf(gl_path, sizeof(gl_path), "%.*s/gamelist.xml", (int)dl, sys->rom_dir);

    FILE *gf = fopen(gl_path, "rb");
    if (gf) {
        fseek(gf, 0, SEEK_END);
        long sz = ftell(gf);
        fseek(gf, 0, SEEK_SET);
        if (sz > 0 && sz < 32 * 1024 * 1024) {
            char *xml = (char *)malloc((size_t)sz + 1);
            if (xml) {
                size_t got = fread(xml, 1, (size_t)sz, gf);
                xml[got] = '\0';
                const char *cur = xml;
                while ((cur = strstr(cur, "<game>")) != NULL) {
                    const char *end = strstr(cur, "</game>");
                    if (!end) break;

                    char rel_p[256], abs_p[256];
                    extract_xml_tag_range(cur, end, "path", rel_p, sizeof(rel_p));
                    join_rom_rel(sys->rom_dir, rel_p, abs_p, sizeof(abs_p));

                    if (abs_p[0] && strstr(abs_p, "_uninstalled") == NULL && file_exists_nonempty(abs_p)) {
                        GameEntry ge;
                        memset(&ge, 0, sizeof(ge));
                        ge.sys_idx = sys_idx;
                        snprintf(ge.sys_id, sizeof(ge.sys_id), "%s", sys->id);
                        snprintf(ge.rom_path, sizeof(ge.rom_path), "%s", abs_p);

                        extract_xml_tag_range(cur, end, "name", ge.name, sizeof(ge.name));
                        if (!ge.name[0]) clean_title_from_filename(abs_p, ge.name, sizeof(ge.name));

                        char rel_img[256];
                        extract_xml_tag_range(cur, end, "image", rel_img, sizeof(rel_img));
                        if (!rel_img[0]) extract_xml_tag_range(cur, end, "thumbnail", rel_img, sizeof(rel_img));
                        join_rom_rel(sys->rom_dir, rel_img, ge.img_path, sizeof(ge.img_path));
                        if (!ge.img_path[0] || !file_exists_nonempty(ge.img_path)) {
                            find_fallback_image(sys->rom_dir, abs_p, is_ports, ge.img_path, sizeof(ge.img_path));
                        }

                        extract_xml_tag_range(cur, end, "desc", ge.desc, sizeof(ge.desc));
                        extract_xml_tag_range(cur, end, "developer", ge.developer, sizeof(ge.developer));
                        extract_xml_tag_range(cur, end, "genre", ge.genre, sizeof(ge.genre));

                        char rdate[32];
                        extract_xml_tag_range(cur, end, "releasedate", rdate, sizeof(rdate));
                        if (strlen(rdate) >= 4) snprintf(ge.year, sizeof(ge.year), "%.4s", rdate);

                        char rat[16], fav[8], pcnt[16];
                        extract_xml_tag_range(cur, end, "rating", rat, sizeof(rat));
                        ge.rating = rat[0] ? (float)atof(rat) : 0.0f;
                        extract_xml_tag_range(cur, end, "favorite", fav, sizeof(fav));
                        ge.favorite = (strcasecmp(fav, "true") == 0);
                        extract_xml_tag_range(cur, end, "playcount", pcnt, sizeof(pcnt));
                        ge.playcount = pcnt[0] ? atoi(pcnt) : 0;

                        add_game(lib, &ge);
                    }
                    cur = end + 7;
                }
                free(xml);
            }
        }
        fclose(gf);
    }

    /* Build sorted O(log N) lookup table of XML paths before directory fallback scan */
    int xml_cnt = lib->game_count - sys->first_game;
    const char **seen_paths = NULL;
    if (xml_cnt > 0) {
        seen_paths = (const char **)malloc((size_t)xml_cnt * sizeof(char *));
        if (seen_paths) {
            for (int i = 0; i < xml_cnt; i++) seen_paths[i] = lib->games[sys->first_game + i].rom_path;
            qsort(seen_paths, (size_t)xml_cnt, sizeof(char *), cmp_str_ptr);
        }
    }

    /* 2. Directory fallback scan for any files missing from gamelist.xml */
    DIR *dir = opendir(sys->rom_dir);
    if (dir) {
        struct dirent *de;
        while ((de = readdir(dir)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (!ext_matches(de->d_name, sys->exts)) continue;
            if (is_ports && strcmp(de->d_name, "PortMaster.sh") == 0) continue;
            if (is_tools && strncmp(de->d_name, "._", 2) == 0) continue;

            char full[256];
            snprintf(full, sizeof(full), "%.*s/%s", (int)dl, sys->rom_dir, de->d_name);
            if (!file_exists_nonempty(full)) continue;

            if (seen_paths) {
                const char *key = full;
                if (bsearch(&key, seen_paths, (size_t)xml_cnt, sizeof(char *), cmp_str_ptr) != NULL) continue;
            }

            GameEntry ge;
            memset(&ge, 0, sizeof(ge));
            ge.sys_idx = sys_idx;
            snprintf(ge.sys_id, sizeof(ge.sys_id), "%s", sys->id);
            snprintf(ge.rom_path, sizeof(ge.rom_path), "%s", full);
            clean_title_from_filename(full, ge.name, sizeof(ge.name));
            find_fallback_image(sys->rom_dir, full, is_ports, ge.img_path, sizeof(ge.img_path));
            add_game(lib, &ge);
        }
        closedir(dir);
    }
    free(seen_paths);

    sys->game_count = lib->game_count - sys->first_game;
    if (sys->game_count > 1) {
        qsort(&lib->games[sys->first_game], (size_t)sys->game_count, sizeof(GameEntry), cmp_game_name);
    }
#else
    (void)lib; (void)sys_idx;
#endif
}

typedef struct {
    int  prio;
    int  orig;
    SystemEntry sys;
} SortSys;

static int cmp_sort_sys(const void *a, const void *b) {
    const SortSys *sa = (const SortSys *)a;
    const SortSys *sb = (const SortSys *)b;
    if (sa->prio != sb->prio) return sa->prio - sb->prio;
    return strcasecmp(sa->sys.fullname, sb->sys.fullname);
}

static void populate_spotlight_if_empty(GameLibrary *lib) {
    if (lib->recent_count == 0 && lib->port_sys_idx >= 0) {
        const char *picks[] = {
            "Grand Theft Auto San Andreas",
            "Grand Theft Auto Vice City",
            "Grand Theft Auto 3",
            "Max Payne",
            "Bully - Anniversary Edition",
            "Half-Life",
            "Stardew Valley",
            "Celeste",
            "Super Mario 64",
            "Tomb Raider 1"
        };
        const SystemEntry *ps = &lib->systems[lib->port_sys_idx];
        for (int p = 0; p < (int)(sizeof(picks)/sizeof(picks[0])) && lib->recent_count < 10; p++) {
            for (int j = 0; j < ps->game_count; j++) {
                int gi = ps->first_game + j;
                if (strstr(lib->games[gi].name, picks[p]) != NULL) {
                    lib->recents[lib->recent_count++] = gi;
                    break;
                }
            }
        }
    }
}

#define LIB_CACHE_MAGIC   0x444C4943u
#define LIB_CACHE_VERSION 1u

typedef struct {
    uint32_t magic;
    uint32_t version;
    int32_t  sys_count;
    int32_t  game_count;
    int32_t  port_sys_idx;
    int32_t  sort_fav_first;
    uint32_t sys_struct_sz;
    uint32_t game_struct_sz;
    uint64_t fingerprint;
} LibCacheHdr;

static uint64_t fnv1a64_bytes(uint64_t h, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t hash_stat_path(uint64_t h, const char *path) {
#ifndef _WIN32
    struct stat st;
    if (path && stat(path, &st) == 0) {
        uint64_t pair[2] = {(uint64_t)st.st_mtime, (uint64_t)st.st_size};
        h = fnv1a64_bytes(h, pair, sizeof(pair));
    } else {
        uint64_t miss = 0x9E3779B97F4A7C15ULL;
        h = fnv1a64_bytes(h, &miss, sizeof(miss));
    }
#else
    (void)path;
#endif
    return h;
}

static uint64_t compute_lib_fingerprint(const GameLibrary *lib) {
    uint64_t h = 14695981039346656037ULL;
    h = hash_stat_path(h, "/roms");
    h = hash_stat_path(h, "/roms2");
    for (int i = 0; i < lib->sys_count; i++) {
        const char *rd = lib->systems[i].rom_dir;
        h = hash_stat_path(h, rd);
        char gl[300];
        size_t dl = strlen(rd);
        while (dl > 0 && rd[dl - 1] == '/') dl--;
        snprintf(gl, sizeof(gl), "%.*s/gamelist.xml", (int)dl, rd);
        h = hash_stat_path(h, gl);
    }
    return h;
}

void lib_invalidate_cache(void) {
#ifndef _WIN32
    char path[256];
    snprintf(path, sizeof(path), "%s/lib_cache_v1.bin", DLIIIV_CONF_DIR);
    unlink(path);
#endif
}

bool lib_load_cache(GameLibrary *lib) {
#ifdef _WIN32
    (void)lib;
    return false;
#else
    if (!lib) return false;
    char path[256];
    snprintf(path, sizeof(path), "%s/lib_cache_v1.bin", DLIIIV_CONF_DIR);
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    LibCacheHdr hdr;
    if (fread(&hdr, sizeof(hdr), 1, f) != 1 ||
        hdr.magic != LIB_CACHE_MAGIC || hdr.version != LIB_CACHE_VERSION ||
        hdr.sys_struct_sz != (uint32_t)sizeof(SystemEntry) ||
        hdr.game_struct_sz != (uint32_t)sizeof(GameEntry) ||
        hdr.sys_count <= 0 || hdr.sys_count > MAX_SYSTEMS ||
        hdr.game_count <= 0 || hdr.game_count > MAX_GAMES ||
        (hdr.sort_fav_first != 0) != lib->sort_fav_first) {
        fclose(f);
        return false;
    }

    if (fread(lib->systems, sizeof(SystemEntry), (size_t)hdr.sys_count, f) != (size_t)hdr.sys_count) {
        lib->sys_count = 0;
        fclose(f);
        return false;
    }
    lib->sys_count = hdr.sys_count;
    lib->port_sys_idx = hdr.port_sys_idx;

    if (compute_lib_fingerprint(lib) != hdr.fingerprint) {
        lib->sys_count = 0;
        lib->port_sys_idx = -1;
        fclose(f);
        return false;
    }

    GameEntry *ng = (GameEntry *)realloc(lib->games, (size_t)hdr.game_count * sizeof(GameEntry));
    if (!ng) {
        lib->sys_count = 0;
        lib->port_sys_idx = -1;
        fclose(f);
        return false;
    }
    lib->games = ng;
    lib->game_cap = hdr.game_count;
    if (fread(lib->games, sizeof(GameEntry), (size_t)hdr.game_count, f) != (size_t)hdr.game_count) {
        lib->sys_count = 0;
        lib->game_count = 0;
        lib->port_sys_idx = -1;
        fclose(f);
        return false;
    }
    fclose(f);

    lib->game_count = hdr.game_count;
    lib->vis_sys_cached = -1;
    lib->vis_count = 0;
    lib->vis_gen++;
    load_favorites_and_recents(lib);
    populate_spotlight_if_empty(lib);
    lib->scan_progress = 92;
    snprintf(lib->scan_stage, sizeof(lib->scan_stage), "Library Cache Ready");
    return true;
#endif
}

void lib_save_cache(const GameLibrary *lib) {
#ifndef _WIN32
    if (!lib || lib->sys_count <= 0 || lib->game_count <= 0) return;
    ensure_conf_dir();
    char dst[256], tmp[264];
    snprintf(dst, sizeof(dst), "%s/lib_cache_v1.bin", DLIIIV_CONF_DIR);
    snprintf(tmp, sizeof(tmp), "%s/lib_cache_v1.bin.tmp", DLIIIV_CONF_DIR);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;

    LibCacheHdr hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = LIB_CACHE_MAGIC;
    hdr.version = LIB_CACHE_VERSION;
    hdr.sys_count = lib->sys_count;
    hdr.game_count = lib->game_count;
    hdr.port_sys_idx = lib->port_sys_idx;
    hdr.sort_fav_first = lib->sort_fav_first ? 1 : 0;
    hdr.sys_struct_sz = (uint32_t)sizeof(SystemEntry);
    hdr.game_struct_sz = (uint32_t)sizeof(GameEntry);
    hdr.fingerprint = compute_lib_fingerprint(lib);

    bool ok = (fwrite(&hdr, sizeof(hdr), 1, f) == 1 &&
               fwrite(lib->systems, sizeof(SystemEntry), (size_t)lib->sys_count, f) == (size_t)lib->sys_count &&
               fwrite(lib->games, sizeof(GameEntry), (size_t)lib->game_count, f) == (size_t)lib->game_count);
    if (fclose(f) != 0) ok = false;
    if (ok) rename(tmp, dst);
    else unlink(tmp);
#else
    (void)lib;
#endif
}

static void extract_clean_err_line(const char *path, char *out, size_t cap) {
    out[0] = '\0';
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    char last_good[160] = {0};
    while (fgets(line, sizeof(line), f)) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) continue;
        if (strncmp(p, "ALSA lib", 8) == 0 || strstr(p, "libEGL warning") != NULL ||
            strncmp(p, "[INFO]", 6) == 0 || strncmp(p, "MALI ", 5) == 0) {
            continue;
        }
        snprintf(last_good, sizeof(last_good), "%s", p);
    }
    fclose(f);
    if (last_good[0]) snprintf(out, cap, "%s", last_good);
}

void lib_scan_all(GameLibrary *lib) {
    lib->sys_count = 0;
    lib->game_count = 0;
    lib->port_sys_idx = -1;
    lib->vis_sys_cached = -1;
    lib->vis_count = 0;
    lib->vis_gen++;
    lib->scan_progress = 6;
    snprintf(lib->scan_stage, sizeof(lib->scan_stage), "Discovering Console Folders...");

#ifndef _WIN32
    /* Build candidate populated systems ordered cleanly by console priority */
    SortSys cands[MAX_SYSTEMS];
    int cand_n = 0;
    for (int i = 0; i < G_SYS_DEFS_COUNT && cand_n < MAX_SYSTEMS; i++) {
        const SysDef *sd = &G_SYS_DEFS[i];
        if (is_media_or_ignored_sys(sd->name, sd->path)) continue;

        char alt_dir[192];
        const char *use_dir = NULL;
        struct stat st;
        if (stat(sd->path, &st) == 0 && S_ISDIR(st.st_mode)) {
            use_dir = sd->path;
        } else if (strcmp(sd->name, "pico-8") == 0) {
            const char *p8cands[] = {"/roms/pico-8/", "/roms/pico8/", "/roms2/pico-8/", "/roms2/pico8/", NULL};
            for (int p8 = 0; p8cands[p8]; p8++) {
                if (stat(p8cands[p8], &st) == 0 && S_ISDIR(st.st_mode)) { use_dir = p8cands[p8]; break; }
            }
        } else if (strncmp(sd->path, "/roms/", 6) == 0) {
            snprintf(alt_dir, sizeof(alt_dir), "/roms2/%s", sd->path + 6);
            if (stat(alt_dir, &st) == 0 && S_ISDIR(st.st_mode)) use_dir = alt_dir;
        }
        if (!use_dir) continue;

        /* Skip duplicate rom_dir */
        bool seen_dir = false;
        for (int k = 0; k < cand_n; k++) {
            if (strcmp(cands[k].sys.rom_dir, use_dir) == 0) { seen_dir = true; break; }
        }
        if (seen_dir) continue;

        /* Quick check if folder actually has any files */
        DIR *d = opendir(use_dir);
        if (!d) continue;
        bool has_any = false;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (ext_matches(de->d_name, sd->extension)) { has_any = true; break; }
        }
        closedir(d);
        if (!has_any) continue;

        SortSys *cs = &cands[cand_n++];
        memset(cs, 0, sizeof(*cs));
        cs->prio = cmp_sys_priority(sd->name);
        cs->orig = i;
        snprintf(cs->sys.id, sizeof(cs->sys.id), "%s", sd->name);
        if (strcmp(sd->path, "/roms/sufami/") == 0) {
            snprintf(cs->sys.fullname, sizeof(cs->sys.fullname), "SuFami Turbo");
        } else if (strcmp(sd->name, "ports") == 0) {
            snprintf(cs->sys.fullname, sizeof(cs->sys.fullname), "Native Ports");
        } else {
            snprintf(cs->sys.fullname, sizeof(cs->sys.fullname), "%s", sd->fullname);
        }
        snprintf(cs->sys.rom_dir, sizeof(cs->sys.rom_dir), "%s", use_dir);
        snprintf(cs->sys.exts, sizeof(cs->sys.exts), "%s", sd->extension);
        snprintf(cs->sys.cmd_tmpl, sizeof(cs->sys.cmd_tmpl), "%s", sd->command);
        snprintf(cs->sys.def_em, sizeof(cs->sys.def_em), "%s", sd->def_emulator);
        snprintf(cs->sys.def_core, sizeof(cs->sys.def_core), "%s", sd->def_core);
    }

    /* Also expose /roms/tools (PortMaster installer, System tools) cleanly */
    if (cand_n < MAX_SYSTEMS) {
        struct stat tst;
        const char *tdir = stat("/roms/tools", &tst) == 0 ? "/roms/tools/" : (stat("/opt/cmds", &tst) == 0 ? "/opt/cmds/" : NULL);
        if (tdir) {
            SortSys *cs = &cands[cand_n++];
            memset(cs, 0, sizeof(*cs));
            cs->prio = 85;
            snprintf(cs->sys.id, sizeof(cs->sys.id), "tools");
            snprintf(cs->sys.fullname, sizeof(cs->sys.fullname), "Options & Tools");
            snprintf(cs->sys.rom_dir, sizeof(cs->sys.rom_dir), "%s", tdir);
            snprintf(cs->sys.exts, sizeof(cs->sys.exts), ".sh .SH");
            snprintf(cs->sys.cmd_tmpl, sizeof(cs->sys.cmd_tmpl), "sudo perfmax %%GOVERNOR%% %%ROM%%; nice -n -19 %%ROM%%; sudo perfnorm");
        }
    }

    if (cand_n > 1) qsort(cands, (size_t)cand_n, sizeof(SortSys), cmp_sort_sys);

    for (int i = 0; i < cand_n; i++) {
        lib->scan_progress = 14 + ((i + 1) * 70) / (cand_n > 0 ? cand_n : 1);
        snprintf(lib->scan_stage, sizeof(lib->scan_stage), "Indexing %.32s...", cands[i].sys.fullname);
        lib->systems[lib->sys_count] = cands[i].sys;
        int idx = lib->sys_count++;
        scan_one_system(lib, idx);
        if (lib->systems[idx].game_count == 0) {
            lib->sys_count--; /* Drop empty system after filtering */
        } else if (strcmp(lib->systems[idx].id, "ports") == 0) {
            lib->port_sys_idx = idx;
        }
    }

    lib->scan_progress = 88;
    snprintf(lib->scan_stage, sizeof(lib->scan_stage), "Loading Favorites & Spotlight...");
    load_favorites_and_recents(lib);
    populate_spotlight_if_empty(lib);
    lib_save_cache(lib);
#else
    (void)lib;
#endif
}

int lib_launch_game(GameLibrary *lib, int game_idx, const RgbConfig *rgb_cfg, GameExitInfo *out_info) {
    if (out_info) memset(out_info, 0, sizeof(*out_info));
    if (game_idx < 0 || game_idx >= lib->game_count) return -1;
    GameEntry *g = &lib->games[game_idx];
    const SystemEntry *s = &lib->systems[g->sys_idx];

    /* Update Recents MRU list */
    int new_rec[24], nc = 0;
    new_rec[nc++] = game_idx;
    for (int i = 0; i < lib->recent_count && nc < 24; i++) {
        if (lib->recents[i] != game_idx) new_rec[nc++] = lib->recents[i];
    }
    memcpy(lib->recents, new_rec, sizeof(new_rec));
    lib->recent_count = nc;
    g->playcount++;
    save_recents(lib);

#ifndef _WIN32
    unlink(DLIIIV_GAME_FROZEN_FLAG);
    unlink(DLIIIV_POWER_REQ);
    unlink(DLIIIV_LAST_GAME_ERR);

    sys_bg_flush();
    ui_suspend_video();

    struct timespec ts0, ts1;
    clock_gettime(CLOCK_MONOTONIC, &ts0);

    int raw_code = 0;
    int term_sig = 0;
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        setenv("ALSOFT_DRIVERS", "alsa", 1);
        char *argv[] = {
            "/opt/dliiiv/run_rom.sh",
            (char *)s->id,
            (char *)s->cmd_tmpl,
            (char *)s->def_em,
            (char *)s->def_core,
            (char *)g->rom_path,
            NULL
        };
        execv("/opt/dliiiv/run_rom.sh", argv);
        _exit(127);
    } else if (pid > 0) {
        FILE *af = fopen(DLIIIV_ACTIVE_GAME_INFO, "w");
        if (af) {
            fprintf(af, "pid=%d\npgid=%d\nkind=game\nname=%s\n", (int)pid, (int)pid, g->name);
            fclose(af);
            chmod(DLIIIV_ACTIVE_GAME_INFO, 0666);
        }
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        unlink(DLIIIV_ACTIVE_GAME_INFO);
        if (WIFEXITED(status)) raw_code = WEXITSTATUS(status);
        else if (WIFSIGNALED(status)) {
            term_sig = WTERMSIG(status);
            raw_code = 128 + term_sig;
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &ts1);
    double elapsed = (ts1.tv_sec - ts0.tv_sec) + (ts1.tv_nsec - ts0.tv_nsec) * 1e-9;

    bool power_req = false;
    bool frozen_flag = false;
    FILE *pf = fopen(DLIIIV_POWER_REQ, "r");
    if (pf) {
        power_req = true;
        char line[64];
        while (fgets(line, sizeof(line), pf)) {
            if (strncmp(line, "frozen=1", 8) == 0) frozen_flag = true;
        }
        fclose(pf);
        unlink(DLIIIV_POWER_REQ);
    }
    if (access(DLIIIV_GAME_FROZEN_FLAG, F_OK) == 0) {
        frozen_flag = true;
        unlink(DLIIIV_GAME_FROZEN_FLAG);
    }

    char err_line[160] = {0};
    extract_clean_err_line(DLIIIV_LAST_GAME_ERR, err_line, sizeof(err_line));
    unlink(DLIIIV_LAST_GAME_ERR);

    if (out_info) {
        sys_classify_game_exit(s->id, raw_code, term_sig, elapsed, frozen_flag, power_req, err_line, out_info);
    }

    rgb_notify_daemon_reload(rgb_cfg);
    ui_resume_video();
    return raw_code;
#else
    (void)s; (void)rgb_cfg;
    if (out_info) sys_classify_game_exit("demo", 0, 0, 10.0, false, false, NULL, out_info);
    return 0;
#endif
}
