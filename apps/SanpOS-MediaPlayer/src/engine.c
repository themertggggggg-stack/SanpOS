/* engine.c - SanpOS Media Player playback engine.
   Threads: reader (demux) -> video decoder / audio decoder.  The master clock is the wall clock; audio is slaved to it
   (the audio callback holds back or skips samples to stay within ~50-150 ms of the clock), so a slow decoder can never
   freeze the clock. */
#include <SDL.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
#include <libavutil/imgutils.h>
#include <libavutil/display.h>
#include <libavutil/opt.h>
#include <libavutil/mathematics.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "engine.h"

#define VF_N 6
#define PQ_CAP 500
#define MAXW 1280
#define MAXH 720

typedef struct { AVPacket **pk; int *ser; int cap, rd, wr, n; SDL_mutex *mu; SDL_cond *cv; } PQ;
typedef struct { uint8_t *data[4]; int linesize[4]; double pts; int ser; } VF;

static AVPacket flush_pkt_s, eof_pkt_s;
static AVPacket *FLUSH = &flush_pkt_s, *EOFP = &eof_pkt_s;

struct Video {
    SDL_Renderer *rend;
    AVFormatContext *fc;
    int vi, ai;
    AVCodecContext *vc, *ac;
    AVStream *vs, *as;
    double dur;
    int dw, dh, dispw, disph, rot;
    SDL_Texture *tex;
    char desc[200];
    volatile int abort_, serial, seek_req, eof, v_done, a_done;
    double seek_target;
    volatile double skip_until;
    SDL_Thread *th_read, *th_v, *th_a;
    PQ vq, aq;
    SDL_mutex *mu;                      /* frame ring + clock */
    VF fr[VF_N]; int f_rd, f_wr, f_n;
    /* clock */
    int clock_ok, paused; double base_pts, pause_pts; Uint64 base_ticks;
    int ended;
    /* audio */
    SDL_AudioDeviceID adev; int a_rate, a_ok; SDL_mutex *amu;
    uint8_t *aring; int a_cap, a_rd, a_wr, a_fill; double a_head; int a_head_ok;
    float vol;
};

/* ----------------------------------------------------------------------------------------------- packet queue */
static void pq_init(PQ *q) { q->cap = PQ_CAP; q->pk = (AVPacket **)calloc(q->cap, sizeof(AVPacket *)); q->ser = (int *)calloc(q->cap, sizeof(int)); q->rd = q->wr = q->n = 0; q->mu = SDL_CreateMutex(); q->cv = SDL_CreateCond(); }
static void pq_free_pkt(AVPacket *p) { if (p && p != FLUSH && p != EOFP) av_packet_free(&p); }
static void pq_clear(PQ *q) { SDL_LockMutex(q->mu); while (q->n) { pq_free_pkt(q->pk[q->rd]); q->rd = (q->rd + 1) % q->cap; q->n--; } q->rd = q->wr = 0; SDL_UnlockMutex(q->mu); }
static void pq_destroy(PQ *q) { pq_clear(q); free(q->pk); free(q->ser); SDL_DestroyMutex(q->mu); SDL_DestroyCond(q->cv); }
static int pq_count(PQ *q) { int n; SDL_LockMutex(q->mu); n = q->n; SDL_UnlockMutex(q->mu); return n; }
static void pq_push(PQ *q, AVPacket *p, int ser)
{
    SDL_LockMutex(q->mu);
    if (q->n < q->cap) { q->pk[q->wr] = p; q->ser[q->wr] = ser; q->wr = (q->wr + 1) % q->cap; q->n++; SDL_CondSignal(q->cv); }
    else pq_free_pkt(p);
    SDL_UnlockMutex(q->mu);
}
static AVPacket *pq_pop(PQ *q, int *ser, volatile int *abort_)
{
    AVPacket *p = NULL;
    SDL_LockMutex(q->mu);
    while (!q->n && !*abort_) SDL_CondWaitTimeout(q->cv, q->mu, 20);
    if (q->n) { p = q->pk[q->rd]; *ser = q->ser[q->rd]; q->rd = (q->rd + 1) % q->cap; q->n--; }
    SDL_UnlockMutex(q->mu);
    return p;
}

/* ---------------------------------------------------------------------------------------------------- clock */
static double clk_raw(Video *v)
{
    if (v->paused) return v->pause_pts;
    return v->base_pts + (double)(SDL_GetTicks64() - v->base_ticks) / 1000.0;
}
static double clk(Video *v) { double c; SDL_LockMutex(v->mu); c = v->clock_ok ? clk_raw(v) : v->pause_pts; SDL_UnlockMutex(v->mu); return c; }

/* ------------------------------------------------------------------------------------------------------ audio */
static void audio_cb(void *ud, Uint8 *out, int len)
{
    Video *v = (Video *)ud; int n, i; double bps, cnow;
    memset(out, 0, (size_t)len);
    if (v->paused || !v->clock_ok) return;
    bps = (double)v->a_rate * 4.0;
    cnow = clk(v);                                   /* take the clock BEFORE the audio lock (lock order: mu, then amu) */
    SDL_LockMutex(v->amu);
    if (v->a_head_ok) {
        double err = v->a_head - cnow;
        if (err > 0.06) { SDL_UnlockMutex(v->amu); return; }                  /* audio ahead: wait (silence) */
        if (err < -0.15 && v->a_fill > 0) {                                     /* audio late: skip forward */
            int drop = (int)(-err * bps) & ~3; if (drop > v->a_fill) drop = v->a_fill;
            v->a_rd = (v->a_rd + drop) % v->a_cap; v->a_fill -= drop; v->a_head += drop / bps;
        }
    }
    n = len < v->a_fill ? len : v->a_fill; n &= ~3;
    for (i = 0; i < n; i += 2) {
        int s = *(int16_t *)(v->aring + ((v->a_rd + i) % v->a_cap));
        s = (int)(s * v->vol);
        *(int16_t *)(out + i) = (int16_t)s;
    }
    v->a_rd = (v->a_rd + n) % v->a_cap; v->a_fill -= n; if (v->a_head_ok) v->a_head += n / bps;
    SDL_UnlockMutex(v->amu);
}
static void a_clear(Video *v) { SDL_LockMutex(v->amu); v->a_rd = v->a_wr = v->a_fill = 0; v->a_head_ok = 0; SDL_UnlockMutex(v->amu); }

/* ------------------------------------------------------------------------------------------------ threads */
static int read_thread(void *arg)
{
    Video *v = (Video *)arg;
    while (!v->abort_) {
        AVPacket *p; int ret;
        if (v->seek_req) {
            double t; int ser;
            SDL_LockMutex(v->mu); t = v->seek_target; v->seek_req = 0; ser = v->serial; SDL_UnlockMutex(v->mu);
            av_seek_frame(v->fc, -1, (int64_t)(t * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
            pq_clear(&v->vq); pq_clear(&v->aq);
            if (v->vi >= 0) pq_push(&v->vq, FLUSH, ser);
            if (v->ai >= 0) pq_push(&v->aq, FLUSH, ser);
            v->eof = 0;
            continue;
        }
        if (v->eof || pq_count(&v->vq) >= PQ_CAP - 4 || pq_count(&v->aq) >= PQ_CAP - 4) { SDL_Delay(8); continue; }
        p = av_packet_alloc(); if (!p) { SDL_Delay(20); continue; }
        ret = av_read_frame(v->fc, p);
        if (ret < 0) {
            av_packet_free(&p);
            if (ret == AVERROR_EOF || (v->fc->pb && avio_feof(v->fc->pb))) {
                if (v->vi >= 0) pq_push(&v->vq, EOFP, v->serial);
                if (v->ai >= 0) pq_push(&v->aq, EOFP, v->serial);
                v->eof = 1;
            } else SDL_Delay(20);
            continue;
        }
        if (p->stream_index == v->vi) pq_push(&v->vq, p, v->serial);
        else if (p->stream_index == v->ai) pq_push(&v->aq, p, v->serial);
        else av_packet_free(&p);
    }
    return 0;
}

static int video_thread(void *arg)
{
    Video *v = (Video *)arg;
    AVFrame *f = av_frame_alloc();
    struct SwsContext *sws = NULL;
    int ser = 0;
    while (!v->abort_) {
        int pser; AVPacket *p = pq_pop(&v->vq, &pser, &v->abort_);
        if (!p) continue;
        if (p == FLUSH) { avcodec_flush_buffers(v->vc); ser = pser; v->v_done = 0; continue; }
        if (p == EOFP) { avcodec_send_packet(v->vc, NULL); ser = pser; }
        else { ser = pser; avcodec_send_packet(v->vc, p); av_packet_free(&p); }
        while (!v->abort_ && avcodec_receive_frame(v->vc, f) >= 0) {
            double pts = f->best_effort_timestamp == AV_NOPTS_VALUE ? 0 : f->best_effort_timestamp * av_q2d(v->vs->time_base);
            if (ser == v->serial) {
                if (v->skip_until >= 0 && pts < v->skip_until - 0.002) { av_frame_unref(f); continue; }
                v->skip_until = -1;
                while (!v->abort_ && ser == v->serial) {
                    int idx = -1;
                    SDL_LockMutex(v->mu);
                    if (v->f_n < VF_N) idx = v->f_wr;
                    SDL_UnlockMutex(v->mu);
                    if (idx >= 0) {
                        VF *s = &v->fr[idx];                       /* convert outside the lock: the audio callback needs the clock */
                        sws = sws_getCachedContext(sws, f->width, f->height, (enum AVPixelFormat)f->format, v->dw, v->dh, AV_PIX_FMT_YUV420P, SWS_BILINEAR, NULL, NULL, NULL);
                        if (sws) sws_scale(sws, (const uint8_t *const *)f->data, f->linesize, 0, f->height, s->data, s->linesize);
                        SDL_LockMutex(v->mu);
                        if (ser == v->serial && v->f_wr == idx && v->f_n < VF_N) { s->pts = pts; s->ser = ser; v->f_wr = (v->f_wr + 1) % VF_N; v->f_n++; }
                        SDL_UnlockMutex(v->mu);
                        break;
                    }
                    SDL_Delay(3);
                }
            }
            av_frame_unref(f);
        }
        if (p == EOFP) { v->v_done = 1; }
    }
    if (sws) sws_freeContext(sws);
    av_frame_free(&f);
    return 0;
}

static int audio_thread(void *arg)
{
    Video *v = (Video *)arg;
    AVFrame *f = av_frame_alloc();
    SwrContext *swr = NULL; uint8_t *buf = NULL; int bufsz = 0, ser = 0;
    while (!v->abort_) {
        int pser; AVPacket *p = pq_pop(&v->aq, &pser, &v->abort_);
        if (!p) continue;
        if (p == FLUSH) { avcodec_flush_buffers(v->ac); if (swr) swr_free(&swr); a_clear(v); ser = pser; v->a_done = 0; continue; }
        if (p == EOFP) { avcodec_send_packet(v->ac, NULL); ser = pser; }
        else { ser = pser; avcodec_send_packet(v->ac, p); av_packet_free(&p); }
        while (!v->abort_ && avcodec_receive_frame(v->ac, f) >= 0) {
            double pts; int64_t inl, outn; int got, bytes;
            if (ser != v->serial) { av_frame_unref(f); continue; }
            pts = f->best_effort_timestamp == AV_NOPTS_VALUE ? -1 : f->best_effort_timestamp * av_q2d(v->as->time_base);
            if (v->skip_until >= 0 && pts >= 0 && pts + (double)f->nb_samples / (f->sample_rate ? f->sample_rate : 44100) < v->skip_until) { av_frame_unref(f); continue; }
            if (!swr) {
                inl = f->channel_layout ? (int64_t)f->channel_layout : av_get_default_channel_layout(f->channels);
                swr = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, v->a_rate, inl, (enum AVSampleFormat)f->format, f->sample_rate, 0, NULL);
                if (!swr || swr_init(swr) < 0) { if (swr) swr_free(&swr); av_frame_unref(f); continue; }
            }
            outn = av_rescale_rnd(swr_get_delay(swr, f->sample_rate) + f->nb_samples, v->a_rate, f->sample_rate, AV_ROUND_UP) + 64;
            bytes = (int)outn * 4;
            if (bytes > bufsz) { free(buf); buf = (uint8_t *)malloc((size_t)bytes); bufsz = buf ? bytes : 0; }
            if (!buf) { av_frame_unref(f); continue; }
            got = swr_convert(swr, &buf, (int)outn, (const uint8_t **)f->extended_data, f->nb_samples);
            if (got > 0) {
                int total = got * 4, done = 0;
                while (done < total && !v->abort_ && ser == v->serial) {
                    int chunk;
                    SDL_LockMutex(v->amu);
                    chunk = v->a_cap - v->a_fill; if (chunk > total - done) chunk = total - done; chunk &= ~3;
                    if (chunk > 0) {
                        int k;
                        if (v->a_fill == 0 && !v->a_head_ok && pts >= 0) { v->a_head = pts + (double)done / (v->a_rate * 4.0); v->a_head_ok = 1; }
                        for (k = 0; k < chunk; k++) v->aring[(v->a_wr + k) % v->a_cap] = buf[done + k];
                        v->a_wr = (v->a_wr + chunk) % v->a_cap; v->a_fill += chunk; done += chunk;
                    }
                    SDL_UnlockMutex(v->amu);
                    if (chunk <= 0) SDL_Delay(5);
                }
            }
            av_frame_unref(f);
        }
        if (p == EOFP) v->a_done = 1;
    }
    if (swr) swr_free(&swr);
    free(buf); av_frame_free(&f);
    return 0;
}

/* ----------------------------------------------------------------------------------------------------- API */
static void set_err(char *e, int n, const char *s) { if (e && n) { strncpy(e, s, (size_t)n - 1); e[n - 1] = 0; } }

Video *V_Open(const char *path, SDL_Renderer *r, char *err, int errsz)
{
    Video *v = (Video *)calloc(1, sizeof *v);
    int i; const AVCodec *c; SDL_AudioSpec want, have;
    if (!v) return NULL;
    v->rend = r; v->vi = v->ai = -1; v->vol = 0.8f; v->skip_until = -1; v->paused = 1; v->serial = 1;
    if (!FLUSH->data) { av_init_packet(FLUSH); av_init_packet(EOFP); FLUSH->data = (uint8_t *)"F"; EOFP->data = (uint8_t *)"E"; }
    if (avformat_open_input(&v->fc, path, NULL, NULL) < 0) { set_err(err, errsz, "Cannot open the file."); free(v); return NULL; }
    if (avformat_find_stream_info(v->fc, NULL) < 0) { set_err(err, errsz, "Cannot read the stream info."); avformat_close_input(&v->fc); free(v); return NULL; }
    for (i = 0; i < (int)v->fc->nb_streams; i++) {
        AVStream *s = v->fc->streams[i];
        if (s->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && v->vi < 0 && !(s->disposition & AV_DISPOSITION_ATTACHED_PIC)) v->vi = i;
        if (s->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && v->ai < 0) v->ai = i;
    }
    if (v->vi < 0 && v->ai < 0) { set_err(err, errsz, "No playable audio or video stream."); avformat_close_input(&v->fc); free(v); return NULL; }
    v->dur = v->fc->duration > 0 ? (double)v->fc->duration / AV_TIME_BASE : 0;
    v->desc[0] = 0;
    if (v->vi >= 0) {
        AVStream *s = v->fc->streams[v->vi]; AVRational sar; double ar = 1.0; int32_t *dm;
        v->vs = s; c = avcodec_find_decoder(s->codecpar->codec_id);
        v->vc = c ? avcodec_alloc_context3(c) : NULL;
        if (!v->vc || avcodec_parameters_to_context(v->vc, s->codecpar) < 0 || avcodec_open2(v->vc, c, NULL) < 0) {
            set_err(err, errsz, "No decoder for this video format."); if (v->vc) avcodec_free_context(&v->vc); avformat_close_input(&v->fc); free(v); return NULL;
        }
        v->vc->thread_count = 2;
        sar = av_guess_sample_aspect_ratio(v->fc, s, NULL); if (sar.num > 0 && sar.den > 0) ar = av_q2d(sar);
        v->dw = s->codecpar->width; v->dh = s->codecpar->height;
        if (v->dw > MAXW || v->dh > MAXH) { double k = fmin((double)MAXW / v->dw, (double)MAXH / v->dh); v->dw = (int)(v->dw * k); v->dh = (int)(v->dh * k); }
        v->dw &= ~1; v->dh &= ~1; if (v->dw < 2) v->dw = 2; if (v->dh < 2) v->dh = 2;
        v->dispw = (int)(v->dw * ar + .5); v->disph = v->dh;
        dm = (int32_t *)av_stream_get_side_data(s, AV_PKT_DATA_DISPLAYMATRIX, NULL);
        if (dm) { double th = -av_display_rotation_get(dm); int q = (int)floor(th / 90.0 + 0.5); v->rot = ((q % 4) + 4) % 4 * 90; }
        if (v->rot == 90 || v->rot == 270) { int t = v->dispw; v->dispw = v->disph; v->disph = t; }
        v->tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, v->dw, v->dh);
        for (i = 0; i < VF_N; i++) av_image_alloc(v->fr[i].data, v->fr[i].linesize, v->dw, v->dh, AV_PIX_FMT_YUV420P, 32);
        snprintf(v->desc, sizeof v->desc, "%s %dx%d", avcodec_get_name(s->codecpar->codec_id), s->codecpar->width, s->codecpar->height);
    }
    if (v->ai >= 0) {
        AVStream *s = v->fc->streams[v->ai]; v->as = s; c = avcodec_find_decoder(s->codecpar->codec_id);
        v->ac = c ? avcodec_alloc_context3(c) : NULL;
        if (v->ac && (avcodec_parameters_to_context(v->ac, s->codecpar) < 0 || avcodec_open2(v->ac, c, NULL) < 0)) avcodec_free_context(&v->ac);
        if (!v->ac) v->ai = -1;
    }
    if (v->ai >= 0) {
        SDL_zero(want); want.freq = 48000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb; want.userdata = v;
        v->adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (v->adev) {
            v->a_rate = have.freq; v->a_ok = (have.format == AUDIO_S16SYS && have.channels == 2);
            if (v->a_ok) { v->a_cap = v->a_rate * 4 * 2; v->aring = (uint8_t *)malloc((size_t)v->a_cap); v->amu = SDL_CreateMutex(); }
            if (!v->a_ok || !v->aring) { SDL_CloseAudioDevice(v->adev); v->adev = 0; v->a_ok = 0; }
        }
        if (!v->a_ok) { if (v->ac) avcodec_free_context(&v->ac); v->ai = -1; }
        else { char t[60]; snprintf(t, sizeof t, "%s%s", v->desc[0] ? " / " : "", avcodec_get_name(v->as->codecpar->codec_id)); strncat(v->desc, t, sizeof v->desc - strlen(v->desc) - 1); }
    }
    if (v->vi < 0 && v->ai < 0) { set_err(err, errsz, "Audio device not available and there is no video."); v->abort_ = 1; V_Close(v); return NULL; }
    v->mu = SDL_CreateMutex();
    pq_init(&v->vq); pq_init(&v->aq);
    v->th_read = SDL_CreateThread(read_thread, "smp_read", v);
    if (v->vi >= 0) v->th_v = SDL_CreateThread(video_thread, "smp_video", v);
    if (v->ai >= 0) v->th_a = SDL_CreateThread(audio_thread, "smp_audio", v);
    if (v->adev) SDL_PauseAudioDevice(v->adev, 0);
    return v;
}

void V_Close(Video *v)
{
    int i;
    if (!v) return;
    v->abort_ = 1;
    if (v->adev) SDL_PauseAudioDevice(v->adev, 1);
    if (v->th_read) SDL_WaitThread(v->th_read, NULL);
    if (v->th_v) SDL_WaitThread(v->th_v, NULL);
    if (v->th_a) SDL_WaitThread(v->th_a, NULL);
    if (v->adev) SDL_CloseAudioDevice(v->adev);
    if (v->vq.pk) pq_destroy(&v->vq);
    if (v->aq.pk) pq_destroy(&v->aq);
    for (i = 0; i < VF_N; i++) if (v->fr[i].data[0]) av_freep(&v->fr[i].data[0]);
    if (v->tex) SDL_DestroyTexture(v->tex);
    if (v->vc) avcodec_free_context(&v->vc);
    if (v->ac) avcodec_free_context(&v->ac);
    if (v->fc) avformat_close_input(&v->fc);
    if (v->mu) SDL_DestroyMutex(v->mu);
    if (v->amu) SDL_DestroyMutex(v->amu);
    free(v->aring); free(v);
}

int V_Poll(Video *v)
{
    int changed = 0; double c;
    if (!v) return 0;
    if (v->vi < 0) {                                   /* audio only: start the clock when audio data is ready */
        if (!v->clock_ok) {
            int ready; double head;
            SDL_LockMutex(v->amu); ready = v->a_head_ok && (v->a_fill > v->a_rate || v->a_done); head = v->a_head; SDL_UnlockMutex(v->amu);
            if (ready) {
                SDL_LockMutex(v->mu);
                if (!v->clock_ok) { v->base_pts = v->pause_pts = head; v->base_ticks = SDL_GetTicks64(); v->clock_ok = 1; }
                SDL_UnlockMutex(v->mu);
            }
        }
    } else {
        for (;;) {
            VF *s; int n, due = 0;
            SDL_LockMutex(v->mu);
            n = v->f_n;
            if (n && v->fr[v->f_rd].ser != v->serial) { v->f_rd = (v->f_rd + 1) % VF_N; v->f_n--; SDL_UnlockMutex(v->mu); continue; }   /* stale */
            if (!n) { SDL_UnlockMutex(v->mu); break; }
            s = &v->fr[v->f_rd];
            if (!v->clock_ok) {
                v->base_pts = v->pause_pts = s->pts; v->base_ticks = SDL_GetTicks64(); v->clock_ok = 1; due = 1;
            } else if (!v->paused) {
                c = clk_raw(v); due = s->pts <= c + 0.004;
                if (due && n > 1) { VF *nx = &v->fr[(v->f_rd + 1) % VF_N]; if (nx->ser == v->serial && nx->pts <= c) { v->f_rd = (v->f_rd + 1) % VF_N; v->f_n--; SDL_UnlockMutex(v->mu); continue; } }   /* late: skip */
            }
            if (due) {
                SDL_UpdateYUVTexture(v->tex, NULL, s->data[0], s->linesize[0], s->data[1], s->linesize[1], s->data[2], s->linesize[2]);
                v->f_rd = (v->f_rd + 1) % VF_N; v->f_n--; changed = 1;
            }
            SDL_UnlockMutex(v->mu);
            break;
        }
    }
    /* end of media */
    if (!v->ended && v->eof) {
        int vdone = (v->vi < 0) || (v->v_done && v->f_n == 0 && pq_count(&v->vq) == 0);
        int adone = (v->ai < 0) || (v->a_done && v->a_fill == 0);
        if (vdone && adone && v->clock_ok && (v->dur <= 0 || clk(v) >= v->dur - 0.5 || v->f_n == 0)) v->ended = 1;
    }
    return changed;
}

SDL_Texture *V_Texture(Video *v) { return v ? v->tex : NULL; }
int V_HasVideo(Video *v) { return v && v->vi >= 0; }
int V_HasAudio(Video *v) { return v && v->ai >= 0; }
void V_Size(Video *v, int *w, int *h) { *w = v->vi >= 0 ? v->dispw : 0; *h = v->vi >= 0 ? v->disph : 0; }
int V_Rotation(Video *v) { return v->rot; }
double V_Duration(Video *v) { return v->dur; }
double V_Position(Video *v)
{
    double c = clk(v);
    if (v->ended && v->dur > 0) return v->dur;
    if (c < 0) c = 0;
    if (v->dur > 0 && c > v->dur) c = v->dur;
    return c;
}
void V_Seek(Video *v, double t)
{
    if (!v) return;
    if (t < 0) t = 0;
    if (v->dur > 0 && t > v->dur) t = v->dur;
    SDL_LockMutex(v->mu);
    v->serial++; v->seek_target = t; v->seek_req = 1; v->skip_until = t; v->clock_ok = 0; v->pause_pts = t; v->ended = 0; v->v_done = 0; v->a_done = 0;
    v->f_rd = v->f_wr = v->f_n = 0;
    SDL_UnlockMutex(v->mu);
    if (v->amu) a_clear(v);
}
void V_SetPaused(Video *v, int p)
{
    if (!v || p == v->paused) return;
    SDL_LockMutex(v->mu);
    if (p) { v->pause_pts = v->clock_ok ? clk_raw(v) : v->pause_pts; v->paused = 1; }
    else { v->base_pts = v->pause_pts; v->base_ticks = SDL_GetTicks64(); v->paused = 0; }
    SDL_UnlockMutex(v->mu);
}
int V_Paused(Video *v) { return v ? v->paused : 1; }
int V_Ended(Video *v) { return v ? v->ended : 0; }
void V_SetVolume(Video *v, float vol) { if (v) v->vol = vol < 0 ? 0 : (vol > 1 ? 1 : vol); }
void V_Describe(Video *v, char *buf, int sz) { snprintf(buf, (size_t)sz, "%s", v->desc); }

SDL_Surface *V_Thumb(const char *path, int box)
{
    AVFormatContext *fc = NULL; AVCodecContext *cc = NULL; const AVCodec *c; AVPacket *p; AVFrame *f; struct SwsContext *sws = NULL;
    int i, vi = -1, tw, th, got = 0, tries = 0; SDL_Surface *out = NULL; double dur;
    if (avformat_open_input(&fc, path, NULL, NULL) < 0) return NULL;
    if (avformat_find_stream_info(fc, NULL) < 0) { avformat_close_input(&fc); return NULL; }
    for (i = 0; i < (int)fc->nb_streams; i++) if (fc->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && !(fc->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC)) { vi = i; break; }
    if (vi < 0) { avformat_close_input(&fc); return NULL; }
    c = avcodec_find_decoder(fc->streams[vi]->codecpar->codec_id);
    cc = c ? avcodec_alloc_context3(c) : NULL;
    if (!cc || avcodec_parameters_to_context(cc, fc->streams[vi]->codecpar) < 0 || avcodec_open2(cc, c, NULL) < 0) { if (cc) avcodec_free_context(&cc); avformat_close_input(&fc); return NULL; }
    dur = fc->duration > 0 ? (double)fc->duration / AV_TIME_BASE : 0;
    if (dur > 4) av_seek_frame(fc, -1, (int64_t)(fmin(dur * 0.1, 30.0) * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
    p = av_packet_alloc(); f = av_frame_alloc();
    while (!got && tries < 400 && av_read_frame(fc, p) >= 0) {
        tries++;
        if (p->stream_index == vi && avcodec_send_packet(cc, p) >= 0 && avcodec_receive_frame(cc, f) >= 0) got = 1;
        av_packet_unref(p);
    }
    if (got && f->width > 0 && f->height > 0) {
        double k = fmin((double)box / f->width, (double)box / f->height); tw = (int)(f->width * k); th = (int)(f->height * k); if (tw < 1) tw = 1; if (th < 1) th = 1;
        out = SDL_CreateRGBSurfaceWithFormat(0, tw, th, 32, SDL_PIXELFORMAT_ARGB8888);
        sws = sws_getContext(f->width, f->height, (enum AVPixelFormat)f->format, tw, th, AV_PIX_FMT_BGRA, SWS_BILINEAR, NULL, NULL, NULL);
        if (out && sws) { uint8_t *d[4] = { (uint8_t *)out->pixels, 0, 0, 0 }; int ls[4] = { out->pitch, 0, 0, 0 }; sws_scale(sws, (const uint8_t *const *)f->data, f->linesize, 0, f->height, d, ls); }
        else if (out) { SDL_FreeSurface(out); out = NULL; }
        if (sws) sws_freeContext(sws);
    }
    av_frame_free(&f); av_packet_free(&p); avcodec_free_context(&cc); avformat_close_input(&fc);
    return out;
}
