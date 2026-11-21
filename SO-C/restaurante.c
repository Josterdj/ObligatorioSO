#include <stdio.h>      
#include <stdlib.h>     
#include <pthread.h>    
#include <semaphore.h>  
#include <unistd.h>     
#include <time.h>       
#include <stdbool.h>
//Compialr: gcc -Wall -Wextra -pthread -o restaurante restaurante.c


#define NUM_COCINEROS    5
#define NUM_MOZOS        10
#define CAPACIDAD_BARRA  8
#define TOTAL_PLATOS     50
#define MAX_TIEMPO_COCCION  3
#define MAX_TIEMPO_ENTREGA  2
 

//semaforos
sem_t vacios_en_barra, llenos_en_barra, mutex_barra, mutex_turnos;

//vars
int cantTurnosTomadosM = 0;
int cantTurnosTomadosC = 0;
int cantEnBarra = 0;

void *cocinero(void *arg){
    int id = *(int *)arg;
    while(true){
        
        sem_wait(&mutex_turnos);
        if(cantTurnosTomadosC >= TOTAL_PLATOS){
            sem_post(&mutex_turnos);
            break;
        }
        cantTurnosTomadosC++; //el cocinero promete que va a preparar
        sem_post(&mutex_turnos);

        printf("El cocinero %d está cocinando!\n",id);
        sleep(1+rand() % (MAX_TIEMPO_COCCION));
        printf("El cocinero %d cocinó un plato!\n",id);

        sem_wait(&vacios_en_barra);
        sem_wait(&mutex_barra);

        cantEnBarra++;
        printf("El cocinero %d dejó un plato en la barra, actualmente hay %d platos en barra.\n", id, cantEnBarra);
        

        sem_post(&mutex_barra);
        sem_post(&llenos_en_barra);
        
    }
    return NULL;
}

void *mozo(void *arg){
    int id = *(int *)arg;
    while(true){
        
        sem_wait(&mutex_turnos);
        if(cantTurnosTomadosM >= TOTAL_PLATOS){
            sem_post(&mutex_turnos);
            break;
        }
        cantTurnosTomadosM++;
        sem_post(&mutex_turnos);

        
        sem_wait(&llenos_en_barra);
        sem_wait(&mutex_barra);

        cantEnBarra--;
        printf("Mozo %d retiró un plato de la barra, actualmente hay %d platos en barra.\n", id, cantEnBarra);

        sem_post(&mutex_barra);
        sem_post(&vacios_en_barra);

       
        printf("Mozo %d está entregando el plato\n", id);
        sleep(1 + rand() % MAX_TIEMPO_ENTREGA);
    }
    return NULL;
}






int main(void) {

    srand(time(NULL));//para el tiempo random

    sem_init(&vacios_en_barra, 0, CAPACIDAD_BARRA);
    sem_init(&llenos_en_barra, 0, 0);
    sem_init(&mutex_barra, 0, 1);
    sem_init(&mutex_turnos, 0, 1);

    pthread_t hilos_cocineros[NUM_COCINEROS];
    pthread_t hilos_mozos[NUM_MOZOS];
    int id_cocinero[NUM_COCINEROS];
    int id_mozo[NUM_MOZOS];

    for (int i = 0; i < NUM_COCINEROS; i++) {
        id_cocinero[i] = i + 1;
        pthread_create(&hilos_cocineros[i], NULL, cocinero, &id_cocinero[i]);
    }
    for (int i = 0; i < NUM_MOZOS; i++) {
        id_mozo[i] = i + 1;
        pthread_create(&hilos_mozos[i], NULL, mozo, &id_mozo[i]);
    }

    for (int i = 0; i < NUM_COCINEROS; i++) {
        pthread_join(hilos_cocineros[i], NULL);
    }
    for (int i = 0; i < NUM_MOZOS; i++) {
        pthread_join(hilos_mozos[i], NULL);
    }    
    printf("----------------------------------------------------------------------------------------\n");
    printf("cantTurnosTomadosM: %d\n", cantTurnosTomadosM);
    printf("cantTurnosTomadosC: %d \n", cantTurnosTomadosC);
    printf("cantidad de platos en barra al finalizar: %d\n", cantEnBarra);
    printf("----------------------------------------------------------------------------------------");

    sem_destroy(&vacios_en_barra);
    sem_destroy(&llenos_en_barra);
    sem_destroy(&mutex_barra);
    sem_destroy(&mutex_turnos);
    return 0;
}