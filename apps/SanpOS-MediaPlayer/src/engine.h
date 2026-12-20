/* engine.h - SanpOS Media Player: video/audio playback engine (FFmpeg + SDL2) */
#ifndef ENGINE_H
#define ENGINE_H
#include <SDL.h>
typedef struct Video Video;
Video *V_Open(const char *path, SDL_Renderer *r, char *err, int errsz);   /* NULL on failure */
void   V_Close(Video *v);
int    V_Poll(Video *v);                       /* call every UI loop: shows the next due frame; 1 if the picture changed */
SDL_Texture *V_Texture(Video *v);               /* current frame (IYUV texture), may be NULL for audio-only */
int    V_HasVideo(Video *v);
int    V_HasAudio(Video *v);
void   V_Size(Video *v, int *w, int *h);        /* display size (aspect + rotation applied) */
int    V_Rotation(Video *v);                    /* 0/90/180/270 clockwise, from file metadata */
double V_Duration(Video *v);                    /* seconds, 0 if unknown */
double V_Position(Video *v);
void   V_Seek(Video *v, double t);
void   V_SetPaused(Video *v, int p);
int    V_Paused(Video *v);
int    V_Ended(Video *v);
void   V_SetVolume(Video *v, float vol);        /* 0..1 */
void   V_Describe(Video *v, char *buf, int sz); /* one line of codec info */
SDL_Surface *V_Thumb(const char *path, int box); /* first-frame thumbnail (ARGB8888), NULL if none */
#endif
