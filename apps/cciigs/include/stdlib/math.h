/* math.h - Mathematics for Apple IIgs / cciigs */
#ifndef _MATH_H
#define _MATH_H

#define HUGE_VAL 1e308

/* Trigonometric */
double cos(double x);
double sin(double x);
double tan(double x);
double acos(double x);
double asin(double x);
double atan(double x);
double atan2(double y, double x);

/* Hyperbolic */
double cosh(double x);
double sinh(double x);
double tanh(double x);

/* Exponential and logarithmic */
double exp(double x);
double log(double x);
double log10(double x);
double frexp(double value, int *exp);
double ldexp(double x, int exp);
double modf(double value, double *iptr);

/* Power and absolute */
double pow(double x, double y);
double sqrt(double x);
double fabs(double x);

/* Nearest integer, remainder */
double ceil(double x);
double floor(double x);
double fmod(double x, double y);

#endif /* _MATH_H */
