#pragma once

#define HUGE_VAL (__builtin_huge_val())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))

double floor(double x);
double ceil(double x);
double trunc(double x);
double fabs(double x);
double fmod(double x, double y);
double sqrt(double x);
double pow(double x, double y);
double exp(double x);
double log(double x);
double log10(double x);
double log2(double x);
double exp2(double x);
double sinh(double x);
double cosh(double x);
double tanh(double x);
double copysign(double x, double y);
double sin(double x);
double cos(double x);
double tan(double x);
double asin(double x);
double acos(double x);
double atan(double x);
double atan2(double y, double x);
double ldexp(double x, int exponent);
double frexp(double x, int* exponent);
double modf(double x, double* integer_part);
double round(double x);
double fmin(double x, double y);
double fmax(double x, double y);
