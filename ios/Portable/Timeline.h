#pragma once
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
#include <math.h>
#include <stdlib.h>
#include <stdint.h>

// Data ranges use inclusive start and exclusive end offsets.
typedef struct { double from, to; int64_t first, limit; } KPInterval;
typedef struct { KPInterval *items; int count; } KPIndex;
typedef struct {
    void *context;
    int64_t size, position, budget;
    int (*readAt)(void *, int64_t, uint8_t *, int);
} KPInput;

static int kpRead(void *opaque, uint8_t *out, int n) {
    KPInput *io=opaque;
    if (io->position>=io->size) return AVERROR_EOF;
    if (io->budget<=0) return AVERROR_EXIT;
    if (n>io->budget) n=(int)io->budget;
    int got=io->readAt(io->context,io->position,out,n);
    if (got<=0 || got>n) return AVERROR(EIO);
    io->position+=got; io->budget-=got; return got;
}

static int64_t kpSeek(void *opaque, int64_t off, int whence) {
    KPInput *io=opaque;
    whence &= ~AVSEEK_FORCE;
    if (whence==AVSEEK_SIZE) return io->size;
    int64_t base=whence==SEEK_SET ? 0 : whence==SEEK_CUR ? io->position : whence==SEEK_END ? io->size : -1;
    if (base<0 || off < -base || off>io->size-base) return AVERROR(EINVAL);
    return io->position=base+off;
}

static double kpSeconds(AVStream *s, const AVIndexEntry *e) {
    double zero=s->start_time==AV_NOPTS_VALUE?0:(double)s->start_time;
    return ((double)e->timestamp-zero)*av_q2d(s->time_base);
}

// Include all indexed audio tracks, including non-interleaved MP4 tracks.
// A missing dependency suppresses a span rather than estimating it by file size.
static int kpAudioBounds(AVStream *s, KPInterval *span, int64_t size) {
    int count=avformat_index_get_entries_count(s);
    if (!count) return 0;
    int lo=0,hi=count;
    while (lo<hi) {
        int mid=lo+(hi-lo)/2;
        if (kpSeconds(s,avformat_index_get_entry(s,mid))<span->from-0.25) lo=mid+1;
        else hi=mid;
    }
    for (int i=lo>0?lo-1:0;i<count;i++) {
        const AVIndexEntry *e=avformat_index_get_entry(s,i);
        if (e->pos<0 || e->size<=0 || e->pos>size-e->size) return 0;
        if (e->pos<span->first) span->first=e->pos;
        if (e->pos+e->size>span->limit) span->limit=e->pos+e->size;
        if (kpSeconds(s,e)>span->to+0.25) break;
    }
    return 1;
}

static KPIndex kpBuildIndex(KPInput *input, int mkv) {
    KPIndex result={0};
    AVFormatContext *fmt=avformat_alloc_context();
    const AVInputFormat *demux=av_find_input_format(mkv?"matroska":"mov");
    if (!fmt || !demux) { avformat_free_context(fmt); return result; }
    uint8_t *buffer=av_malloc(65536);
    AVIOContext *io=buffer?avio_alloc_context(buffer,65536,0,input,kpRead,NULL,kpSeek):NULL;
    if (!io) { av_free(buffer); avformat_free_context(fmt); return result; }
    fmt->pb=io;
    fmt->flags|=AVFMT_FLAG_CUSTOM_IO;
    fmt->protocol_whitelist=av_strdup("");
    if (avformat_open_input(&fmt,NULL,demux,NULL)<0) goto done;
    for (unsigned v=0;v<fmt->nb_streams;v++) {
        AVStream *s=fmt->streams[v];
        if (s->codecpar->codec_type!=AVMEDIA_TYPE_VIDEO || (s->disposition&AV_DISPOSITION_ATTACHED_PIC)) continue;
        // Matroska loads its Cues lazily on the first seek.
        if (mkv) av_seek_frame(fmt,(int)v,1,AVSEEK_FLAG_BACKWARD);
        int n=avformat_index_get_entries_count(s);
        if (n<2 || n>4000000) break;
        int *keys=malloc(sizeof(int)*n);
        if (!keys) break;
        int k=0;
        for (int i=0;i<n;i++) {
            const AVIndexEntry *e=avformat_index_get_entry(s,i);
            if ((e->flags&AVINDEX_KEYFRAME) && e->pos>=0 && e->pos<input->size &&
                (!k || e->pos>avformat_index_get_entry(s,keys[k-1])->pos)) keys[k++]=i;
        }
        if (k<2 || k>300000 || !(result.items=calloc(k,sizeof(KPInterval)))) { free(keys); break; }
        for (int j=0;j+1<k;j++) {
            const AVIndexEntry *a=avformat_index_get_entry(s,keys[j]);
            const AVIndexEntry *b=avformat_index_get_entry(s,keys[j+1]);
            // Keep a preroll GOP and enough following packets for reordering.
            int first=j>0?j-1:0;
            int last=j+2<k?j+2:k;
            KPInterval span={fmax(0,kpSeconds(s,a)),kpSeconds(s,b),
                avformat_index_get_entry(s,keys[first])->pos,
                last<k?avformat_index_get_entry(s,keys[last])->pos:input->size};
            if (!isfinite(span.from) || !isfinite(span.to) || span.to<=span.from ||
                span.limit<=span.first || span.limit>input->size) continue;
            int valid=1;
            if (!mkv) {
                for (unsigned i=0;i<fmt->nb_streams;i++) {
                    AVStream *track=fmt->streams[i];
                    if (track->codecpar->codec_type==AVMEDIA_TYPE_AUDIO &&
                        !kpAudioBounds(track,&span,input->size)) { valid=0; break; }
                }
            }
            if (valid) result.items[result.count++]=span;
        }
        free(keys); break;
    }
done:
    avformat_close_input(&fmt);
    av_freep(&io->buffer); avio_context_free(&io);
    return result;
}

static int kpCovered(KPInterval span, const uint32_t *missing, int blocks, int64_t blockSize) {
    if (span.first<0 || span.limit<=span.first || blockSize<=0) return 0;
    int64_t begin=span.first/blockSize, end=(span.limit-1)/blockSize+1;
    return end<=blocks && missing[begin]==missing[end];
}
