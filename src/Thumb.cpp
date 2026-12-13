#include "Thumb.h"

#include <stdlib.h>
#include <string.h>

#include "tjpgd.h"

namespace thumb {
namespace {

constexpr size_t POOL = TJPGD_WORKSPACE_SIZE;

// The decoder delivers blocks a band of source rows at a time (one MCU row), left to right. The
// picture rows that band covers are filled in `rows`, then handed over when the next band starts.
struct Job {
    ReadFn read;
    void* readCtx;
    RowFn row;
    void* rowCtx;
    int srcW, srcH;
    uint16_t* rows;      // `cap` picture rows
    int cap;
    int bandTop = -1;    // source row the current band starts at
    int first = 0;       // picture row held in rows[0]
    int held = 0;        // picture rows held
    bool failed = false;
};

int srcX(const Job& j, int tx) { return (2 * tx + 1) * j.srcW / (2 * W); }
int srcY(const Job& j, int ty) { return (2 * ty + 1) * j.srcH / (2 * H); }

bool flush(Job& j) {
    for (int i = 0; i < j.held; i++)
        if (!j.row(j.rowCtx, (int16_t)(j.first + i), j.rows + i * W)) return false;
    j.first += j.held;
    j.held = 0;
    return true;
}

size_t input(JDEC* jd, uint8_t* buf, size_t n) {
    Job* j = static_cast<Job*>(jd->device);
    return j->read(j->readCtx, buf, n);
}

int output(JDEC* jd, void* bitmap, JRECT* r) {
    Job& j = *static_cast<Job*>(jd->device);
    if (r->top != j.bandTop) {  // a new band: the rows of the last one are complete
        if (!flush(j)) {
            j.failed = true;
            return 0;
        }
        j.bandTop = r->top;
        // The picture rows whose source row falls in this band.
        while (j.first < H && srcY(j, j.first) < r->top) j.first++;
        int last = j.first;
        while (last < H && srcY(j, last) <= r->bottom) last++;
        j.held = last - j.first;
        if (j.held > j.cap) {
            j.failed = true;
            return 0;
        }
    }
    const uint16_t* px = static_cast<const uint16_t*>(bitmap);
    const int bw = r->right - r->left + 1;
    for (int i = 0; i < j.held; i++) {
        const int sy = srcY(j, j.first + i);
        uint16_t* out = j.rows + i * W;
        for (int tx = 0; tx < W; tx++) {
            const int sx = srcX(j, tx);
            if (sx < r->left || sx > r->right) continue;
            out[tx] = px[(sy - r->top) * bw + (sx - r->left)];
        }
    }
    return 1;
}

}  // namespace

bool decode(ReadFn read, void* readCtx, RowFn row, void* rowCtx) {
    void* pool = malloc(POOL);
    if (!pool) return false;
    JDEC jd;
    memset(&jd, 0, sizeof jd);  // Bodmer's tjpgd keeps jd.swap across jd_prepare: 0 = native RGB565
    Job job{read, readCtx, row, rowCtx, 0, 0, nullptr, 0};
    bool ok = false;
    if (jd_prepare(&jd, input, pool, POOL, &job) == JDR_OK) {
        // The largest scale-down (1/1, 1/2, 1/4, 1/8) that still leaves at least W x H pixels.
        uint8_t scale = 0;
        while (scale < 3 && (jd.width >> (scale + 1)) >= W && (jd.height >> (scale + 1)) >= H) scale++;
        job.srcW = jd.width >> scale;
        job.srcH = jd.height >> scale;
        // A band is at most 16 source rows (one MCU) at full size, fewer when scaled down.
        const int bandRows = 16 >> scale < 1 ? 1 : 16 >> scale;
        job.cap = (bandRows * H + job.srcH - 1) / job.srcH + 1;
        job.rows = static_cast<uint16_t*>(calloc((size_t)job.cap * W, sizeof(uint16_t)));
        if (job.rows) {
            ok = jd_decomp(&jd, output, scale) == JDR_OK && !job.failed && flush(job) && job.first == H;
            free(job.rows);
        }
    }
    free(pool);
    return ok;
}

}  // namespace thumb
