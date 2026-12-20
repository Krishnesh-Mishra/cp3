#include "native_cases/forward.h"
#include <string.h>

SamplePoint make_point(int x) { return (SamplePoint){ x }; }
int point_sum(SamplePoint points[2]) { return points[0].x + points[1].x; }
float *first_row(void) { static float first[] = {3, 4}; return first; }
float *second_row(void) { static float second[] = {5, 6}; return second; }
const float *readonly_row(void) { return first_row(); }
void scale_rows(float *const rows[2]) {
    rows[0][0] *= 2;
    rows[1][1] *= 3;
}
float row_sum(const float *const rows[2]) { return rows[0][0] + rows[1][1]; }
static const char *lookup(int id) { return id == 0 ? "A" : "abc"; }
Lookup get_lookup(void) { return lookup; }
FindRow get_row_lookup(void) { return first_row; }
int lookup_size(Lookup callback, int id) { return callback ? (int)strlen(callback(id)) : -1; }
float lookup_first(FindRow callback) { return callback()[0]; }
