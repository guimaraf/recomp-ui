/* Installed discs: Play waits for every required disc, one click installs all
 * selected images in order, and the boot disc becomes the mounted one. */
#include "launcher_model.c"
#include "launcher_sdlcompat.h"

#include <stdio.h>
#include <string.h>

/* Pulled in by the model TU; unrelated here. */
void launcher_binds_set_zapper(int a, int b);
void launcher_binds_set_zapper(int a, int b) { (void)a; (void)b; }

static int fails;
static void expect(int cond, const char* what) {
    if (cond) { printf("ok: %s\n", what); return; }
    fprintf(stderr, "FAIL: %s\n", what);
    ++fails;
}

static int state[2], bios_row;
static char ran[2][64];
static int order[4], runs, fail_index = -1;

static int get(int i, RecompLauncherCDiscInstall* d) {
    snprintf(d->name, sizeof(d->name), "Disc %d", i + 1);
    d->state = state[i];
    d->required = i == 0;
    d->boot = i == 0 && !bios_row;
    d->bios = i == 0 && bios_row;
    d->wanted = i == 1;
    if (i == 0) snprintf(d->source, sizeof(d->source), "%s", "old.cue");
    return 1;
}
static int run(int i, const char* source, char* out, size_t cap, char* err, size_t err_cap,
               RecompLauncherCPrepareProgressFn progress, void* ctx) {
    order[runs++] = i;
    snprintf(ran[i], sizeof(ran[i]), "%s", source);
    progress(ctx, 0.5f, "Copying");
    if (i == fail_index) { snprintf(err, err_cap, "wrong disc"); return 0; }
    state[i] = RECOMP_DISC_INSTALLED;
    snprintf(out, cap, "disc_install_test_%d.map", i);
    return 1;
}
static void drain(LauncherModel* m) {
    for (int i = 0; i < 5000 && m->setup_preparing; ++i) {
        launcher_model_poll_prepare_disc(m);
        SDL_Delay(1);
    }
}

int main(void) {
    static LauncherModel m;
    memset(&m, 0, sizeof(m));
    m.num_disc_installs = 2;
    m.disc_install_get_cb = get;
    m.disc_install_run_cb = run;
    launcher_model_refresh_disc_installs(&m);
    expect(!launcher_model_disc_installs_ready(&m), "a missing required disc blocks Play");
    expect(!strcmp(m.disc_install_source[0], "old.cue"), "the image used before is suggested");
    launcher_model_set_disc_install_source(&m, 1, "ex2.cue");
    launcher_model_set_disc_install_source(&m, 7, "x");
    launcher_model_refresh_disc_installs(&m);
    expect(!strcmp(m.disc_install_source[1], "ex2.cue"), "a refresh keeps the player's choice");

    fail_index = 1;
    m.disc_install_open = true;
    launcher_model_start_disc_installs(&m);
    expect(m.setup_preparing, "installing runs in the background");
    expect(!launcher_model_can_start_disc_installs(&m), "no second job while one runs");
    drain(&m);
    expect(runs == 2 && order[0] == 0 && order[1] == 1, "every selected disc runs, in order");
    expect(!strcmp(ran[0], "old.cue") && !strcmp(ran[1], "ex2.cue"), "each from its own image");
    expect(!strcmp(m.rom_full, "disc_install_test_0.map"), "the boot disc is what Play mounts");
    expect(launcher_model_disc_installs_ready(&m), "an optional failure does not block Play");
    expect(m.disc_install_open && !strcmp(m.disc_install_error[1], "wrong disc"),
           "the failure stays on screen with its reason");

    fail_index = -1;
    launcher_model_start_disc_installs(&m);
    drain(&m);
    expect(runs == 3 && order[2] == 1, "a retry only installs what is missing");
    expect(!m.disc_install_open && !m.disc_install_error[1][0], "the window closes when all are in place");
    expect(!strcmp(m.rom_full, "disc_install_test_0.map"), "an optional disc never becomes the boot disc");
    expect(!launcher_model_can_start_disc_installs(&m), "nothing left to install");

    /* The BIOS row: required, and its copy becomes the BIOS in use. */
    memset(&m, 0, sizeof(m));
    bios_row = 1;
    state[0] = RECOMP_DISC_MISSING;
    m.num_disc_installs = 1;
    m.disc_install_get_cb = get;
    m.disc_install_run_cb = run;
    m.host_persists_paths = true;
    launcher_model_refresh_disc_installs(&m);
    launcher_model_start_disc_installs(&m);
    drain(&m);
    expect(strstr(m.s.bios_path, "disc_install_test_0.map") != NULL, "the installed BIOS is the one in use");
    expect(!m.rom_full[0], "a BIOS never becomes the boot disc");

    memset(&m, 0, sizeof(m));
    expect(launcher_model_disc_installs_ready(&m), "hosts without the feature are unaffected");
    FILE* sidecar = fopen("disc.cfg", "r");
    expect(!sidecar, "an installed disc writes no path files");
    if (sidecar) fclose(sidecar);
    return fails ? 1 : 0;
}
