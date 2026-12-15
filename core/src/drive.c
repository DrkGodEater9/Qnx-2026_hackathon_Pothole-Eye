#include <string.h>
#include <time.h>
#include "ojo/camera.h"
#include "ojo/drive.h"

static int read_u32(FILE *f, uint32_t *v) { return fread(v, 4, 1, f) == 1 ? 0 : -1; }

int ojo_drive_open(ojo_drive_t *d, const char *path)
{
    memset(d, 0, sizeof *d);
    d->f = fopen(path, "rb");
    if (!d->f) return -1;

    char magic[4];
    uint32_t version;
    if (fread(magic, 1, 4, d->f) != 4 || memcmp(magic, "OJOB", 4) != 0) goto bad;
    if (read_u32(d->f, &version) || version != 1) goto bad;
    if (read_u32(d->f, &d->width) || read_u32(d->f, &d->height) || read_u32(d->f, &d->nframes) ||
        fread(&d->fps, 4, 1, d->f) != 1 || read_u32(d->f, &d->car_id) || read_u32(d->f, &d->route.nseg))
        goto bad;
    if (d->width != OJO_FRAME_W || d->height != OJO_FRAME_H) goto bad;
    if (d->route.nseg == 0 || d->route.nseg > OJO_MAX_ROUTE || d->fps <= 0.f) goto bad;
    if (fread(d->route.seg_ids, 4, d->route.nseg, d->f) != d->route.nseg ||
        fread(d->route.seg_start, 4, d->route.nseg, d->f) != d->route.nseg)
        goto bad;
    d->data_off = ftell(d->f);
    return 0;
bad:
    fclose(d->f);
    d->f = NULL;
    return -1;
}

int ojo_drive_read(ojo_drive_t *d, uint32_t index, ojo_frame_meta_t *m, uint8_t *pixels)
{
    if (!d->f || index >= d->nframes) return -1;
    const long npix = (long)d->width * d->height, record = 12 + npix;
    if (fseek(d->f, d->data_off + record * (long)index, SEEK_SET) != 0) return -1;
    if (read_u32(d->f, &m->seg) || fread(&m->s, 4, 1, d->f) != 1 || fread(&m->speed, 4, 1, d->f) != 1) return -1;
    if (fread(pixels, 1, (size_t)npix, d->f) != (size_t)npix) return -1;
    m->index = index;
    return 0;
}

void ojo_drive_close(ojo_drive_t *d)
{
    if (d->f) fclose(d->f);
    d->f = NULL;
}

float ojo_route_s(const ojo_route_t *r, uint32_t seg, float s)
{
    for (uint32_t k = 0; k < r->nseg; k++)
        if (r->seg_ids[k] == seg) return r->seg_start[k] + s;
    return s;
}

int ojo_route_to_seg(const ojo_route_t *r, float route_s, uint32_t *seg, float *s)
{
    for (int k = (int)r->nseg - 1; k >= 0; k--)
        if (route_s >= r->seg_start[k]) {
            if (route_s - r->seg_start[k] > OJO_SEG_LEN) return -1;
            *seg = r->seg_ids[k];
            *s = route_s - r->seg_start[k];
            return 0;
        }
    return -1;
}

double ojo_now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
