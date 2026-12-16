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
#include <dirent.h>
#include <sys/stat.h>
#include <sys/wait.h>
#endif

static void ensure_conf_dir(void) {
#ifndef _WIN32
    mkdir("/home/ark/.config", 0755);
    mkdir(DLIIIV_CONF_DIR, 0755);
#endif
}

static void xml_unescape(const char *src, char *dst, size_t cap) {
    size_t i = 0;
    while (*src && i + 1 < cap) {
        if (*src == '&') {
            if (strncmp(src, "&amp;", 5) == 0)       { dst[i++] = '&'; src += 5; continue; }
            if (strncmp(src, "&lt;", 4) == 0)        { dst[i++] = '<'; src += 4; continue; }
            if (strncmp(src, "&gt;", 4) == 0)        { dst[i++] = '>'; src += 4; continue; }
            if (strncmp(src, "&quot;", 6) == 0)      { dst[i++] = '"'; src += 6; continue; }
            if (strncmp(src, "&apos;", 6) == 0)      { dst[i++] = '\''; src += 6; continue; }
            if (strncmp(src, "&#39;", 5) == 0)       { dst[i++] = '\''; src += 5; continue; }
        }
        char ch = *src++;
        if (ch == '\r' || ch == '\n' || ch == '\t') ch = ' ';
        dst[i++] = ch;
    }
    dst[i] = '\0';
}

static void extract_xml_tag(const char *block, const char *tag, char *out, size_t cap) {
    out[0] = '\0';
    char open_t[48], close_t[48];
    snprintf(open_t, sizeof(open_t), "<%s>", tag);
    snprintf(close_t, sizeof(close_t), "</%s>", tag);
    const char *s = strstr(block, open_t);
    if (!s) return;
    s += strlen(open_t);
    const char *e = strstr(s, close_t);
    if (!e || e <= s) return;
    size_t len = (size_t)(e - s);
    char *tmp = (char *)malloc(len + 1);
    if (!tmp) return;
    memcpy(tmp, s, len);
    tmp[len] = '\0';
    xml_unescape(tmp, out, cap);
    free(tmp);
    /* Trim trailing whitespace */
    size_t n = strlen(out);
    while (n > 0 && (out[n - 1] == ' ')) out[--n] = '\0';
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
}

void lib_free(GameLibrary *lib) {
    free(lib->games);
    lib->games = NULL;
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
    for (int i = 0; exts[i]; i++) {
        snprintf(out, cap, "%.*s/images/%s.%s", (int)bl, rom_dir, stem, exts[i]);
        if (file_exists_nonempty(out)) return;
        snprintf(out, cap, "%.*s/images/%s-image.%s", (int)bl, rom_dir, stem, exts[i]);
        if (file_exists_nonempty(out)) return;
        snprintf(out, cap, "%.*s/covers/%s.%s", (int)bl, rom_dir, stem, exts[i]);
        if (file_exists_nonempty(out)) return;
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
    save_favorites(lib);
}

static void scan_one_system(GameLibrary *lib, int sys_idx) {
#ifndef _WIN32
    SystemEntry *sys = &lib->systems[sys_idx];
    sys->first_game = lib->game_count;
    sys->game_count = 0;
    bool is_ports = (strcmp(sys->id, "ports") == 0);

    /* 1. Read gamelist.xml if present */
    char gl_path[300];
    size_t dl = strlen(sys->rom_dir);
    while (dl > 0 && sys->rom_dir[dl - 1] == '/') dl--;
    snprintf(gl_path, sizeof(gl_path), "%.*s/gamelist.xml", (int)dl, sys->rom_dir);

    FILE *gf = fopen(gl_path, "rb");
    if (gf) {
        fseek(gf, 0, SEEK_END);
        long sz = ftell(gf);
        fseek(gf, 0, SEEK_SET);
        if (sz > 0 && sz < 8 * 1024 * 1024) {
            char *xml = (char *)malloc((size_t)sz + 1);
            if (xml) {
                size_t got = fread(xml, 1, (size_t)sz, gf);
                xml[got] = '\0';
                const char *cur = xml;
                while ((cur = strstr(cur, "<game>")) != NULL) {
                    const char *end = strstr(cur, "</game>");
                    if (!end) break;
                    size_t blen = (size_t)(end - cur) + 7;
                    char *blk = (char *)malloc(blen + 1);
                    if (!blk) break;
                    memcpy(blk, cur, blen);
                    blk[blen] = '\0';

                    char rel_p[256], abs_p[256];
                    extract_xml_tag(blk, "path", rel_p, sizeof(rel_p));
                    join_rom_rel(sys->rom_dir, rel_p, abs_p, sizeof(abs_p));

                    /* Skip uninstalled wrappers folder & non-existent entries */
                    if (abs_p[0] && strstr(abs_p, "_uninstalled") == NULL && file_exists_nonempty(abs_p)) {
                        GameEntry ge;
                        memset(&ge, 0, sizeof(ge));
                        ge.sys_idx = sys_idx;
                        snprintf(ge.sys_id, sizeof(ge.sys_id), "%s", sys->id);
                        snprintf(ge.rom_path, sizeof(ge.rom_path), "%s", abs_p);

                        extract_xml_tag(blk, "name", ge.name, sizeof(ge.name));
                        if (!ge.name[0]) clean_title_from_filename(abs_p, ge.name, sizeof(ge.name));

                        char rel_img[256];
                        extract_xml_tag(blk, "image", rel_img, sizeof(rel_img));
                        if (!rel_img[0]) extract_xml_tag(blk, "thumbnail", rel_img, sizeof(rel_img));
                        join_rom_rel(sys->rom_dir, rel_img, ge.img_path, sizeof(ge.img_path));
                        if (!ge.img_path[0] || !file_exists_nonempty(ge.img_path)) {
                            find_fallback_image(sys->rom_dir, abs_p, is_ports, ge.img_path, sizeof(ge.img_path));
                        }

                        extract_xml_tag(blk, "desc", ge.desc, sizeof(ge.desc));
                        extract_xml_tag(blk, "developer", ge.developer, sizeof(ge.developer));
                        extract_xml_tag(blk, "genre", ge.genre, sizeof(ge.genre));

                        char rdate[32];
                        extract_xml_tag(blk, "releasedate", rdate, sizeof(rdate));
                        if (strlen(rdate) >= 4) snprintf(ge.year, sizeof(ge.year), "%.4s", rdate);

                        char rat[16], fav[8], pcnt[16];
                        extract_xml_tag(blk, "rating", rat, sizeof(rat));
                        ge.rating = rat[0] ? (float)atof(rat) : 0.0f;
                        extract_xml_tag(blk, "favorite", fav, sizeof(fav));
                        ge.favorite = (strcasecmp(fav, "true") == 0);
                        extract_xml_tag(blk, "playcount", pcnt, sizeof(pcnt));
                        ge.playcount = pcnt[0] ? atoi(pcnt) : 0;

                        add_game(lib, &ge);
                    }
                    free(blk);
                    cur = end + 7;
                }
                free(xml);
            }
        }
        fclose(gf);
    }

    /* 2. Directory fallback scan for any files missing from gamelist.xml */
    DIR *dir = opendir(sys->rom_dir);
    if (dir) {
        struct dirent *de;
        while ((de = readdir(dir)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (!ext_matches(de->d_name, sys->exts)) continue;
            if (is_ports && strcmp(de->d_name, "PortMaster.sh") == 0) continue;

            char full[256];
            snprintf(full, sizeof(full), "%.*s/%s", (int)dl, sys->rom_dir, de->d_name);
            if (!file_exists_nonempty(full)) continue;

            bool dup = false;
            for (int i = sys->first_game; i < lib->game_count; i++) {
                if (strcmp(lib->games[i].rom_path, full) == 0) { dup = true; break; }
            }
            if (dup) continue;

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

void lib_scan_all(GameLibrary *lib) {
    lib->sys_count = 0;
    lib->game_count = 0;
    lib->port_sys_idx = -1;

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

    if (cand_n > 1) qsort(cands, (size_t)cand_n, sizeof(SortSys), cmp_sort_sys);

    for (int i = 0; i < cand_n; i++) {
        lib->systems[lib->sys_count] = cands[i].sys;
        int idx = lib->sys_count++;
        scan_one_system(lib, idx);
        if (lib->systems[idx].game_count == 0) {
            lib->sys_count--; /* Drop empty system after filtering */
        } else if (strcmp(lib->systems[idx].id, "ports") == 0) {
            lib->port_sys_idx = idx;
        }
    }

    load_favorites_and_recents(lib);

    /* If user has no recents yet, populate Spotlight with signature curated ports */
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
#else
    (void)lib;
#endif
}

void lib_launch_game(GameLibrary *lib, int game_idx, const RgbConfig *rgb_cfg) {
    if (game_idx < 0 || game_idx >= lib->game_count) return;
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
    ui_suspend_video();

    pid_t pid = fork();
    if (pid == 0) {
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
        int status = 0;
        waitpid(pid, &status, 0);
    }

    rgb_notify_daemon_reload(rgb_cfg);
    ui_resume_video();
#else
    (void)s; (void)rgb_cfg;
#endif
}
