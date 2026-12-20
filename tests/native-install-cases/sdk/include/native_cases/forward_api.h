#pragma once

#ifdef __cplusplus
template<class T> struct Coordinate { T x; };
#endif

typedef struct SamplePoint {
    int x;
#ifdef __cplusplus
    template<class T> operator Coordinate<T>() const { return { T(x) }; }
#endif
} SamplePoint;

#ifdef __cplusplus
extern "C" {
#endif

SamplePoint make_point(int x);
int point_sum(SamplePoint points[2]);

float *first_row(void);
float *second_row(void);
const float *readonly_row(void);
void scale_rows(float *const rows[2]);
float row_sum(const float *const rows[2]);

typedef const char *(*Lookup)(int);
typedef float *(*FindRow)(void);
Lookup get_lookup(void);
FindRow get_row_lookup(void);
int lookup_size(Lookup callback, int id);
float lookup_first(FindRow callback);

#ifdef __cplusplus
}
#endif
