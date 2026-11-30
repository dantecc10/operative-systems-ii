# Reporte de Programa 9 — un hilo por núcleo, una métrica por hilo

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 9 (hilos, afinidad por núcleo y comparación de tiempos)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 30 de noviembre de 2026
- Lenguaje: C (`gcc` 13.3.0 sobre Linux)
- Código: `programs/program-9.c` (445 líneas)
- Binario: `programs/program-9`
- Estado: reporte elaborado con la ejecución real del equipo (16 núcleos disponibles).

## 2. Objetivo

Generar 130 000 000 edades almacenadas en `uint8_t` con valores entre 1 y 100, calcular cuatro métricas estadísticas (promedio, moda, varianza y mediana) primero de forma secuencial y después con **exactamente cuatro hilos de pthread**, uno por métrica. Cada hilo se fija a un núcleo distinto mediante afinidad, se verifica el núcleo real con `sched_getcpu()` y se comparan los tiempos secuenciales y paralelos, incluyendo aceleración, porcentaje de tiempo y verificación de que los resultados coinciden.

La consigna central es demostrar que un hilo por núcleo, con una métrica distinta asignada a cada uno, permite repartir el trabajo de cuatro recorridos completos del arreglo entre cuatro CPUs.

## 3. Instrucciones de la actividad

Transcripción parafraseada de la instrucción:

> Generar 130 millones de edades entre 1 y 100. Calcular promedio, moda, varianza y mediana primero de manera secuencial, midiendo cada métrica y el total. Después crear cuatro hilos, uno por núcleo, donde cada hilo calcule una métrica distinta. Fijar cada hilo a su núcleo con afinidad, mostrar el núcleo asignado y el núcleo real, reducir los resultados en el hilo principal e imprimir la comparación de tiempos secuenciales y paralelos con su aceleración.

La cantidad puede reducirse por argumento (`./program-9 100000`) para pruebas rápidas; sin argumentos se usa el valor de 130 000 000.

## 4. Requisitos y entorno

- Sistema operativo: Linux (Ubuntu 24.04), con 16 núcleos activos informados por `sysconf(_SC_NPROCESSORS_ONLN)`.
- Compilador: `gcc` 13.3.0 con soporte POSIX (`-pthread`).
- Se define `_GNU_SOURCE` en la línea 1 para exponer `pthread_setaffinity_np` y `sched_getcpu`.
- Cabeceras: `stdio.h`, `stdlib.h`, `stdint.h`, `string.h`, `time.h`, `pthread.h`, `sched.h` y `unistd.h` (líneas 2–9).
- Memoria del arreglo para el caso completo: 123.98 MiB.
- Si el equipo tiene menos de cuatro núcleos, el programa imprime un aviso y asigna los núcleos disponibles en forma round-robin (`nucleo = i % nucleos`, línea 398); los cuatro hilos siguen creándose porque cada uno corresponde a una métrica.
- Compilación verificada:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o programs/program-9
```

La compilación termina sin errores ni advertencias.

## 5. Implementación realizada

### 5.1 Cabeceras, constantes y tipos (líneas 1–46)

- `_GNU_SOURCE` (línea 1): habilita las extensiones GNU necesarias para afinidad y consulta de CPU.
- Constantes (líneas 11–15): `N_DEFECTO` (130 000 000), `EDAD_MIN` (1), `EDAD_MAX` (100), `NUM_EDADES` (101 contadores, incluye el índice 0 sin uso) y `NUM_METRICAS` (4).
- `enum Metrica` (líneas 17–22): identifica `MET_PROMEDIO`, `MET_MODA`, `MET_VARIANZA` y `MET_MEDIANA`.
- `struct Resultados` (líneas 24–30): guarda promedio, moda, frecuencia de la moda, varianza y mediana de cada versión.
- `struct Tarea` (líneas 32–46): datos compartidos de cada hilo: id, métrica, núcleo asignado y real, puntero al arreglo, cantidad, promedio base para la varianza, suma entera, histograma de 101 contadores, suma de diferencias cuadradas, resultado final, frecuencia del resultado y tiempo medido.

### 5.2 Funciones propias

#### `nombre_metrica()` — líneas 49–57

- **Propósito:** convertir el valor de `Metrica` en una cadena legible para la tabla.
- **Parámetros:** `Metrica m`, valor del enumerador.
- **Retorno:** `const char *`, una de las etiquetas "Promedio", "Moda", "Varianza" o "Mediana".
- **Papel concreto:** se usa en `imprimir_tabla()` (línea 298) para rotular cada fila sin duplicar cadenas en la lógica de cálculo.

#### `ahora()` — líneas 60–66

- **Propósito:** obtener el tiempo actual en segundos con un reloj monotónico.
- **Parámetros:** ninguno.
- **Retorno:** `double` con `tv_sec + tv_nsec / 1e9`, o `0.0` si falla la lectura.
- **Papel concreto:** mide la generación, cada métrica secuencial, el lapso paralelo total y el tiempo propio de cada hilo.

#### `uso()` — líneas 69–74

- **Propósito:** mostrar la sintaxis del programa en `stderr`.
- **Parámetros:** `const char *prog`, nombre con el que se invocó el ejecutable.
- **Retorno:** `void`.
- **Papel concreto:** se llama cuando hay demasiados argumentos o la cantidad no es válida (líneas 327, 332).

#### `leer_numero()` — líneas 77–87

- **Propósito:** convertir el texto del argumento a un número positivo y validarlo por completo.
- **Parámetros:** `const char *texto`, cadena de entrada; `size_t *valor`, destino del resultado.
- **Retorno:** `int`, `1` si la conversión es válida y `0` si sobra texto, es cero, negativa o excede `SIZE_MAX`.
- **Papel concreto:** permite `./program-9 [cantidad]` sin aceptar entradas parciales como `100abc`.

#### `generar_edades()` — líneas 90–95

- **Propósito:** llenar el arreglo con edades aleatorias uniformes de 1 a 100.
- **Parámetros:** `uint8_t *datos`, arreglo destino; `size_t n`, número de edades.
- **Retorno:** `void`.
- **Papel concreto:** produce el conjunto de datos sobre el que trabajan las cuatro métricas secuenciales y los cuatro hilos.

#### `promedio_secuencial()` — líneas 100–107

- **Propósito:** calcular la media aritmética acumulando en `uint64_t`.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad.
- **Retorno:** `long double`, la suma dividida entre `n`.
- **Papel concreto:** es la primera etapa secuencial y su resultado se reutiliza como `promedio_base` de la varianza (líneas 370, 402).

#### `moda_secuencial()` — líneas 110–126

- **Propósito:** encontrar la edad más frecuente con un histograma local de 101 contadores.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad; `size_t *moda` y `size_t *frecuencia`, salidas.
- **Retorno:** `void`; escribe ambas salidas. En empate conserva la edad menor porque recorre de 1 a 100 con comparación estricta.
- **Papel concreto:** entrega el valor de referencia contra el cual se compara la moda paralela.

#### `varianza_secuencial()` — líneas 129–139

- **Propósito:** sumar las diferencias cuadradas respecto al promedio ya calculado y dividir entre `n`.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad; `long double promedio`, media de referencia.
- **Retorno:** `long double`, la varianza poblacional.
- **Papel concreto:** es la etapa secuencial más costosa (77.90 % del tiempo secuencial en la ejecución completa).

#### `mediana_secuencial()` — líneas 142–164

- **Propósito:** obtener los dos valores centrales a partir del histograma acumulado.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad.
- **Retorno:** `long double`, promedio de los valores en las posiciones `(n+1)/2` y `(n+2)/2`.
- **Papel concreto:** cuarta métrica secuencial; su versión paralela se calcula desde el histograma del hilo de la moda.

#### `hilo_metrica()` — líneas 172–214

- **Propósito:** fijar afinidad, comprobar el núcleo real, calcular una sola métrica sobre todos los datos y medir el tiempo del hilo.
- **Parámetros:** `void *arg`, puntero a la `Tarea` correspondiente.
- **Retorno:** `void *`, siempre `NULL`; los resultados quedan en la estructura apuntada.
- **Papel concreto:** crea `cpu_set_t`, lo limpia con `CPU_ZERO`, añade `t->nucleo` con `CPU_SET`, llama a `pthread_setaffinity_np(pthread_self(), ...)`, guarda `sched_getcpu()` y recorre el arreglo con un `switch` por métrica (suma entera, histograma o suma cuadrática). La varianza usa el promedio secuencial ya disponible.

#### `reducir_resultados()` — líneas 217–268

- **Propósito:** reunir en `main` los resultados de los cuatro hilos ya unidos y producir las cuatro métricas finales.
- **Parámetros:** `Tarea tareas[NUM_METRICAS]`, tareas terminadas; `size_t n`, cantidad; `Resultados *par`, salida.
- **Retorno:** `void`; además completa los campos `resultado` y `frecuencia_resultado` que muestra la tabla.
- **Papel concreto:** divide la suma del hilo de promedio entre `n`, divide la suma cuadrática del hilo de varianza entre `n`, copia el histograma completo del hilo de la moda y calcula de él moda y mediana. El histograma del hilo de mediana es una copia redundante del mismo recorrido, por lo que no se suma dos veces: sumarlo duplicaría las frecuencias. La moda se calcula en un bucle completo y la mediana en otro que se detiene al alcanzar la mitad de los datos, para que el corte de la mediana no trunco la búsqueda de la moda.

#### `coinciden()` — líneas 271–281

- **Propósito:** verificar que las cuatro métricas secuenciales y paralelas sean iguales.
- **Parámetros:** `const Resultados *a` y `const Resultados *b`, conjuntos a comparar.
- **Retorno:** `int`, `1` si coinciden y `0` si difieren.
- **Papel concreto:** compara promedio, varianza y mediana con tolerancia de `1e-6` y exige igualdad exacta en moda y frecuencia.

#### `imprimir_tabla()` — líneas 284–302

- **Propósito:** mostrar el detalle de los cuatro hilos.
- **Parámetros:** `const Tarea tareas[NUM_METRICAS]`, ya reducidas.
- **Retorno:** `void`.
- **Papel concreto:** imprime las columnas Hilo, Metrica, Core asignado, Core real, Resultado y Tiempo(s); para la moda añade su frecuencia entre paréntesis.

#### `imprimir_resultados()` — líneas 305–311

- **Propósito:** imprimir el conjunto de cuatro valores de un resumen.
- **Parámetros:** `const Resultados *r`, resultados a mostrar; `const char *titulo`, encabezado.
- **Retorno:** `void`.
- **Papel concreto:** produce los bloques "RESUMEN SECUENCIAL" y "RESUMEN PARALELO".

#### `main()` — líneas 313–445

- **Propósito:** coordinar todo el experimento.
- **Parámetros:** `int argc`, `char **argv`; el único argumento opcional es la cantidad.
- **Retorno:** `int`, `0` al terminar correctamente y `1` ante argumentos inválidos, falta de memoria o fallo de creación de hilos.
- **Papel concreto:** valida y prepara los datos (líneas 326–366), ejecuta y cronometra las cuatro funciones secuenciales (368–392), llena las cuatro `Tarea` con núcleo `i % nucleos` (394–409), crea y une los cuatro hilos (411–426), reduce y compara (428–441) y libera el arreglo (443–445).

### 5.3 Funciones del sistema y macros nativas

#### `_GNU_SOURCE` — línea 1

- **Propósito:** macro de feature-test que habilita extensiones GNU.
- **Parámetros:** no aplica; se define sin valor antes de cualquier include.
- **Retorno:** no aplica (macro).
- **Papel concreto:** hace visibles `pthread_setaffinity_np` y `sched_getcpu`, que no están en el perfil POSIX estricto.

#### `printf()` — líneas 288–440

- **Propósito:** escribir texto formateado en salida estándar.
- **Parámetros:** cadena de formato y argumentos variables.
- **Retorno:** `int` con el número de caracteres escritos; se ignora.
- **Papel concreto:** imprime cabeceras, resúmenes, porcentajes por métrica, aceleración y verificación.

#### `fprintf()` — líneas 70–73, 331, 336, 414

- **Propósito:** escribir formateado en un flujo arbitrario, aquí `stderr`.
- **Parámetros:** flujo, formato y argumentos.
- **Retorno:** `int` con caracteres escritos, o negativo en error.
- **Papel concreto:** avisos de uso, cantidad inválida, exceso de memoria y fallo de `pthread_create`.

#### `snprintf()` — líneas 293–296

- **Propósito:** formatear dentro de un búfer de tamaño limitado.
- **Parámetros:** búfer, tamaño, formato y argumentos.
- **Retorno:** `int` con los caracteres que se escribirían.
- **Papel concreto:** prepara la celda "Resultado" de cada hilo para la tabla.

#### `perror()` — línea 350

- **Propósito:** imprimir un mensaje de error del sistema.
- **Parámetros:** `const char *s`, prefijo "malloc".
- **Retorno:** `void`.
- **Papel concreto:** informa si la reserva de 130 MiB falla.

#### `malloc()` — línea 348

- **Propósito:** reservar memoria dinámica.
- **Parámetros:** `n * sizeof(*datos)` bytes.
- **Retorno:** `void *` o `NULL`.
- **Papel concreto:** obtiene el arreglo de edades compartido por todas las métricas.

#### `free()` — líneas 424, 443

- **Propósito:** devolver la memoria reservada.
- **Parámetros:** puntero a `datos`.
- **Retorno:** `void`.
- **Papel concreto:** evita fugas al terminar y al abortar por hilos incompletos.

#### `rand()` — línea 94

- **Propósito:** producir un entero pseudoaleatorio.
- **Parámetros:** ninguno.
- **Retorno:** `int` entre 0 y `RAND_MAX`.
- **Papel concreto:** con `% 100 + 1` genera edades entre 1 y 100.

#### `srand()` — línea 354

- **Propósito:** inicializar la semilla de `rand`.
- **Parámetros:** `unsigned int`, aquí `(unsigned)time(NULL)`.
- **Retorno:** `void`.
- **Papel concreto:** hace que cada ejecución use una muestra distinta.

#### `time()` — línea 354

- **Propósito:** obtener la hora actual.
- **Parámetros:** `time_t *`, aquí `NULL`.
- **Retorno:** `time_t` con segundos desde el epoch.
- **Papel concreto:** entrega la semilla aleatoria.

#### `strtoull()` — línea 81

- **Propósito:** convertir cadena a `unsigned long long`.
- **Parámetros:** texto, puntero al primer carácter no consumido y base 10.
- **Retorno:** `unsigned long long`.
- **Papel concreto:** valida el argumento de cantidad junto con `fin` y `SIZE_MAX`.

#### `memset()` — líneas 115, 151, 188, 228–229, 408

- **Propósito:** llenar un bloque de bytes con un valor dado.
- **Parámetros:** destino, byte (0) y tamaño.
- **Retorno:** `void *`, ignorado.
- **Papel concreto:** pone a cero histogramas locales, histogramas de tareas y la estructura `Resultados`.

#### `memcpy()` — línea 239

- **Propósito:** copiar un bloque de memoria.
- **Parámetros:** destino, origen y tamaño (`sizeof(histo)`).
- **Retorno:** `void *`, ignorado.
- **Papel concreto:** toma en `main` el histograma completo construido por el hilo de la moda para reducir moda y mediana.

#### `clock_gettime()` — línea 63

- **Propósito:** leer un reloj del sistema con resolución de nanosegundos.
- **Parámetros:** identificador de reloj y puntero a `struct timespec`.
- **Retorno:** `int`, cero si tiene éxito.
- **Papel concreto:** base de `ahora()` para todas las mediciones del programa.

#### `CLOCK_MONOTONIC` — línea 63

- **Propósito:** macro que selecciona el reloj monotónico.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** evita que cambios de hora del sistema alteren los tiempos medidos.

#### `sysconf()` — línea 340

- **Propósito:** consultar parámetros de configuración del sistema.
- **Parámetros:** `_SC_NPROCESSORS_ONLN`.
- **Retorno:** `long` con el número de CPUs activas, o `-1` en error.
- **Papel concreto:** decide cuántos núcleos se pueden asignar y si debe imprimirse el aviso de menos de cuatro núcleos.

#### `_SC_NPROCESSORS_ONLN` — línea 340

- **Propósito:** macro que identifica la consulta de CPUs activas.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** argumento de `sysconf` en este programa.

#### `pthread_create()` — línea 413

- **Propósito:** crear un hilo de ejecución.
- **Parámetros:** puntero a `pthread_t`, atributos (`NULL`), función `hilo_metrica` y argumento `&tareas[i]`.
- **Retorno:** `int`, cero si éxito.
- **Papel concreto:** lanza los cuatro hilos, uno por métrica.

#### `pthread_join()` — línea 420

- **Propósito:** esperar a que un hilo termine.
- **Parámetros:** identificador del hilo y `NULL` para ignorar el valor de retorno.
- **Retorno:** `int`, cero si éxito.
- **Papel concreto:** sincroniza a `main` con los cuatro hilos antes de la reducción y del cronómetro paralelo total.

#### `pthread_setaffinity_np()` — línea 180

- **Propósito:** fijar la afinidad de un hilo a un conjunto de CPUs.
- **Parámetros:** `pthread_self()`, `sizeof(cpu_set_t)` y puntero a la máscara construida con `CPU_SET`.
- **Retorno:** `int`, cero si éxito; distinto de cero produce un aviso en las líneas 181–182.
- **Papel concreto:** cumple la consigna de un hilo por núcleo; es la llamada central del experimento.

#### `pthread_self()` — línea 180

- **Propósito:** obtener el identificador del hilo que está ejecutando.
- **Parámetros:** ninguno.
- **Retorno:** `pthread_t`.
- **Papel concreto:** se pasa como primer argumento de `pthread_setaffinity_np` desde dentro de `hilo_metrica`.

#### `CPU_ZERO()` — línea 178

- **Propósito:** inicializar una máscara `cpu_set_t` vacía.
- **Parámetros:** puntero a la máscara.
- **Retorno:** no aplica (macro).
- **Papel concreto:** prepara `cpuset` antes de añadir el núcleo asignado.

#### `CPU_SET()` — línea 179

- **Propósito:** añadir un CPU a una máscara de afinidad.
- **Parámetros:** número de CPU y puntero a la máscara.
- **Retorno:** no aplica (macro).
- **Papel concreto:** pone el núcleo de la `Tarea` en la máscara que consume `pthread_setaffinity_np`.

#### `CPU_SETSIZE` — líneas 342–343

- **Propósito:** macro con el tamaño máximo de una máscara de CPUs.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** limita el número de núcleos usado en `i % nucleos` para no exceder la representación de `cpu_set_t`.

#### `sched_getcpu()` — línea 183

- **Propósito:** consultar el número de CPU donde se ejecuta el hilo en ese instante.
- **Parámetros:** ninguno.
- **Retorno:** `int` con el índice del núcleo real, o `-1` en error.
- **Papel concreto:** llena la columna "Core real" de la tabla, que en esta ejecución coincide con el núcleo asignado.

#### `SIZE_MAX` — líneas 83, 335

- **Propósito:** macro con el valor máximo de `size_t`.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** valida que la cantidad parseada y el tamaño del arreglo no desborden.

#### `NULL` — líneas 78, 213, 349, 354, 413, 420

- **Propósito:** macro de puntero nulo.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** se usa como fin de cadena, retorno de los hilos, comprobación de `malloc`, semilla de `time`, atributos por defecto y resultado ignorado de `pthread_join`.

### 5.4 Resumen de funciones propias

| Función | Líneas | Papel en el experimento |
| --- | --- | --- |
| `nombre_metrica()` | 49–57 | Etiqueta de cada métrica en la tabla |
| `ahora()` | 60–66 | Todas las mediciones de tiempo |
| `uso()` | 69–74 | Ayuda ante argumentos inválidos |
| `leer_numero()` | 77–87 | Validación de `[cantidad]` |
| `generar_edades()` | 90–95 | Generación de 130 M edades |
| `promedio_secuencial()` | 100–107 | Primera métrica secuencial |
| `moda_secuencial()` | 110–126 | Segunda métrica secuencial |
| `varianza_secuencial()` | 129–139 | Tercera métrica secuencial |
| `mediana_secuencial()` | 142–164 | Cuarta métrica secuencial |
| `hilo_metrica()` | 172–214 | Afinidad, cálculo de una métrica y cronómetro por hilo |
| `reducir_resultados()` | 217–268 | Reducción en `main` tras `pthread_join` |
| `coinciden()` | 271–281 | Verificación secuencial contra paralelo |
| `imprimir_tabla()` | 284–302 | Tabla de hilos y núcleos |
| `imprimir_resultados()` | 305–311 | Resúmenes de métricas |
| `main()` | 313–445 | Orquestación completa |

## 6. Diagramas de flujo

### 6.1 Flujo general del programa

```mermaid
flowchart TD
    A["main: inicio"] --> B["Validar argc y cantidad"]
    B --> C["sysconf: consultar nucleos activos"]
    C --> D["malloc e inicializar semilla"]
    D --> E["generar_edades y medir generacion"]
    E --> F["promedio_secuencial cronometrado"]
    F --> G["moda_secuencial cronometrada"]
    G --> H["varianza_secuencial cronometrada"]
    H --> I["mediana_secuencial cronometrada"]
    I --> J["Resumen secuencial y porcentajes"]
    J --> K["Llenar 4 Tarea con nucleo i mod nucleos"]
    K --> L["pthread_create para los 4 hilos"]
    L --> M["pthread_join de los 4 hilos"]
    M --> N["reducir_resultados"]
    N --> O["Tabla, resumen paralelo y comparacion"]
    O --> P["free y fin"]
```

### 6.2 Reparto de métricas entre núcleos

```mermaid
flowchart LR
    DAT["Arreglo de 130000000 edades"] --> T0
    DAT --> T1
    DAT --> T2
    DAT --> T3
    PRO["Promedio secuencial ya calculado"] --> T2
    subgraph N0["Nucleo 0"]
        T0["Hilo 0: Promedio"]
    end
    subgraph N1["Nucleo 1"]
        T1["Hilo 1: Moda"]
    end
    subgraph N2["Nucleo 2"]
        T2["Hilo 2: Varianza"]
    end
    subgraph N3["Nucleo 3"]
        T3["Hilo 3: Mediana"]
    end
    T0 --> PAR["Resultados parciales en Tarea"]
    T1 --> PAR
    T2 --> PAR
    T3 --> PAR
```

### 6.3 Reducción en `main`

```mermaid
flowchart TD
    J["pthread_join de los cuatro hilos"] --> S["Suma entera del hilo Promedio"]
    J --> Q["Suma cuadratica del hilo Varianza"]
    J --> H["Histograma del hilo Moda"]
    J --> H2["Histograma del hilo Mediana, copia redundante"]
    S --> PA["promedio paralelo"]
    Q --> VA["varianza paralela"]
    H --> MO["moda y frecuencia"]
    H --> ME["mediana por acumulacion"]
    PA --> C["coinciden con resultados secuenciales"]
    VA --> C
    MO --> C
    ME --> C
```

## 7. Ejecución real

Prueba reducida con 100 000 edades:

```bash
./programs/program-9 100000
```

```text
=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===

Cantidad de edades : 100000
Rango de edades    : 1 a 100
Nucleos detectados : 16
Hilos creados      : 4
Memoria del arreglo: 0.10 MiB

Generacion         : 0.0011 s

--- RESUMEN SECUENCIAL ---
Promedio           : 50.615700
Moda               : 65 (frecuencia 1065)
Varianza           : 833.760434
Mediana            : 51.000000

Metrica       Tiempo(s)   Porcentaje
--------------------------------------
Promedio         0.0001        3.34%
Moda             0.0001        5.56%
Varianza         0.0013       85.49%
Mediana          0.0001        5.61%
Total secuencial   : 0.0015 s

--- RESUMEN PARALELO ---
Promedio           : 50.615700
Moda               : 65 (frecuencia 1065)
Varianza           : 833.760434
Mediana            : 51.000000
Tiempo paralelo    : 0.0010 s

Hilo   Metrica    Core asignado  Core real   Resultado       Tiempo(s)
------------------------------------------------------------------------
0      Promedio   0              0           50.615700          0.0001
1      Moda       1              1           65 (f=1065)        0.0001
2      Varianza   2              2           833.760434         0.0006
3      Mediana    3              3           51.000000          0.0001

--- COMPARACION Y VERIFICACION ---
Tiempo secuencial  : 0.0015 s
Tiempo paralelo    : 0.0010 s
Tiempo paralelo    : 67.12% del secuencial
Aceleracion        : 1.49x
Resultados         : coinciden
```

Ejecución completa, sin argumentos, guardada en `/tmp/opencode/p9_out.txt`:

```bash
./programs/program-9
```

```text
=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===

Cantidad de edades : 130000000
Rango de edades    : 1 a 100
Nucleos detectados : 16
Hilos creados      : 4
Memoria del arreglo: 123.98 MiB

Generacion         : 2.2331 s

--- RESUMEN SECUENCIAL ---
Promedio           : 50.499415
Moda               : 40 (frecuencia 1303211)
Varianza           : 833.201591
Mediana            : 50.000000

Metrica       Tiempo(s)   Porcentaje
--------------------------------------
Promedio         0.0931        6.30%
Moda             0.1538       10.40%
Varianza         1.1523       77.90%
Mediana          0.0800        5.41%
Total secuencial   : 1.4792 s

--- RESUMEN PARALELO ---
Promedio           : 50.499415
Moda               : 40 (frecuencia 1303211)
Varianza           : 833.201591
Mediana            : 50.000000
Tiempo paralelo    : 0.2901 s

Hilo   Metrica    Core asignado  Core real   Resultado       Tiempo(s)
------------------------------------------------------------------------
0      Promedio   0              0           50.499415          0.0481
1      Moda       1              1           40 (f=1303211)     0.0628
2      Varianza   2              2           833.201591         0.2898
3      Mediana    3              3           50.000000          0.0626

--- COMPARACION Y VERIFICACION ---
Tiempo secuencial  : 1.4792 s
Tiempo paralelo    : 0.2901 s
Tiempo paralelo    : 19.61% del secuencial
Aceleracion        : 5.10x
Resultados         : coinciden
```

## 8. Cumplimiento del requisito

| Requisito | Estado | Evidencia |
| --- | --- | --- |
| N = 130 000 000 edades `uint8_t` entre 1 y 100 | Cumplido | Constantes 11–13; cabecera de la ejecución completa |
| Argumento opcional `[cantidad]` | Cumplido | `leer_numero()` y prueba con 100 000 |
| Medición de la generación | Cumplido | Líneas 363–366; 2.2331 s en la prueba completa |
| Cuatro funciones secuenciales medidas individualmente y en total | Cumplido | Líneas 368–392; tabla de tiempos y porcentajes |
| Exactamente cuatro `pthread` | Cumplido | `NUM_METRICAS = 4`, líneas 411–418 |
| Un hilo por núcleo y una métrica por hilo | Cumplido | `tareas[i].nucleo = i % nucleos`; tabla con cores 0, 1, 2 y 3 |
| Afinidad dentro del hilo | Cumplido | `pthread_setaffinity_np(pthread_self(), ...)` en la línea 180 |
| Núcleo real con `sched_getcpu()` | Cumplido | Línea 183 y columna "Core real" |
| Histogramas de 101 contadores | Cumplido | `size_t histo[101]` en `Tarea` y funciones de moda y mediana |
| Suma `uint64_t` para promedio y suma cuadrática para varianza | Cumplido | Líneas 101, 195 y 203 |
| Varianza usa el promedio ya calculado | Cumplido | `promedio_base = sec.promedio` en la línea 402 |
| Reducción en `main` con `pthread_join` | Cumplido | Líneas 419–428 |
| Tabla Hilo, Métrica, asignado, real, Resultado, Tiempo | Cumplido | `imprimir_tabla()`, líneas 284–302 |
| Resúmenes, porcentaje, aceleración y verificación | Cumplido | Líneas 429–441; "Resultados: coinciden" |
| Aviso y round-robin con menos de cuatro núcleos | Cumplido | Líneas 344–346 y 398 |
| Compilación sin advertencias | Cumplido | `gcc -O2 -Wall -Wextra -pthread` |

## 9. Conceptos clave para la defensa

- **Afinidad:** `pthread_setaffinity_np` restringe dónde puede ejecutarse un hilo; `sched_getcpu` comprueba el efecto real.
- **Reducción:** reunir en el hilo principal los resultados producidos por los hilos después de `pthread_join`.
- **Histograma:** arreglo de contadores indexado por edad; permite moda y mediana sin ordenar 130 millones de valores.
- **Aceleración:** `tiempo secuencial / tiempo paralelo`; aquí 1.4792 / 0.2901 = 5.10x.
- **Límites:** los cuatro hilos leen el mismo arreglo, así que la ganancia está limitada por el ancho de banda de memoria y por el solapamiento de cachés.

## 10. Conclusión

El programa cumple la consigna del profesor: cuatro hilos, cada uno fijado a un núcleo distinto y especializado en una métrica. En la ejecución completa, el trabajo secuencial tomó 1.4792 s y el paralelo 0.2901 s, es decir 19.61 % del tiempo secuencial y una aceleración de 5.10x. La varianza fue la etapa dominante (77.90 % del tiempo secuencial) y el hilo que la calculó fue también el más lento (0.2898 s), lo que explica que el tiempo paralelo total esté marcado por ese hilo. Los cuatro resultados coincidieron exactamente con la versión secuencial, y los núcleos reales informados por `sched_getcpu` fueron 0, 1, 2 y 3, igual a los asignados.

## 11. Anexo A — comandos usados

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o programs/program-9
./programs/program-9 100000 > /tmp/opencode/p9_out_reducido.txt 2>&1
./programs/program-9 > /tmp/opencode/p9_out.txt 2>&1
nproc
```

## 12. Bitácora

1. Se pidió un programa nuevo y más simple que el Programa 8, con un hilo por núcleo y una métrica por hilo.
2. Se pidió medir generación, cuatro métricas secuenciales, el total secuencial y el paralelo, con afinidad y núcleo real en la tabla.
3. Se pidió documentar cada función propia y nativa, generar el código numerado por script y verificar que la numeración sea reversible byte a byte.
4. Durante la prueba reducida se detectó que sumar dos histogramas completos duplicaba las frecuencias; se corrigió reduciendo desde un solo histograma.
5. Se detectó además que el corte de la mediana truncaba la búsqueda de la moda; se separaron ambos bucles en `reducir_resultados()`.
6. Se ejecutó la prueba reducida y la completa, se guardó la salida completa en `/tmp/opencode/p9_out.txt` y se pegó en este reporte.
