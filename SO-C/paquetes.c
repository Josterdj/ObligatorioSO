//Compilar: gcc -Wall -Wextra -pthread -o paquetes paquetes.c
// Ejecutar: ./paquetes
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>

#define NUM_RECEPTORES      4
#define NUM_ESCANERES       4
#define NUM_CLASIFICADORES  4
#define NUM_DESPACHADORES   3

#define TOTAL_PAQUETES      300
#define PESO_MAXIMO         20    
#define PESO_LIMITE_ALTA    10    
#define COSTO_POR_KILO      100   

#define CAP_ZONA1           15
#define CAP_ZONA2           15
#define CAP_PRIORIDAD       10
#define CAP_NORMAL          15
#define CAP_MAXIMA          15    //capac maxima de una cola

#define MAX_PRIORITARIOS_SEGUIDOS  3

// Tiempos 
#define RECEPCION_MIN       1
#define RECEPCION_MAX       2
#define ESCANEO_MAX         3
#define CLASIFICACION_MAX   2
#define DESPACHO_MAX        2

//Esta magnitud es utilizada a la hora de generar un tiempo random, sugerida por chatgpt.
#define ESCALA_US           1000000

#define PRIORIDAD_NORMAL    0
#define PRIORIDAD_ALTA      1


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

//Declaración de vars

//Colas
Cola zona1;
Cola zona2;
Cola cola_prioridad;
Cola cola_normal;

//Zona 1
sem_t vacios_zona1;      /* lugares libres en la Zona 1 (arranca en CAP_ZONA1) */
sem_t llenos_zona1;      /* paquetes disponibles en la Zona 1 (arranca en 0) */
sem_t mutex_zona1;       /* exclusión mutua sobre la cola zona1 (arranca en 1) */

//Zona 2
sem_t vacios_zona2;      /* lugares libres en la Zona 2 (arranca en CAP_ZONA2) */
sem_t llenos_zona2;      /* paquetes disponibles en la Zona 2 (arranca en 0) */
sem_t mutex_zona2;       /* exclusión mutua sobre la cola zona2 (arranca en 1) */

//Zona 3
sem_t vacios_prioridad;  /* lugares libres en la cola de prioridad (arranca en CAP_PRIORIDAD) */
sem_t vacios_normal;     /* lugares libres en la cola normal (arranca en CAP_NORMAL) */
sem_t disponibles;       /* paquetes en total entre las dos colas finales (arranca en 0) */
sem_t mutex_colas;       /* protege las dos colas finales y seguidos_prioridad (arranca en 1) */

// Un contador por etapa
sem_t mutex_turnos;      
int turnos_receptores     = 0;
int turnos_escaneres      = 0;
int turnos_clasificadores = 0;
int turnos_despachadores  = 0;

//para las colas de prioridad
int seguidos_prioridad = 0;

/* Espera un tiempo aleatorio entre min_seg y max_seg segundos simulados.
 * Usa rand_r con la semilla propia del hilo, porque rand() comparte su estado entre hilos.
 * Para las etapas que dicen "no mayor a N segundos" se la llama con min_seg = 0. */
//Nota: función sugerida por chatgpt basada en la librería time.h, modificada para ser más legible.
void demorar(unsigned int *semilla, int min_seg, int max_seg) {
    long rango_us  = (long)(max_seg - min_seg) * ESCALA_US;
    long espera_us = (long)min_seg * ESCALA_US + rand_r(semilla) % (rango_us + 1);
    usleep((useconds_t)espera_us);
}


//Devuelve el número de turno (de 1 a TOTAL_PAQUETES) o 0 si ya se repartieron todos.
 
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


 // Funciones de cola circular
 //Estas funciones NO usan semáforos: quien las llama ya debe estar accediendo apropiadamente


void cola_iniciar(Cola *c, int capacidad) {
    c->entrada   = 0;
    c->salida    = 0;
    c->cantidad  = 0;
    c->capacidad = capacidad;
}

void cola_insertar(Cola *c, Paquete p) {
    c->elementos[c->entrada] = p;
    c->entrada = (c->entrada + 1) % c->capacidad;
    c->cantidad++;
}


Paquete cola_sacar(Cola *c) {
    Paquete p = c->elementos[c->salida];
    c->salida = (c->salida + 1) % c->capacidad;
    c->cantidad--;
    return p;
}

//Procesos de cada operador

//Receptor: genera paquetes y los deja en la Zona 1. 
void *receptor(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 1000 + id;

    while (true) {
        // El número de turno es también el id del paquete
        int turno = tomar_turno(&turnos_receptores);
        if (turno == 0) {
            break; // ya tomaron todos los turnos que debian
        }

        Paquete p;
        p.id        = turno;
        p.peso      = rand_r(&semilla) % PESO_MAXIMO + 1;   
        p.prioridad = PRIORIDAD_NORMAL;                     /* todavía no se sabe */
        p.costo     = 0;                                    /* todavía no se calculó */

        
        demorar(&semilla, RECEPCION_MIN, RECEPCION_MAX);
        printf("Receptor %d generó paquete %d con peso %d\n", id, p.id, p.peso);

        
        sem_wait(&vacios_zona1);
        sem_wait(&mutex_zona1);
        cola_insertar(&zona1, p);
        sem_post(&mutex_zona1);
        sem_post(&llenos_zona1);
    }
    return NULL;
}

// Escáner: saca de la Zona 1, decide la prioridad, calcula el costo y deja en la Zona 2. 
void *escaner(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 2000 + id;

    while (true) {
        if (tomar_turno(&turnos_escaneres) == 0) {
            break; //lo mismo
        }

        Paquete p;

        //extraer 
        sem_wait(&llenos_zona1);
        sem_wait(&mutex_zona1);
        p = cola_sacar(&zona1);
        sem_post(&mutex_zona1);
        sem_post(&vacios_zona1);

        
        demorar(&semilla, 0, ESCANEO_MAX);
        p.prioridad = (p.peso > PESO_LIMITE_ALTA) ? PRIORIDAD_ALTA : PRIORIDAD_NORMAL;
        p.costo = p.peso * COSTO_POR_KILO;
        printf("Escáner %d procesó paquete %d\n", id, p.id);

        //dejar el paquete
        sem_wait(&vacios_zona2);
        sem_wait(&mutex_zona2);
        cola_insertar(&zona2, p);
        sem_post(&mutex_zona2);
        sem_post(&llenos_zona2);
         
        //notese que el print se hace fuera de la region critica, esto puede causar que se imprima A antes que B incluso si internamente B fue procesado antes que A, no afecta el funcionamiento del programa.
    }
    return NULL;
}

// Clasificador: saca de la Zona 2 y manda el paquete a la cola de prioridad o a la normal. 
void *clasificador(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 3000 + id;

    while (true) {
        if (tomar_turno(&turnos_clasificadores) == 0) {
            break;
        }

        Paquete p;

        // retirar un paquete de la Zona 2 (mismo patrón que el escáner en la Zona 1).
        sem_wait(&llenos_zona2);
        sem_wait(&mutex_zona2);
        p = cola_sacar(&zona2);
        sem_post(&mutex_zona2);
        sem_post(&vacios_zona2);

        demorar(&semilla, 0, CLASIFICACION_MAX);

        //se waitea el semaforo correspondiente segun la prioridad 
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

        // Un único semáforo cuenta los paquetes de las dos colas finales juntas. 
        sem_post(&disponibles);
    }
    return NULL;
}

// Despachador: saca de las dos colas finales aplicando la regla de prioridad. 
void *despachador(void *arg) {
    int id = *(int *)arg;
    unsigned int semilla = (unsigned int)time(NULL) + 4000 + id;

    while (true) {
        if (tomar_turno(&turnos_despachadores) == 0) {
            break;
        }

        // Los despachadores esperan en un único semáforo "disponibles", que cuenta los paquetes de ambas colas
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

        //Se imprime con el mutex tomado para que el orden de las líneas coincida con elorden real de extracción y la regla de los 3 seguidos se pueda comprobar leyendola salida.
        printf("Despachador %d despachó paquete %d - peso %d - prioridad %s - costo %d\n",
               id, p.id, p.peso, p.prioridad == PRIORIDAD_ALTA ? "ALTA" : "NORMAL", p.costo);

        sem_post(&mutex_colas);

        // Se libera el lugar en la cola de la cual se saco el paquete. 
        if (de_prioridad) {
            sem_post(&vacios_prioridad);
        } else {
            sem_post(&vacios_normal);
        }

        
        demorar(&semilla, 0, DESPACHO_MAX);
    }
    return NULL;
}


int main(void) {
    pthread_t hilos_receptores[NUM_RECEPTORES];
    pthread_t hilos_escaneres[NUM_ESCANERES];
    pthread_t hilos_clasificadores[NUM_CLASIFICADORES];
    pthread_t hilos_despachadores[NUM_DESPACHADORES];

    // Cada hilo recibe un puntero a SU PROPIO ID, por eso hay un arreglo por rol
   
    int id_receptor[NUM_RECEPTORES];
    int id_escaner[NUM_ESCANERES];
    int id_clasificador[NUM_CLASIFICADORES];
    int id_despachador[NUM_DESPACHADORES];

 
    cola_iniciar(&zona1, CAP_ZONA1);
    cola_iniciar(&zona2, CAP_ZONA2);
    cola_iniciar(&cola_prioridad, CAP_PRIORIDAD);
    cola_iniciar(&cola_normal, CAP_NORMAL);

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

   //Como el main no sigue hasta que terminan los despachadores, eL programa termina únicamente cuando los 300 paquetes fueron despachados. 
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
