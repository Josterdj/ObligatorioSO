/* springfield.c - Parte 2 (C): Centro de distribución Springfield
 *
 * Cadena de producción con 15 hilos:
 *
 *   4 receptores -> [Zona 1] -> 4 escáneres -> [Zona 2] -> 4 clasificadores
 *                -> [cola PRIORIDAD] o [cola NORMAL] -> 3 despachadores
 *
 * Cada paso entre dos etapas es un problema productor-consumidor con buffer
 * acotado, resuelto con semáforos POSIX:
 *   - un semáforo "vacios" cuenta los lugares libres (frena al productor si el buffer está lleno),
 *   - un semáforo "llenos" cuenta los paquetes disponibles (frena al consumidor si está vacío),
 *   - un mutex (semáforo binario) protege la estructura de datos del buffer.
 *
 * Compilar: gcc -Wall -Wextra -pthread -o springfield springfield.c
 * Ejecutar: ./springfield
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>

/* ====================================================================
 * Constantes del problema
 * ==================================================================== */
#define NUM_RECEPTORES      4
#define NUM_ESCANERES       4
#define NUM_CLASIFICADORES  4
#define NUM_DESPACHADORES   3

#define TOTAL_PAQUETES      300
#define PESO_MAXIMO         20    /* el peso va de 1 a PESO_MAXIMO */
#define PESO_LIMITE_ALTA    10    /* un peso MAYOR a este valor es prioridad alta */
#define COSTO_POR_KILO      100   /* costo de envío = peso * COSTO_POR_KILO */

#define CAP_ZONA1           15
#define CAP_ZONA2           15
#define CAP_PRIORIDAD       10
#define CAP_NORMAL          15
#define CAP_MAXIMA          15    /* tamaño del arreglo de cada cola: la mayor de las capacidades */

#define MAX_PRIORITARIOS_SEGUIDOS  3

/* Tiempos de cada etapa, en segundos simulados */
#define RECEPCION_MIN       1
#define RECEPCION_MAX       2
#define ESCANEO_MAX         3
#define CLASIFICACION_MAX   2
#define DESPACHO_MAX        2

/* Microsegundos reales que dura cada "segundo" simulado.
 * Para probar rápido se puede bajar a 10000; para la entrega queda en 1000000. */
#define ESCALA_US           1000000

#define PRIORIDAD_NORMAL    0
#define PRIORIDAD_ALTA      1

/* ====================================================================
 * Tipos de datos
 * ==================================================================== */

/* Un paquete viaja por valor: cada hilo copia el paquete que saca de una
 * cola a una variable local suya y trabaja con esa copia. */
typedef struct {
    int id;          /* identificador único autoincremental */
    int peso;        /* de 1 a PESO_MAXIMO */
    int prioridad;   /* PRIORIDAD_ALTA o PRIORIDAD_NORMAL (lo decide el escáner) */
    int costo;       /* peso * COSTO_POR_KILO (lo calcula el escáner) */
} Paquete;

/* Cola circular de paquetes.
 * 'entrada' es la posición donde se inserta el próximo paquete,
 * 'salida' es la posición de la que se saca el próximo, y
 * 'cantidad' dice cuántos paquetes hay guardados en este momento.
 * Como siempre se saca el que está en 'salida' y se inserta en 'entrada',
 * el primer paquete que entra es el primero que sale (orden FIFO). */
typedef struct {
    Paquete elementos[CAP_MAXIMA];
    int entrada;
    int salida;
    int cantidad;
    int capacidad;   /* cuántos paquetes admite esta cola en particular */
} Cola;

/* ====================================================================
 * Estado compartido (variables globales)
 * ==================================================================== */

/* Las cuatro colas del sistema */
Cola zona1;
Cola zona2;
Cola cola_prioridad;
Cola cola_normal;

/* Zona 1: receptores -> escáneres */
sem_t vacios_zona1;      /* lugares libres en la Zona 1 (arranca en CAP_ZONA1) */
sem_t llenos_zona1;      /* paquetes disponibles en la Zona 1 (arranca en 0) */
sem_t mutex_zona1;       /* exclusión mutua sobre la cola zona1 (arranca en 1) */

/* Zona 2: escáneres -> clasificadores */
sem_t vacios_zona2;      /* lugares libres en la Zona 2 (arranca en CAP_ZONA2) */
sem_t llenos_zona2;      /* paquetes disponibles en la Zona 2 (arranca en 0) */
sem_t mutex_zona2;       /* exclusión mutua sobre la cola zona2 (arranca en 1) */

/* Colas finales: clasificadores -> despachadores */
sem_t vacios_prioridad;  /* lugares libres en la cola de prioridad (arranca en CAP_PRIORIDAD) */
sem_t vacios_normal;     /* lugares libres en la cola normal (arranca en CAP_NORMAL) */
sem_t disponibles;       /* paquetes en total entre las dos colas finales (arranca en 0) */
sem_t mutex_colas;       /* protege las dos colas finales y seguidos_prioridad (arranca en 1) */

/* Turnos: un contador por etapa, todos protegidos por el mismo mutex */
sem_t mutex_turnos;      /* arranca en 1 */
int turnos_receptores     = 0;
int turnos_escaneres      = 0;
int turnos_clasificadores = 0;
int turnos_despachadores  = 0;

/* Cuántos paquetes prioritarios se despacharon seguidos.
 * Se lee y se modifica solo con mutex_colas tomado. */
int seguidos_prioridad = 0;

/* ====================================================================
 * Funciones auxiliares
 * ==================================================================== */

/* Espera un tiempo aleatorio entre min_seg y max_seg segundos simulados.
 * Usa rand_r con la semilla propia del hilo, porque rand() comparte su estado entre hilos.
 * Para las etapas que dicen "no mayor a N segundos" se la llama con min_seg = 0. */
void demorar(unsigned int *semilla, int min_seg, int max_seg) {
    long rango_us  = (long)(max_seg - min_seg) * ESCALA_US;
    long espera_us = (long)min_seg * ESCALA_US + rand_r(semilla) % (rango_us + 1);
    usleep((useconds_t)espera_us);
}

/* Reparte un turno de la etapa cuyo contador se recibe por puntero.
 * Devuelve el número de turno (de 1 a TOTAL_PAQUETES), o 0 si ya se repartieron todos.
 *
 * Tomar el turno ANTES de trabajar es lo que hace que cada etapa procese exactamente
 * 300 paquetes: si se contara después de procesar, varios hilos podrían ver "van 299"
 * al mismo tiempo y pasarse de 300.
 * El mutex se suelta siempre antes de volver, así que ningún hilo se puede ir con
 * mutex_turnos tomado. */
int tomar_turno(int *contador) {
    int turno = 0;

    sem_wait(&mutex_turnos);
    if (*contador < TOTAL_PAQUETES) {
        (*contador)++;
        turno = *contador;
    }
    sem_post(&mutex_turnos);

    return turno;
}

/* ====================================================================
 * Cola circular
 * Estas funciones NO usan semáforos: quien las llama ya tiene que tener
 * tomado el mutex de esa cola, y haber esperado antes el semáforo de
 * "vacios" (para insertar) o de "llenos" (para sacar).
 * ==================================================================== */

void cola_iniciar(Cola *c, int capacidad) {
    c->entrada   = 0;
    c->salida    = 0;
    c->cantidad  = 0;
    c->capacidad = capacidad;
}

/* Guarda el paquete en 'entrada' y avanza ese índice. El % hace que, al llegar
 * al final del arreglo, el índice vuelva a 0 (de ahí lo de "circular"). */
void cola_insertar(Cola *c, Paquete p) {
    c->elementos[c->entrada] = p;
    c->entrada = (c->entrada + 1) % c->capacidad;
    c->cantidad++;
}

/* Copia el paquete que está en 'salida', avanza ese índice y devuelve la copia. */
Paquete cola_sacar(Cola *c) {
    Paquete p = c->elementos[c->salida];
    c->salida = (c->salida + 1) % c->capacidad;
    c->cantidad--;
    return p;
}

/* ====================================================================
 * Hilos
 * ==================================================================== */

/* Receptor: genera paquetes y los deja en la Zona 1. */
void *receptor(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 1000 + id;

    while (true) {
        /* El número de turno es también el identificador del paquete: como cada turno
         * se reparte una sola vez, los ids son únicos y van de 1 a 300. */
        int turno = tomar_turno(&turnos_receptores);
        if (turno == 0) {
            break; // ya tomaron todos los turnos que debian
        }

        Paquete p;
        p.id        = turno;
        p.peso      = rand_r(&semilla) % PESO_MAXIMO + 1;   /* entre 1 y 20 */
        p.prioridad = PRIORIDAD_NORMAL;                     /* todavía no se sabe */
        p.costo     = 0;                                    /* todavía no se calculó */

        /* Generar el paquete lleva tiempo, y se hace sin ningún semáforo tomado. */
        demorar(&semilla, RECEPCION_MIN, RECEPCION_MAX);
        printf("Receptor %d generó paquete %d con peso %d\n", id, p.id, p.peso);

        /* Primero se espera el semáforo de conteo y después el mutex. Si fuera al revés,
         * un receptor con la Zona 1 llena se dormiría con el mutex tomado y ningún
         * escáner podría entrar a sacar un paquete: deadlock. */
        sem_wait(&vacios_zona1);
        sem_wait(&mutex_zona1);
        cola_insertar(&zona1, p);
        sem_post(&mutex_zona1);
        sem_post(&llenos_zona1);
    }
    return NULL;
}

/* Escáner: saca de la Zona 1, decide la prioridad, calcula el costo y deja en la Zona 2. */
void *escaner(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 2000 + id;

    while (true) {
        if (tomar_turno(&turnos_escaneres) == 0) {
            break; //lo mismo
        }

        Paquete p;

        /* Retirar un paquete de la Zona 1. El post de "vacios" se hace enseguida,
         * antes de escanear, para no hacer esperar a los receptores por una demora
         * que no los afecta. */
        sem_wait(&llenos_zona1);
        sem_wait(&mutex_zona1);
        p = cola_sacar(&zona1);
        sem_post(&mutex_zona1);
        sem_post(&vacios_zona1);

        /* Escanear: demora, y después se completan los datos de la copia local. */
        demorar(&semilla, 0, ESCANEO_MAX);
        p.prioridad = (p.peso > PESO_LIMITE_ALTA) ? PRIORIDAD_ALTA : PRIORIDAD_NORMAL;
        p.costo = p.peso * COSTO_POR_KILO;
        printf("Escáner %d procesó paquete %d\n", id, p.id);

        /* Dejar el paquete ya procesado en la Zona 2. */
        sem_wait(&vacios_zona2);
        sem_wait(&mutex_zona2);
        cola_insertar(&zona2, p);
        sem_post(&mutex_zona2);
        sem_post(&llenos_zona2);
    }
    return NULL;
}

/* Clasificador: saca de la Zona 2 y manda el paquete a la cola de prioridad o a la normal. */
void *clasificador(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 3000 + id;

    while (true) {
        if (tomar_turno(&turnos_clasificadores) == 0) {
            break;
        }

        Paquete p;

        /* Retirar un paquete de la Zona 2 (mismo patrón que el escáner en la Zona 1). */
        sem_wait(&llenos_zona2);
        sem_wait(&mutex_zona2);
        p = cola_sacar(&zona2);
        sem_post(&mutex_zona2);
        sem_post(&vacios_zona2);

        demorar(&semilla, 0, CLASIFICACION_MAX);

        /* Se espera lugar en el semáforo de la cola que realmente se va a usar:
         * si se esperara en el de la otra, se podría insertar en una cola llena.
         * El mensaje se imprime con mutex_colas tomado, justo después de insertar,
         * para que en la salida "envió" siempre aparezca antes que el "despachó"
         * del mismo paquete (el despachador no puede sacarlo sin ese mutex). */
        if (p.prioridad == PRIORIDAD_ALTA) {
            sem_wait(&vacios_prioridad);
            sem_wait(&mutex_colas);
            cola_insertar(&cola_prioridad, p);
            printf("Clasificador %d envió paquete %d a cola PRIORIDAD\n", id, p.id);
            sem_post(&mutex_colas);
        } else {
            sem_wait(&vacios_normal);
            sem_wait(&mutex_colas);
            cola_insertar(&cola_normal, p);
            printf("Clasificador %d envió paquete %d a cola NORMAL\n", id, p.id);
            sem_post(&mutex_colas);
        }

        /* Un único semáforo cuenta los paquetes de las dos colas finales juntas. */
        sem_post(&disponibles);
    }
    return NULL;
}

/* Despachador: saca de las dos colas finales aplicando la regla de prioridad. */
void *despachador(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 4000 + id;

    while (true) {
        if (tomar_turno(&turnos_despachadores) == 0) {
            break;
        }

        /* Los despachadores esperan en un único semáforo, 'disponibles', que cuenta los
         * paquetes de ambas colas. Si cada uno esperara en el semáforo de una cola, el que
         * espera en la cola vacía no se enteraría de que llegó un paquete a la otra. Acá,
         * pasar este wait significa "hay al menos un paquete"; de cuál cola sacarlo se
         * decide recién con el mutex tomado. */
        sem_wait(&disponibles);

        Paquete p;
        bool de_prioridad;

        sem_wait(&mutex_colas);

        if (seguidos_prioridad >= MAX_PRIORITARIOS_SEGUIDOS && cola_normal.cantidad > 0) {
            /* Ya salieron 3 prioritarios seguidos y hay un normal esperando: le toca al normal. */
            p = cola_sacar(&cola_normal);
            seguidos_prioridad = 0;
            de_prioridad = false;
        } else if (cola_prioridad.cantidad > 0) {
            /* Si no hay nada que obligue a sacar un normal, tiene preferencia la prioridad. */
            p = cola_sacar(&cola_prioridad);
            seguidos_prioridad++;
            de_prioridad = true;
        } else {
            /* La cola de prioridad está vacía: se saca de la normal. */
            p = cola_sacar(&cola_normal);
            seguidos_prioridad = 0;
            de_prioridad = false;
        }

        /* Se imprime con el mutex tomado para que el orden de las líneas coincida con el
         * orden real de extracción y la regla de los 3 seguidos se pueda comprobar leyendo
         * la salida. */
        printf("Despachador %d despachó paquete %d - peso %d - prioridad %s - costo %d\n",
               id, p.id, p.peso, p.prioridad == PRIORIDAD_ALTA ? "ALTA" : "NORMAL", p.costo);

        sem_post(&mutex_colas);

        /* Se libera el lugar en la cola de la que se sacó el paquete. */
        if (de_prioridad) {
            sem_post(&vacios_prioridad);
        } else {
            sem_post(&vacios_normal);
        }

        /* Despachar lleva tiempo, y se hace sin ningún semáforo tomado. */
        demorar(&semilla, 0, DESPACHO_MAX);
    }
    return NULL;
}

/* ====================================================================
 * Main
 * ==================================================================== */
int main(void) {
    pthread_t hilos_receptores[NUM_RECEPTORES];
    pthread_t hilos_escaneres[NUM_ESCANERES];
    pthread_t hilos_clasificadores[NUM_CLASIFICADORES];
    pthread_t hilos_despachadores[NUM_DESPACHADORES];

    /* Cada hilo recibe un puntero a SU PROPIO id, por eso hay un arreglo por rol.
     * Si se pasara &i del for, todos leerían la misma variable, que va cambiando. */
    int id_receptor[NUM_RECEPTORES];
    int id_escaner[NUM_ESCANERES];
    int id_clasificador[NUM_CLASIFICADORES];
    int id_despachador[NUM_DESPACHADORES];

    /* Las cuatro colas empiezan vacías, cada una con su capacidad. */
    cola_iniciar(&zona1, CAP_ZONA1);
    cola_iniciar(&zona2, CAP_ZONA2);
    cola_iniciar(&cola_prioridad, CAP_PRIORIDAD);
    cola_iniciar(&cola_normal, CAP_NORMAL);

    /* Los semáforos de "vacios" arrancan en la capacidad del buffer (todo está libre),
     * los de "llenos" en 0 (no hay nada todavía) y los mutex en 1. */
    sem_init(&vacios_zona1, 0, CAP_ZONA1);
    sem_init(&llenos_zona1, 0, 0);
    sem_init(&mutex_zona1, 0, 1);

    sem_init(&vacios_zona2, 0, CAP_ZONA2);
    sem_init(&llenos_zona2, 0, 0);
    sem_init(&mutex_zona2, 0, 1);

    sem_init(&vacios_prioridad, 0, CAP_PRIORIDAD);
    sem_init(&vacios_normal, 0, CAP_NORMAL);
    sem_init(&disponibles, 0, 0);
    sem_init(&mutex_colas, 0, 1);

    sem_init(&mutex_turnos, 0, 1);

    /* Crear los 15 hilos. */
    for (int i = 0; i < NUM_RECEPTORES; i++) {
        id_receptor[i] = i + 1;
        pthread_create(&hilos_receptores[i], NULL, receptor, &id_receptor[i]);
    }
    for (int i = 0; i < NUM_ESCANERES; i++) {
        id_escaner[i] = i + 1;
        pthread_create(&hilos_escaneres[i], NULL, escaner, &id_escaner[i]);
    }
    for (int i = 0; i < NUM_CLASIFICADORES; i++) {
        id_clasificador[i] = i + 1;
        pthread_create(&hilos_clasificadores[i], NULL, clasificador, &id_clasificador[i]);
    }
    for (int i = 0; i < NUM_DESPACHADORES; i++) {
        id_despachador[i] = i + 1;
        pthread_create(&hilos_despachadores[i], NULL, despachador, &id_despachador[i]);
    }

    /* Esperar a que terminen todos. Los join van DESPUÉS de crear todos los hilos,
     * si no, el main esperaría a cada hilo antes de crear el siguiente y no habría
     * concurrencia. Como el main no sigue hasta que terminan los despachadores, el
     * programa termina únicamente cuando los 300 paquetes fueron despachados. */
    for (int i = 0; i < NUM_RECEPTORES; i++)     pthread_join(hilos_receptores[i], NULL);
    for (int i = 0; i < NUM_ESCANERES; i++)      pthread_join(hilos_escaneres[i], NULL);
    for (int i = 0; i < NUM_CLASIFICADORES; i++) pthread_join(hilos_clasificadores[i], NULL);
    for (int i = 0; i < NUM_DESPACHADORES; i++)  pthread_join(hilos_despachadores[i], NULL);

    sem_destroy(&vacios_zona1);
    sem_destroy(&llenos_zona1);
    sem_destroy(&mutex_zona1);
    sem_destroy(&vacios_zona2);
    sem_destroy(&llenos_zona2);
    sem_destroy(&mutex_zona2);
    sem_destroy(&vacios_prioridad);
    sem_destroy(&vacios_normal);
    sem_destroy(&disponibles);
    sem_destroy(&mutex_colas);
    sem_destroy(&mutex_turnos);

    printf("Se despacharon los %d paquetes.\n", TOTAL_PAQUETES);
    return 0;
}
