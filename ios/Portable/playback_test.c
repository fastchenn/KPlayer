// Headless host regression. Use the same URI scheme and seek commands as iOS.
#include "Geometry.h"
#include <mpv/client.h>
#include <mpv/stream_cb.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static int64_t length(void *ctx) {
    FILE *f=ctx; int64_t previous=ftello(f);
    fseeko(f,0,SEEK_END); int64_t total=ftello(f);
    fseeko(f,previous,SEEK_SET); return total;
}
static int64_t read_bytes(void *ctx,char *out,uint64_t n) {
    return fread(out,1,n>4096?4096:n,ctx);
}
static int64_t reposition(void *ctx,int64_t pos) {
    return fseeko(ctx,pos,SEEK_SET)==0?pos:-1;
}
static void close_media(void *ctx) { fclose(ctx); }
static int open_media(void *ctx,char *uri,mpv_stream_cb_info *i) {
    assert(!strcmp(uri,"kplayer://test"));
    i->cookie=fopen(ctx,"rb"); assert(i->cookie);
    i->read_fn=read_bytes; i->seek_fn=reposition; i->size_fn=length; i->close_fn=close_media;
    return 0;
}
static void wait_event(mpv_handle *m,mpv_event_id id) {
    for (int n=0;n<100;n++) {
        mpv_event *e=mpv_wait_event(m,0.2);
        if (e->event_id==id) return;
        if (e->event_id==MPV_EVENT_END_FILE) {
            fprintf(stderr,"end file: %s\n",mpv_error_string(((mpv_event_end_file *)e->data)->error));
            abort();
        }
    }
    fprintf(stderr,"timeout %s\n",mpv_event_name(id)); abort();
}
int main(int argc,char **argv) {
    assert(argc==4);
    mpv_handle *m=mpv_create(); assert(m);
    mpv_set_option_string(m,"config","no");
    mpv_set_option_string(m,"pause","yes");
    mpv_set_option_string(m,"vo","null");
    mpv_set_option_string(m,"ao","null");
    mpv_set_option_string(m,"sub-auto","no");
    mpv_set_option_string(m,"keep-open","yes");
    assert(mpv_initialize(m)>=0);
    assert(mpv_stream_cb_add_ro(m,"kplayer",argv[1],open_media)>=0);
    const char *load[]={"loadfile","kplayer://test","replace",NULL};
    assert(mpv_command_async(m,0,load)>=0);
    wait_event(m,MPV_EVENT_FILE_LOADED); wait_event(m,MPV_EVENT_PLAYBACK_RESTART);
    const char *sub[]={"sub-add",argv[2],"select","test",NULL};
    assert(mpv_command(m,sub)>=0);
    for (int i=0;i<3;i++) {
        double width=i==1?748:346;
        double fraction=i==0?2./3.:i==1?1./6.:.5;
        double goal=kpSeekTime(2+(width-4)*fraction,width,12);
        assert(fabs(goal-(i==0?8:i==1?2:6))<0.001);
        char at[32]; snprintf(at,sizeof at,"%.3f",goal);
        const char *seek[]={"seek",at,"absolute+exact",NULL};
        assert(mpv_command_async(m,0,seek)>=0);
        wait_event(m,MPV_EVENT_SEEK); wait_event(m,MPV_EVENT_PLAYBACK_RESTART);
        double t=0; assert(mpv_get_property(m,"time-pos",MPV_FORMAT_DOUBLE,&t)>=0);
        assert(t>atof(at)-0.15 && t<atof(at)+0.15);
        char *text=mpv_get_property_string(m,"sub-text");
        assert(text && strstr(text,argv[3])); mpv_free(text);
    }
    mpv_terminate_destroy(m);
    printf("PASS: %s and %s, exact seeks to 8, 2, 6 seconds, subtitle text verified\n",argv[1],argv[2]);
}
