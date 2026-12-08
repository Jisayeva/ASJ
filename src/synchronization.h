#ifndef SYNCHRONIZATION_H
#define SYNCHRONIZATION_H

#include <pthread.h>

/* Kilit alma ve bırakma işlemlerini loglayarak yapan sarmalayıcılar */
int guvenli_mutex_kilitle(pthread_mutex_t *mutex, const char *thread_id, const char *kaynak_adi);
int guvenli_mutex_coz(pthread_mutex_t *mutex, const char *thread_id, const char *kaynak_adi);

#endif