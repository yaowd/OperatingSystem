// OSTEP, chapter 30, figures 30.13 and 30.14 (pc_cv.c).
#include <stdio.h>
#include "common_threads.h"

#define MAX 2
#define LOOPS 6

int buffer[MAX];
int fill_ptr = 0;
int use_ptr = 0;
int count = 0;
int sum = 0;

pthread_cond_t empty = PTHREAD_COND_INITIALIZER;
pthread_cond_t fill = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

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
        Pthread_mutex_lock(&mutex);
        while (count == MAX) {
            Pthread_cond_wait(&empty, &mutex);
        }
        put(i);
        Pthread_cond_signal(&fill);
        Pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

void *consumer(void *arg) {
    for (int i = 0; i < LOOPS; i++) {
        Pthread_mutex_lock(&mutex);
        while (count == 0) {
            Pthread_cond_wait(&fill, &mutex);
        }
        int tmp = get();
        sum += tmp;
        Pthread_cond_signal(&empty);
        Pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

int main(void) {
    pthread_t p, c;
    Pthread_create(&p, NULL, producer, NULL);
    Pthread_create(&c, NULL, consumer, NULL);
    Pthread_join(p, NULL);
    Pthread_join(c, NULL);
    printf("main: done (sum = %d, count = %d)\n", sum, count);
    return 0;
}
