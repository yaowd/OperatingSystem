// OSTEP, chapter 31, figure 31.12 (pc_sem.c).
#include <stdio.h>
#include "common_threads.h"

#define MAX 2
#define LOOPS 6

int buffer[MAX];
int fill_ptr = 0;
int use_ptr = 0;
int count = 0;
int sum = 0;

sem_t empty;
sem_t full;
sem_t mutex;

void put(int value) {
    buffer[fill_ptr] = value;
    fill_ptr = (fill_ptr + 1) % MAX;
    count++;
    printf("produce: %d (count = %d)\n", value, count);
}

int get(void) {
    int tmp = buffer[use_ptr];
    use_ptr = (use_ptr + 1) % MAX;
    count--;
    printf("consume: %d (count = %d)\n", tmp, count);
    return tmp;
}

void *producer(void *arg) {
    for (int i = 0; i < LOOPS; i++) {
        Sem_wait(&empty);
        Sem_wait(&mutex);
        put(i);
        Sem_post(&mutex);
        Sem_post(&full);
    }
    return NULL;
}

void *consumer(void *arg) {
    for (int i = 0; i < LOOPS; i++) {
        Sem_wait(&full);
        Sem_wait(&mutex);
        int tmp = get();
        sum += tmp;
        Sem_post(&mutex);
        Sem_post(&empty);
    }
    return NULL;
}

int main(void) {
    pthread_t p, c;
    Sem_init(&empty, MAX);
    Sem_init(&full, 0);
    Sem_init(&mutex, 1);
    Pthread_create(&p, NULL, producer, NULL);
    Pthread_create(&c, NULL, consumer, NULL);
    Pthread_join(p, NULL);
    Pthread_join(c, NULL);
    printf("main: done (sum = %d, count = %d)\n", sum, count);
    return 0;
}
