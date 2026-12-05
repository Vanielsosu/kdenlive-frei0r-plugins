#ifndef WAVPACK_H
#define WAVPACK_H
typedef struct tn_pack tn_pack;
tn_pack *tn_pack_load(const char *dir, int seed);
void tn_pack_free(tn_pack *p);
/* pick takes for char c (0..255); returns malloc-free pointer valid until tn_pack_free */
const float *tn_pack_sample(tn_pack *p, unsigned char c, int occurrence, int *frames, int *rate);
const char *tn_pack_error(tn_pack *p);
#endif
