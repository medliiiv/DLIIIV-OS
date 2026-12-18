#ifndef DLIIIV_H
#define DLIIIV_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define DLIIIV_VERSION      "1.0.0"
#define SCREEN_W            1024
#define SCREEN_H            768

#define DLIIIV_HOME_DIR     "/opt/dliiiv"
#define DLIIIV_CONF_DIR     "/home/ark/.config/dliiiv"
#define DLIIIV_RGB_CONF         "/etc/r36ux_rgb.conf"
#define DLIIIV_RGB_LEGACY       "/etc/r36ux_rgb_mode"
#define DLIIIV_RGB_PID          "/run/r36ux_ws2812.pid"
#define DLIIIV_RGB_PID_FALLBACK "/tmp/dliiiv_rgb.pid"
#define DLIIIV_RGB_LIVE_LOCK    "/dev/shm/dliiiv_rgb_live"
#define DLIIIV_RGB_ENERGY       "/dev/shm/dliiiv_rgb_energy"
#define DLIIIV_RGB_HOTKEY_PID   "/run/r36ux_rgb_hotkey.pid"
#define DLIIIV_USE_ES_FLAG      "/opt/dliiiv/.use_emulationstation"
#define DLIIIV_OS_PID           "/run/dliiiv_os.pid"
#define DLIIIV_POWER_REQ        "/run/dliiiv_power_menu.req"
#define DLIIIV_ACTIVE_GAME_INFO "/run/dliiiv_active_game.info"
#define DLIIIV_GAME_FROZEN_FLAG "/run/dliiiv_game_frozen"
#define DLIIIV_LAST_GAME_ERR    "/tmp/dliiiv_last_game.err"

#define MAX_SYSTEMS         96
#define MAX_GAMES           24576
#define MAX_TRACKS          512
#define MAX_MOVIES          256
#define MAX_LRC_LINES       512
#define TEX_CACHE_CAP       48

typedef struct SDL_Window   SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture  SDL_Texture;

typedef struct { uint8_t r, g, b, a; } Color;

typedef enum {
    TAB_HOME = 0,
    TAB_LIBRARY,
    TAB_PORTS,
    TAB_RGB,
    TAB_MUSIC,
    TAB_MOVIES,
    TAB_SYSTEM,
    TAB_COUNT
} AppTab;

/* ---------- Input Actions ---------- */
typedef enum {
    ACT_NONE = 0,
    ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT,
    ACT_A, ACT_B, ACT_X, ACT_Y,
    ACT_L1, ACT_R1, ACT_L2, ACT_R2,
    ACT_SELECT, ACT_START, ACT_L3, ACT_R3, ACT_FN
} InputAction;

/* ---------- RGB State & Presets ---------- */
typedef enum {
    RGB_STYLE_SOLID = 0,
    RGB_STYLE_BREATH,
    RGB_STYLE_PULSE,
    RGB_STYLE_CHASE,
    RGB_STYLE_RAINBOW,
    RGB_STYLE_SYNTH,
    RGB_STYLE_OFF,
    RGB_STYLE_COUNT
} RgbStyle;

typedef struct {
    RgbStyle style;
    uint8_t  r1, g1, b1;
    uint8_t  r2, g2, b2;
    int      brightness; /* 5 .. 100 */
    char     name[48];
} RgbConfig;

typedef struct {
    const char *id;
    const char *label;
    RgbStyle    style;
    uint8_t     r1, g1, b1;
    uint8_t     r2, g2, b2;
    bool        is_combo;
} RgbPreset;

extern const RgbPreset G_RGB_PRESETS[];
extern const int       G_RGB_PRESETS_COUNT;

void rgb_default_config(RgbConfig *cfg);
int  rgb_load_config(RgbConfig *cfg);
int  rgb_save_config(const RgbConfig *cfg);
const char *rgb_style_name(RgbStyle st);
RgbStyle    rgb_parse_style(const char *s);
void rgb_hsv_to_rgb(float h_deg, float s, float v, uint8_t *r, uint8_t *g, uint8_t *b);
void rgb_rgb_to_hsv(uint8_t r, uint8_t g, uint8_t b, float *h_deg, float *s, float *v);
void rgb_compute_8leds(const RgbConfig *cfg, double t_sec, float audio_energy, uint8_t out_rgb[8][3]);
int  rgb_hw_open(void);
void rgb_hw_close(void);
int  rgb_hw_send_8leds(const uint8_t rgb[8][3]);
int  rgb_hw_preview_leds(const uint8_t rgb[8][3]);
void rgb_hw_release_preview(void);
void rgb_publish_audio_energy(float energy);
void rgb_hw_apply_now(const RgbConfig *cfg);
void rgb_notify_daemon_reload(const RgbConfig *cfg);
bool rgb_hotkey_service_running(void);
bool rgb_config_changed_since(long *io_mtime, long *io_nsec, long *io_size);
void rgb_cycle_next(void);
void rgb_toggle_power(void);

/* ---------- Dynamic SDL2 & UI Rendering Primitives ---------- */
typedef enum {
    FONT_BODY = 0,     /* 15px VCR OSD Mono */
    FONT_MED,          /* 16px VCR OSD Mono */
    FONT_TITLE,        /* 21px VCR OSD Mono */
    FONT_HERO,         /* 30px VCR OSD Mono */
    FONT_MONO,         /* 14px VCR OSD Mono */
    FONT_SMALL,        /* 13px VCR OSD Mono */
    FONT_COUNT
} FontId;

void ui_set_glow_level(int level);
void ui_draw_busy_overlay(const char *title, const char *subtitle);

bool ui_init(void);
void ui_shutdown(void);
void ui_suspend_video(void);
bool ui_resume_video(void);
bool ui_has_vsync(void);
void ui_draw_splash(const char *subtitle);
void ui_begin_frame(uint8_t bg_r, uint8_t bg_g, uint8_t bg_b,
                    uint8_t halo1_r, uint8_t halo1_g, uint8_t halo1_b,
                    uint8_t halo2_r, uint8_t halo2_g, uint8_t halo2_b);
void ui_end_frame(void);

void ui_fill_rect(int x, int y, int w, int h, Color c);
void ui_draw_line(int x1, int y1, int x2, int y2, Color c);
void ui_fill_rrect(int x, int y, int w, int h, int r, Color c);
void ui_draw_rrect_border(int x, int y, int w, int h, int r, Color c);
void ui_fill_glass(int x, int y, int w, int h, int r, Color bg, Color rim);
void ui_draw_glow(int cx, int cy, int radius, Color c);
void ui_draw_circle(int cx, int cy, int radius, Color c);
void ui_set_clip(int x, int y, int w, int h);
void ui_clear_clip(void);

int  ui_text_width(FontId fid, const char *utf8);
void ui_draw_text(FontId fid, int x, int y, Color c, const char *utf8);
void ui_draw_text_clip(FontId fid, int x, int y, int max_w, Color c, const char *utf8);
int  ui_draw_text_wrap(FontId fid, int x, int y, int max_w, int max_lines, int line_h, Color c, const char *utf8);

SDL_Texture *ui_get_image_tex(const char *path, int *out_w, int *out_h);
bool ui_image_is_loading(const char *path);
void ui_invalidate_image_tex(const char *path);
void ui_clear_image_cache(void);
void ui_draw_image_cover(SDL_Texture *tex, int tex_w, int tex_h, int x, int y, int w, int h, int radius, uint8_t alpha);
void ui_draw_image_contain(SDL_Texture *tex, int tex_w, int tex_h, int x, int y, int w, int h, uint8_t alpha);

uint32_t ui_ticks(void);
void     ui_sleep_ms(uint32_t ms);
void     ui_poll_inputs(bool held[24], bool pressed[24], float *lx, float *ly, float *rx, float *ry, bool *quit_req);

#define REMAP_BTN_COUNT 12
void     ui_set_input_tuning(int deadzone_pct, int sens_pct, int repeat_spd, const int phys_for_act[REMAP_BTN_COUNT]);
void     ui_start_btn_capture(void);
int      ui_poll_captured_btn(void);
void     ui_cancel_btn_capture(void);
void     ui_rumble_pulse(int intensity_pct, int duration_ms);

/* Audio streaming hooks for SDL Audio Device */
bool     ui_audio_open(int freq);
void     ui_audio_close(void);
void     ui_audio_queue(const void *pcm, uint32_t bytes);
uint32_t ui_audio_queued_bytes(void);
void     ui_audio_clear(void);
void     ui_audio_pause(bool pause_on);

/* ---------- System / Hardware State & Settings ---------- */
#define MAX_WIFI_NETS     24
#define SYS_SETTING_COUNT 34
#define PERF_HIST_LEN     60

typedef struct {
    int  phys_btn[REMAP_BTN_COUNT]; /* default: {1,0,2,3, 4,5,6,7, 12,13,14,15} */
    bool overridden;
} ButtonRemap;

typedef struct {
    bool clock_24h;
    bool show_clock;
    bool show_battery;
    int  startup_tab;     /* 0..6 */
    int  glow_level;      /* 0=Subtle, 1=Vivid, 2=Max */
    bool sort_fav_first;
    bool default_grid;
    int  dim_timer_min;   /* 0=Off, 2, 5, 10 */
    bool ra_shader;       /* 2D Sharp-Bilinear */
    int  shader_mode;     /* 0=Sharp-Bilinear, 1=Smooth, 2=Raw */
    bool gpu_perf;        /* 520 MHz Lock vs Dynamic */
    bool ssh_enabled;
    bool bg_music;
    int  ui_fps_mode;     /* 0=60 FPS, 1=30 FPS, 2=Unlocked */
    bool show_fps;        /* In-game RetroArch/PPSSPP + top bar FPS badge */
    int  ff_speed;        /* 0=Max, 1=2x, 2=3x, 3=4x */
    bool quick_mode;      /* Auto-save + auto-load state */
    bool rewind_enabled;
    int  aspect_mode;     /* 0=Auto, 1=4:3, 2=Fullscreen, 3=Integer */
    int  rumble_pct;      /* 0..100 */
    int  deadzone_pct;    /* 5..45 */
    int  stick_sens_pct;  /* 50..200 */
    int  btn_repeat_spd;  /* 0=Fast, 1=Normal, 2=Relaxed */
    bool ui_haptics;
} AppSettings;

typedef struct {
    int   cpu_pct;
    int   cpu_mhz;
    int   gpu_mhz;
    int   gpu_load_pct;
    int   ram_used_mb;
    int   ram_total_mb;
    int   ram_pct;
    int   swap_used_mb;
    int   wifi_sig_pct;
    int   wifi_dbm;
    float net_rx_kbps;
    float net_tx_kbps;
    float net_peak_kbps;
    float ui_fps;
    float frame_ms;
    float hist_cpu[PERF_HIST_LEN];
    float hist_ram[PERF_HIST_LEN];
    float hist_fps[PERF_HIST_LEN];
    float hist_rx[PERF_HIST_LEN];
    float hist_tx[PERF_HIST_LEN];
    float hist_wifi[PERF_HIST_LEN];
    int   hist_head;
} PerfTelemetry;

typedef struct {
    char ssid[64];
    int  signal;
    char sec[24];
    bool active;
} WifiNet;

typedef struct {
    int  battery_pct;
    bool battery_charging;
    int  cpu_temp_c;
    int  brightness_pct;
    int  volume_pct;
    bool hp_connected;
    char audio_path[16]; /* "SPK" or "HP" */
    bool wifi_up;
    char wifi_ssid[64];
    char wifi_ip[32];
    char gov_mode[24];   /* "performance" / "ondemand" / "powersave" */
    char clock_str[16];
    bool clock_24h;
    bool use_es;
    bool ssh_active;
} SysStatus;

void sys_load_settings(AppSettings *st);
void sys_save_settings(const AppSettings *st);
void sys_sync_retroarch(const AppSettings *st, const ButtonRemap *uni_rm);
void sys_remap_default(ButtonRemap *rm);
const char *sys_remap_btn_name(int idx);
const char *sys_phys_btn_name(int raw_id);
void sys_load_remap(const char *sys_id_or_null, ButtonRemap *out);
void sys_save_remap(const char *sys_id_or_null, const ButtonRemap *rm, const AppSettings *st);
void sys_clear_system_remap(const char *sys_id);
void sys_perf_sample(PerfTelemetry *pt, const SysStatus *sys, double dt_sec);
void sys_bg_start(void);
void sys_bg_stop(void);
void sys_bg_flush(void);
void sys_refresh_status(SysStatus *st, bool force_net);
void sys_set_brightness(int pct, SysStatus *st);
void sys_set_brightness_raw_temp(int pct);
void sys_set_volume(int pct, SysStatus *st);
void sys_toggle_audio_path(SysStatus *st);
void sys_set_governor(const char *gov, SysStatus *st);
void sys_set_gpu_perf(bool locked, SysStatus *st);
void sys_set_ssh(bool enable, SysStatus *st);
void sys_set_ra_shader(bool enable);
void sys_sync_time_ntp(SysStatus *st, char *out_msg, size_t cap);
void sys_clear_thumb_cache(void);
int  sys_wifi_scan(WifiNet out[MAX_WIFI_NETS]);
bool sys_wifi_connect(const char *ssid, const char *pass, char *err_out, size_t cap);
bool sys_wifi_disconnect(SysStatus *st);
void sys_switch_to_es(bool enable);
void sys_reboot_now(void);
void sys_poweroff_now(void);
void sys_suspend_now(void);
void sys_cleanup_before_reload(void);

typedef struct {
    int    exit_code;
    int    term_sig;
    double elapsed_sec;
    bool   had_issue;
    bool   was_frozen;
    bool   power_menu_req;
    char   reason[128];
    char   detail[160];
} GameExitInfo;

void sys_classify_game_exit(const char *sys_id, int raw_exit_code, int term_sig,
                            double elapsed_sec, bool frozen_flag, bool power_req,
                            const char *err_snippet, GameExitInfo *out);

/* ---------- Games & Ports Library ---------- */
typedef struct {
    char name[96];
    char sys_id[24];
    char rom_path[256];
    char img_path[256];
    char desc[384];
    char developer[64];
    char genre[48];
    char year[12];
    float rating;
    bool favorite;
    int  playcount;
    int  sys_idx;
} GameEntry;

typedef struct {
    char id[24];
    char fullname[64];
    char rom_dir[160];
    char exts[192];
    char cmd_tmpl[256];
    char def_em[32];
    char def_core[32];
    int  first_game;
    int  game_count;
} SystemEntry;

typedef struct {
    SystemEntry systems[MAX_SYSTEMS];
    int         sys_count;
    GameEntry  *games;
    int        *vis_idx;
    int         game_count;
    int         game_cap;
    bool        sort_fav_first;
    int         port_sys_idx;
    int         recents[24];
    int         recent_count;
    int         vis_count;
    int         vis_sys_cached;
    bool        vis_fav_cached;
    uint32_t    vis_gen;
    volatile int scan_progress;
    char         scan_stage[64];
} GameLibrary;

void lib_init(GameLibrary *lib);
void lib_free(GameLibrary *lib);
bool lib_load_cache(GameLibrary *lib);
void lib_save_cache(const GameLibrary *lib);
void lib_invalidate_cache(void);
void lib_scan_all(GameLibrary *lib);
int  lib_get_visible(GameLibrary *lib, int sys_idx, bool fav_only);
void lib_toggle_favorite(GameLibrary *lib, int game_idx);
int  lib_launch_game(GameLibrary *lib, int game_idx, const RgbConfig *rgb_cfg, GameExitInfo *out_info);

/* ---------- Music (.lrc Lyrics) & Movie Theater ---------- */
typedef struct {
    double time_sec;
    char   text[192];
} LrcLine;

typedef struct {
    char title[128];
    char artist[96];
    char album[96];
    char file_path[256];
    char lrc_path[256];
    char cover_path[256];
    bool has_lrc;
} MusicTrack;

typedef struct {
    char   title[128];
    char   file_path[256];
    char   thumb_path[256];
    char   sub_path[256];
    bool   has_sub;
    int    duration_sec;
    int    resume_sec;
} MovieEntry;

typedef struct {
    MusicTrack  tracks[MAX_TRACKS];
    int         track_count;
    int         cur_track;
    bool        playing;
    bool        paused;
    bool        bg_mode;
    bool        shuffle;
    double      pos_sec;
    double      dur_sec;
    LrcLine     lrc[MAX_LRC_LINES];
    int         lrc_count;
    float       spectrum[28];
    MovieEntry  movies[MAX_MOVIES];
    int         movie_count;
    char        status_msg[96];
} MediaState;

void media_init(MediaState *ms);
bool media_load_cache(MediaState *ms);
void media_save_cache(const MediaState *ms);
void media_scan(MediaState *ms);
void media_play_track(MediaState *ms, int idx);
void media_toggle_pause(MediaState *ms);
void media_stop_music(MediaState *ms);
void media_seek_rel(MediaState *ms, double delta_sec);
void media_next_track(MediaState *ms, int dir);
void media_tick(MediaState *ms, double dt_sec);
int  media_active_lrc_index(const MediaState *ms);
void media_ensure_next_movie_thumb(MediaState *ms);
bool media_launch_movie(MediaState *ms, int idx, const RgbConfig *rgb_cfg);
void media_shutdown(MediaState *ms);

/* ---------- Main App State & UI Views ---------- */
typedef struct {
    AppTab      tab;
    AppTab      prev_tab;
    SysStatus   sys;
    RgbConfig   rgb;
    GameLibrary lib;
    MediaState  media;

    /* Home selection */
    int         home_row;       /* 0 = Hero/Recents strip, 1 = Quick Dock */
    int         home_recent_sel;
    int         home_dock_sel;
    float       home_scroll_x;

    /* Library selection */
    int         lib_focus;      /* 0 = systems rail, 1 = games pane */
    int         lib_sys_sel;
    int         lib_game_sel;
    bool        lib_grid_mode;
    bool        lib_fav_only;
    float       lib_sys_scroll;
    float       lib_game_scroll;

    /* Ports selection */
    int         port_sel;
    float       port_scroll;

    /* RGB Studio selection */
    int         rgb_subtab;     /* 0 = Presets/Combos, 1 = Animations, 2 = Mixer, 3 = Brightness/Power */
    int         rgb_preset_sel;
    int         rgb_anim_sel;
    int         rgb_mixer_row;  /* 0=Sync L=R, 1..3=L RGB, 4..6=R RGB, 7=Bright */
    int         rgb_power_row;  /* 0=LED Master Power iOS toggle, 1=Brightness bar */
    bool        rgb_sync_rings;
    RgbStyle    rgb_last_active_style;
    float       rgb_hue_l;
    float       rgb_sat_l;
    float       rgb_val_l;

    /* Music selection */
    int         music_focus;    /* 0 = tracklist, 1 = transport controls */
    int         music_sel;
    int         music_ctrl_sel;
    float       music_scroll;
    float       lrc_scroll_y;

    /* Movies selection */
    int         movie_sel;
    float       movie_scroll;

    /* System Console (0=Settings, 1=Live Perf Monitor, 2=Controls & Remap) + Modals */
    AppSettings   settings;
    PerfTelemetry perf;
    ButtonRemap   uni_remap;
    ButtonRemap   scope_remap;
    int           sys_subtab;     /* 0=Settings, 1=Live Charts, 2=Controls & Remap */
    int           ctrl_focus;     /* 0=Scope & Tuning, 1=Button Grid */
    int           ctrl_scope_idx; /* 0=Universal, 1..sys_count=Per-System */
    int           ctrl_tune_sel;  /* 0=Scope, 1=Rumble, 2=Deadzone, 3=Sens, 4=Repeat */
    int           ctrl_btn_sel;   /* 0..11 */
    bool          ctrl_capturing; /* Waiting for physical button press */
    float         stick_lx, stick_ly, stick_rx, stick_ry;
    bool          screen_dimmed;
    uint32_t      last_input_ms;
    int           sys_sel;
    float         sys_scroll;
    bool          confirm_modal;
    int           confirm_action; /* 1=ES, 2=Reboot, 3=Shutdown */
    bool          power_menu;
    bool          power_from_game;
    bool          power_from_frozen;
    int           power_last_game_idx;
    int           power_sel;      /* 0..5 in 2x3 splash card grid */
    float         power_anim;
    bool          power_only_mode;
    bool          crash_modal;
    int           crash_game_idx;
    int           crash_sel;      /* 0 = "Yea", 1 = "Naah" */
    float         crash_anim;
    GameExitInfo  crash_info;
    int           wifi_modal;     /* 0=Closed, 1=Network List, 2=Password Keyboard */
    WifiNet     wifi_nets[MAX_WIFI_NETS];
    int         wifi_count;
    int         wifi_sel;
    float       wifi_scroll;
    char        wifi_pass[80];
    bool        wifi_pass_show;
    bool        kb_shift;
    int         kb_row;
    int         kb_col;

    /* Notifications & smooth animations */
    bool        tool_mode;
    char        toast[96];
    uint32_t    toast_until;
    float       toast_anim;
    float       tab_anim;
    int         tab_slide_dir;
    float       tab_pill_x;
    float       tab_pill_w;
    bool        tab_pill_init;
    float       sel_pulse;
    float       hero_anim;
    float       resume_fade;
    float       modal_anim;
    bool        hl_inited;
    float       lib_sys_hl_y;
    float       lib_list_hl_y;
    float       sys_hl_y;
    float       music_hl_y;
    float       rgb_mix_hl_y;
    double      anim_t;

    /* Smooth animated iOS toggle state (0.0 = OFF, 1.0 = ON) */
    bool        toggles_inited;
    float       sys_toggle_anim[SYS_SETTING_COUNT];
    float       rgb_link_anim;
    float       rgb_power_anim;
    float       music_bg_anim;
    float       music_shuf_anim;
    float       lib_fav_anim;
    float       mon_fps_anim;
} AppState;

void ui_set_toast(AppState *app, const char *msg, uint32_t ms);
void ui_render_app(AppState *app);
void ui_render_loading_frame(double t_sec, int progress_pct, const char *stage_msg, Color ac1, Color ac2);
void ui_play_welcome_screen(AppState *app);
void ui_play_launch_anim(AppState *app, const char *title, const char *subtitle, const char *img_path);
void ui_play_power_anim(AppState *app, bool is_reboot);
void ui_handle_input(AppState *app, const bool held[24], const bool pressed[24], float lx, float ly, float rx, float ry);

#endif
