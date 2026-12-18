#include "dliiiv.h"
#include "systems_table.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL: %s (%s:%d)\n", #cond, __FILE__, __LINE__); return 1; } } while (0)

bool ui_audio_open(int f) { (void)f; return false; }
void ui_audio_close(void) {}
void ui_audio_queue(const void *p, uint32_t b) { (void)p; (void)b; }
uint32_t ui_audio_queued_bytes(void) { return 0; }
void ui_audio_clear(void) {}
void ui_audio_pause(bool p) { (void)p; }
void ui_invalidate_image_tex(const char *p) { (void)p; }
bool ui_image_is_loading(const char *p) { (void)p; return false; }
void ui_clear_image_cache(void) {}
bool ui_has_vsync(void) { return true; }
void ui_suspend_video(void) {}
bool ui_resume_video(void) { return true; }

int main(void) {
    uint8_t r, g, b;
    rgb_hsv_to_rgb(180.0f, 1.0f, 1.0f, &r, &g, &b);
    CHECK(r == 0 && g == 255 && b == 255);
    float h, s, v;
    rgb_rgb_to_hsv(255, 164, 12, &h, &s, &v);
    CHECK(h > 35.0f && h < 42.0f && v > 0.99f);

    RgbConfig cfg;
    rgb_default_config(&cfg);
    cfg.brightness = 50;
    uint8_t leds[8][3];
    rgb_compute_8leds(&cfg, 0.0, 0.0f, leds);
    CHECK(leds[0][0] == 0 && leds[0][1] == 115 && leds[0][2] == 128);
    CHECK(leds[7][2] == 128);

    cfg.style = RGB_STYLE_OFF;
    rgb_compute_8leds(&cfg, 1.0, 0.5f, leds);
    for (int i = 0; i < 8; i++) CHECK(leds[i][0] == 0 && leds[i][1] == 0 && leds[i][2] == 0);

    CHECK(G_RGB_PRESETS_COUNT == 36);
    CHECK(G_SYS_DEFS_COUNT == 140);
    CHECK(SYS_SETTING_COUNT == 34);
    CHECK(TEX_CACHE_CAP == 48);
    CHECK(rgb_parse_style(rgb_style_name(RGB_STYLE_RAINBOW)) == RGB_STYLE_RAINBOW);
    CHECK(rgb_parse_style(rgb_style_name(RGB_STYLE_SYNTH)) == RGB_STYLE_SYNTH);
    CHECK(rgb_parse_style(rgb_style_name(RGB_STYLE_OFF)) == RGB_STYLE_OFF);

    sys_bg_start();
    sys_bg_flush();
    sys_bg_stop();
    bool found_ports = false, found_psp = false;
    for (int i = 0; i < G_SYS_DEFS_COUNT; i++) {
        if (strcmp(G_SYS_DEFS[i].name, "ports") == 0) found_ports = true;
        if (strcmp(G_SYS_DEFS[i].name, "ppsspp") == 0) found_psp = true;
    }
    CHECK(found_ports && found_psp);

    /* Controls Remap & Live Telemetry Host Tests */
    ButtonRemap rm;
    sys_remap_default(&rm);
    CHECK(!rm.overridden);
    CHECK(rm.phys_btn[0] == 1 && rm.phys_btn[1] == 0);
    CHECK(strcmp(sys_remap_btn_name(0), "A (Confirm)") == 0);

    PerfTelemetry pt;
    SysStatus st;
    memset(&pt, 0, sizeof(pt));
    memset(&st, 0, sizeof(st));
    st.wifi_up = true;
    snprintf(st.wifi_ssid, sizeof(st.wifi_ssid), "TestNet");
    sys_perf_sample(&pt, &st, 0.016);
    CHECK(pt.cpu_mhz > 0 && pt.ram_total_mb > 0 && pt.hist_head == 1);
    CHECK(pt.ui_fps > 50.0f);

    MediaState ms;
    media_init(&ms);
    ms.lrc_count = 3;
    ms.lrc[0].time_sec = 2.0;  snprintf(ms.lrc[0].text, 192, "Line 1");
    ms.lrc[1].time_sec = 10.5; snprintf(ms.lrc[1].text, 192, "Line 2");
    ms.lrc[2].time_sec = 25.0; snprintf(ms.lrc[2].text, 192, "Line 3");
    ms.pos_sec = 1.0;  CHECK(media_active_lrc_index(&ms) == 0);
    ms.pos_sec = 12.0; CHECK(media_active_lrc_index(&ms) == 1);
    ms.pos_sec = 30.0; CHECK(media_active_lrc_index(&ms) == 2);

    /* Game Exit / Crash / Freeze Classification Tests */
    GameExitInfo ge;
    sys_classify_game_exit("gba", 0, 0, 12.0, false, false, NULL, &ge);
    CHECK(!ge.had_issue && !ge.was_frozen && !ge.power_menu_req);

    sys_classify_game_exit("ports", 0, 11, 5.0, false, false, "Segfault in glDraw", &ge);
    CHECK(ge.had_issue && ge.term_sig == 11 && strstr(ge.reason, "memory error") != NULL);
    CHECK(strcmp(ge.detail, "Segfault in glDraw") == 0);

    sys_classify_game_exit("psp", 139, 0, 4.0, false, false, NULL, &ge);
    CHECK(ge.had_issue && ge.term_sig == 11);

    sys_classify_game_exit("ports", 127, 0, 3.0, false, false, "error while loading shared libraries", &ge);
    CHECK(ge.had_issue && ge.exit_code == 127);

    sys_classify_game_exit("ports", 0, 0, 0.8, false, false, NULL, &ge);
    CHECK(ge.had_issue && strstr(ge.reason, "immediately") != NULL);

    sys_classify_game_exit("tools", 0, 0, 0.4, false, false, NULL, &ge);
    CHECK(!ge.had_issue);

    sys_classify_game_exit("psx", 143, 0, 30.0, true, false, NULL, &ge);
    CHECK(ge.had_issue && ge.was_frozen && strstr(ge.reason, "responding") != NULL);

    sys_classify_game_exit("snes", 143, 0, 20.0, false, true, NULL, &ge);
    CHECK(!ge.had_issue && ge.power_menu_req);

    printf("ALL DLIIIV HOST TESTS PASSED (presets=%d, systems=%d)\n",
           G_RGB_PRESETS_COUNT, G_SYS_DEFS_COUNT);
    return 0;
}
