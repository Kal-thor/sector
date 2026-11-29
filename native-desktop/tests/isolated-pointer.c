/* SPDX-License-Identifier: GPL-2.0-or-later
 * Test-only KWin input client. Never connects to the user's compositor.
 * Protocol: KDE plasma-wayland-protocols v1.20.0 fake-input.xml (LGPL-2.1+).
 */
#include <wayland-client.h>
#include "fake-input-client.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static struct org_kde_kwin_fake_input *input;
static void global(void *data,struct wl_registry *registry,uint32_t name,const char *interface,uint32_t version) {
    (void)data;
    if(!strcmp(interface,"org_kde_kwin_fake_input") && version>=3)
        input=wl_registry_bind(registry,name,&org_kde_kwin_fake_input_interface,version>6?6:version);
}
static void removed(void *data,struct wl_registry *registry,uint32_t name){(void)data;(void)registry;(void)name;}
static const struct wl_registry_listener listener={global,removed};
int main(int argc,char **argv) {
    const char *home=getenv("HOME"),*display=getenv("WAYLAND_DISPLAY");
    if(argc!=5 || !home || !strstr(home,"/native-desktop/stage/host-bridge-") || !display || strcmp(display,"sector-test")) {
        fprintf(stderr,"Refusing input outside isolated Sector host\n");return 2;
    }
    struct wl_display *d=wl_display_connect(NULL);if(!d)return 3;
    struct wl_registry *r=wl_display_get_registry(d);
    wl_registry_add_listener(r,&listener,NULL);wl_display_roundtrip(d);
    if(!input){fprintf(stderr,"KWin fake input unavailable\n");return 4;}
    org_kde_kwin_fake_input_authenticate(input,"Sector isolated test","Verify native drag transport in disposable Plasma");
    wl_display_roundtrip(d);
    double x=atof(argv[1]),y=atof(argv[2]),tx=atof(argv[3]),ty=atof(argv[4]);
    org_kde_kwin_fake_input_pointer_motion_absolute(input,wl_fixed_from_double(x),wl_fixed_from_double(y));
    wl_display_roundtrip(d);usleep(200000);
    org_kde_kwin_fake_input_button(input,0x110,1);wl_display_roundtrip(d);usleep(150000);
    for(int i=1;i<=30;i++) {
        org_kde_kwin_fake_input_pointer_motion_absolute(input,wl_fixed_from_double(x+(tx-x)*i/30),wl_fixed_from_double(y+(ty-y)*i/30));
        wl_display_roundtrip(d);usleep(30000);
    }
    usleep(500000);
    org_kde_kwin_fake_input_button(input,0x110,0);wl_display_roundtrip(d);usleep(500000);
    wl_display_disconnect(d);return 0;
}
