/* SPDX-License-Identifier: GPL-2.0-or-later
 * Private KWin fake-input only. No uinput/X11/global input fallback. */
#include <wayland-client.h>
#include "fake-input-client.h"
#include <sys/stat.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <linux/input-event-codes.h>
static struct org_kde_kwin_fake_input *input;
static void global(void *data, struct wl_registry *r, uint32_t name, const char *iface, uint32_t version) {
    (void)data;
    if (!strcmp(iface,"org_kde_kwin_fake_input") && version >= 4)
        input=wl_registry_bind(r,name,&org_kde_kwin_fake_input_interface,version>6?6:version);
}
static void removed(void *d,struct wl_registry *r,uint32_t n){(void)d;(void)r;(void)n;}
static const struct wl_registry_listener listener={global,removed};
static void key(struct wl_display *d,unsigned code,unsigned state) {
    org_kde_kwin_fake_input_keyboard_key(input,code,state);wl_display_roundtrip(d);usleep(40000);
}
static int extent(const char *name,int fallback) {
    const char *value=getenv(name);if(!value)return fallback;
    char *end;long size=strtol(value,&end,10);
    return *end||size<1||size>4096?0:(int)size;
}
int main(int argc,char **argv) {
    const char *home=getenv("HOME"), *expected=getenv("SECTOR_EVERYDAY_HOME");
    const char *display=getenv("WAYLAND_DISPLAY"), *runtime=getenv("XDG_RUNTIME_DIR");
    char canonical[PATH_MAX], socket[PATH_MAX];struct stat st;
    if(argc<2 || !home || !expected || strcmp(home,expected) || !realpath(home,canonical)
       || strcmp(home,canonical) || !strstr(home,"/native-desktop/stage/host-bridge-")
       || !display || strcmp(display,"sector-test") || !runtime
       || snprintf(socket,sizeof socket,"%s/sector-test",runtime)>=(int)sizeof socket
       || lstat(socket,&st) || !S_ISSOCK(st.st_mode) || st.st_uid!=getuid()) {
        fprintf(stderr,"Refusing input outside isolated everyday host\n");return 2;
    }
    int pointer=(!strcmp(argv[1],"click")||!strcmp(argv[1],"double")||!strcmp(argv[1],"right")||!strcmp(argv[1],"move")||!strcmp(argv[1],"hover")||!strcmp(argv[1],"ctrl-right"));
    int keyboard=(!strcmp(argv[1],"escape")||!strcmp(argv[1],"right-key")||!strcmp(argv[1],"rename")||!strcmp(argv[1],"enter")||!strcmp(argv[1],"show-hidden")||!strcmp(argv[1],"draw-shortcut"));
    if ((!pointer&&!keyboard)||(pointer&&argc!=4)||(keyboard&&argc!=2))return 2;
    struct wl_display *d=wl_display_connect(socket);if(!d)return 3;
    struct wl_registry *r=wl_display_get_registry(d);wl_registry_add_listener(r,&listener,NULL);wl_display_roundtrip(d);
    if(!input)return 4;
    org_kde_kwin_fake_input_authenticate(input,"Sector everyday checks","Input only into disposable private compositor");wl_display_roundtrip(d);
    if(pointer) {
        const int width=extent("SECTOR_EVERYDAY_WIDTH",1024),height=extent("SECTOR_EVERYDAY_HEIGHT",768);
        char *end;double x=strtod(argv[2],&end);if(*end||!(x>=0&&x<width))return 2;
        double y=strtod(argv[3],&end);if(*end||!(y>=0&&y<height))return 2;
        org_kde_kwin_fake_input_pointer_motion_absolute(input,wl_fixed_from_double(x),wl_fixed_from_double(y));wl_display_roundtrip(d);usleep(180000);
        unsigned b=(!strcmp(argv[1],"right")||!strcmp(argv[1],"ctrl-right"))?BTN_RIGHT:BTN_LEFT;
        int ctrl=!strcmp(argv[1],"ctrl-right");if(ctrl){key(d,KEY_LEFTCTRL,1);usleep(60000);}
        int count=(!strcmp(argv[1],"move")||!strcmp(argv[1],"hover"))?0:!strcmp(argv[1],"double")?2:1;
        for(int i=0;i<count;i++) {org_kde_kwin_fake_input_button(input,b,1);wl_display_roundtrip(d);usleep(40000);
            org_kde_kwin_fake_input_button(input,b,0);wl_display_roundtrip(d);usleep(90000);}
        if(ctrl)key(d,KEY_LEFTCTRL,0);
        if(!strcmp(argv[1],"hover")) {
            usleep(1000000);
            org_kde_kwin_fake_input_pointer_motion_absolute(input,wl_fixed_from_int(500),wl_fixed_from_int(700));
            wl_display_roundtrip(d);usleep(1200000);
        }
    } else if(!strcmp(argv[1],"rename")) {
        /* Caller has explicitly focused a disposable text fixture. Rename to
         * a fixed lowercase name; never type arbitrary commands. */
        key(d,KEY_F2,1);key(d,KEY_F2,0);usleep(600000);
        key(d,KEY_LEFTCTRL,1);key(d,KEY_A,1);key(d,KEY_A,0);key(d,KEY_LEFTCTRL,0);
        unsigned letters[]={KEY_E,KEY_V,KEY_E,KEY_R,KEY_Y,KEY_D,KEY_A,KEY_Y,KEY_MINUS,KEY_R,KEY_E,KEY_N,KEY_A,KEY_M,KEY_E,KEY_D,KEY_DOT,KEY_T,KEY_X,KEY_T};
        for(unsigned i=0;i<sizeof letters/sizeof letters[0];i++){key(d,letters[i],1);key(d,letters[i],0);}
        key(d,KEY_ENTER,1);key(d,KEY_ENTER,0);
    } else if(!strcmp(argv[1],"show-hidden")) {
        /* Dolphin's "Show Hidden Files" toggle (Ctrl+H). Kept after the rename
         * branch: panel_session.py patches the code just before "rename". */
        key(d,KEY_LEFTCTRL,1);key(d,KEY_H,1);key(d,KEY_H,0);key(d,KEY_LEFTCTRL,0);
    } else if(!strcmp(argv[1],"draw-shortcut")) {
        /* Sector "draw a new fence" default shortcut, Meta+Shift+N. */
        key(d,KEY_LEFTMETA,1);key(d,KEY_LEFTSHIFT,1);key(d,KEY_N,1);key(d,KEY_N,0);key(d,KEY_LEFTSHIFT,0);key(d,KEY_LEFTMETA,0);
    } else {unsigned k=!strcmp(argv[1],"escape")?KEY_ESC:!strcmp(argv[1],"enter")?KEY_ENTER:KEY_RIGHT;key(d,k,1);key(d,k,0);}
    wl_display_disconnect(d);return 0;
}
