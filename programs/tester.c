#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

int main(void) {
    // Imprimir el PID y vaciar el buffer inmediatamente (útil si se redirige la salida)
    printf("%d\n", getpid());
    fflush(stdout);

    // Inicializar la semilla aleatoria usando el tiempo actual y el PID
    srand((unsigned int)(time(NULL) ^ getpid()));

    volatile unsigned long long acumulador = 0;
    time_t inicio = time(NULL);
    const int duracion_segundos = 60;

    while (difftime(time(NULL), inicio) < duracion_segundos) {
        // Bloque de cálculo aleatorio para generar actividad de CPU
        for (int i = 0; i < 500000; i++) {
            acumulador += (unsigned long long)rand();
        }

        // Pausa de 1 segundo para ceder el procesador y cambiar el estado a S (Sleeping)
        sleep(1);
    }

    return 0;
}