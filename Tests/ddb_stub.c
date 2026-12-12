#include <pthread.h>
#include <stdlib.h>
#include <deadbeef/deadbeef.h>

static uintptr_t
stub_mutex_create (void)
{
    pthread_mutex_t *m = calloc (1, sizeof (pthread_mutex_t));
    pthread_mutex_init (m, NULL);
    return (uintptr_t)m;
}

static void
stub_mutex_free (uintptr_t mtx)
{
    if (!mtx) {
        return;
    }
    pthread_mutex_t *m = (pthread_mutex_t *)mtx;
    pthread_mutex_destroy (m);
    free (m);
}

static int
stub_mutex_lock (uintptr_t mtx)
{
    return pthread_mutex_lock ((pthread_mutex_t *)mtx);
}

static int
stub_mutex_unlock (uintptr_t mtx)
{
    return pthread_mutex_unlock ((pthread_mutex_t *)mtx);
}

static DB_functions_t stub_ddb = {
    .mutex_create = stub_mutex_create,
    .mutex_free = stub_mutex_free,
    .mutex_lock = stub_mutex_lock,
    .mutex_unlock = stub_mutex_unlock,
};

DB_functions_t *deadbeef = &stub_ddb;
