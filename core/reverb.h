/* Stereo partitioned-FFT convolution reverb (exponentially decaying noise IR). */
#ifndef TH_REVERB_H
#define TH_REVERB_H
typedef struct th_reverb th_reverb;
th_reverb *th_reverb_new(int max_ir);
void th_reverb_free(th_reverb *r);
void th_reverb_set_ir(th_reverb *r, const float *l, const float *rr, int len);
/* center: 0 = fully decorrelated left/right, 1 = mostly shared between them. */
void th_reverb_make_ir(th_reverb *r, float seconds, float predelay, float lowpass_hz, float center);
/* One stereo sample in, one wet stereo sample out (TH_REV_BLOCK samples late). */
void th_reverb_tick(th_reverb *r, const float in[2], float out[2]);
#define TH_REV_BLOCK 256
#endif
