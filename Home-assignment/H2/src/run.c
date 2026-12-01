#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include "tools.h"

const double ALPHA = 0.1;
const int dimensions = 3;
const double displacement_factor = 0.1;


double
trial_wave_function(double *r1, double *r2, double r12){
    double r1_norm = vector_norm(r1, dimensions);
    double r2_norm = vector_norm(r2, dimensions);

    return exp(-2 * r1_norm) * exp(-2*r2_norm) * exp(r12/(2 * (1 + ALPHA * r12)));
}

double local_energy(double *r1, double *r2, double r12){
    double *r1_hat = r1;
    double *r2_hat = r2;
    normalize_vector(r1_hat, dimensions);
    normalize_vector(r2_hat, dimensions);

    double *r1_hat_minus_r2_hat = malloc(sizeof(double) * dimensions);
    double *r1_minus_r2 = malloc(sizeof(double) * dimensions);
    elementwise_subtraction(r1_hat_minus_r2_hat, r1_hat, r2_hat, dimensions);
    elementwise_subtraction(r1_minus_r2, r1, r2, dimensions);

    double upper_multiplication = dot_product(r1_hat_minus_r2_hat, r1_minus_r2, dimensions);

    return -4 + upper_multiplication / (r12 *  (1 + ALPHA * r12) * (1 + ALPHA * r12)) - 1 / (r12 * pow((1 + ALPA * r12), 3)) - 1 / (4 * pow((1 + ALPA * r12), 4)) + 1 / r12;
}   

int
run(
    int argc,
    char *argv[]
   )
{
    // Write your code here
    // This makes it possible to test
    // 100% of you code
    return 0;
}
